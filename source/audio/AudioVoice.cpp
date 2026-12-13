#include "AudioVoice.h"
#include <cstring>

namespace vraudio
{
    namespace
    {
        bool available = false;
        const u32 SamplesPerFrame = 14, BytesPerFrame = 8;   //DSP-ADPCM: 14 amostras em 8 bytes

        //Volume nas saídas da frente: mono nos dois lados (os efeitos), ou só um lado (a música em estéreo).
        void SetMix(int id, float left, float right)
        {
            float mix[12] = {};
            mix[0] = left;
            mix[1] = right;
            ndspChnSetMix(id, mix);
        }

        void Prepare(int id, u32 rate, u16* coefs)
        {
            ndspChnReset(id);
            ndspChnSetFormat(id, NDSP_FORMAT_MONO_ADPCM);
            ndspChnSetInterp(id, NDSP_INTERP_POLYPHASE);
            ndspChnSetRate(id, (float)rate);
            ndspChnSetAdpcmCoefs(id, coefs);
        }
    }

    bool Init()
    {
        available = R_SUCCEEDED(ndspInit());
        if (available)
            ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        return available;
    }

    void Exit()
    {
        if (available)
            ndspExit();
        available = false;
    }

    bool Available() { return available; }

    //Voice

    void Voice::SetLowPass(float hz)
    {
        lowPass = hz;
        ApplyFilter();
    }

    void Voice::ApplyFilter()
    {
        if (!available || id < 0)
            return;
        //Q = 1/√2: Butterworth, módulo 1/√(1 + (f/fc)^4), o mesmo filtro da reimplementação anterior em C#.
        if (lowPass > 0.0f)
            ndspChnIirBiquadSetParamsLowPassFilter(id, lowPass, 0.7071f);
        ndspChnIirBiquadSetEnable(id, lowPass > 0.0f);
    }

    void Voice::Play(const vrassets::Sound& s, bool looping, u32 offset)
    {
        Stop();
        if (!available || id < 0 || s.channels < 1 || !s.channel[0].data)
            return;
        sound = &s;
        loop = looping;
        Prepare(id, s.rate, const_cast<u16*>(s.channel[0].coefs));
        ndspChnSetRate(id, s.rate * pitch);
        SetMix(id, volume, volume);
        ApplyFilter();
        playing = true;
        u32 from = 0;
        const ndspAdpcmData* state = offset ? s.Seek(offset, &from) : nullptr;
        Queue(0, state ? from : 0, state);
        if (loop)
            Queue(1);
    }

    //O buffer k com o som a partir da amostra from (um múltiplo de 14, com o estado do ADPCM nela).
    void Voice::Queue(int k, u32 from, const ndspAdpcmData* state)
    {
        std::memset(&buf[k], 0, sizeof buf[k]);
        start[k] = state ? *state : sound->channel[0].start;
        bufStart[k] = state ? from : 0;
        buf[k].data_adpcm = sound->channel[0].data + bufStart[k] / SamplesPerFrame * BytesPerFrame;
        buf[k].nsamples = sound->samples - bufStart[k];
        buf[k].adpcm_data = &start[k];
        ndspChnWaveBufAdd(id, &buf[k]);
    }

    u32 Voice::Position() const
    {
        if (!available || id < 0 || !playing || !sound)
            return 0;
        u32 pos = ndspChnGetSamplePos(id);
        u16 seq = ndspChnGetWaveBufSeq(id);
        for (int k = 0; k < 2; k++)
            if (buf[k].sequence_id == seq && buf[k].status == NDSP_WBUF_PLAYING)
                return bufStart[k] + pos;
        return pos;
    }

    void Voice::Stop()
    {
        if (available && id >= 0 && playing)
            ndspChnWaveBufClear(id);
        playing = false;
        sound = nullptr;
    }

    bool Voice::IsPlaying() const
    {
        if (!playing)
            return false;
        return loop || buf[0].status == NDSP_WBUF_QUEUED || buf[0].status == NDSP_WBUF_PLAYING;
    }

    void Voice::SetVolume(float v)
    {
        volume = v;
        if (available && id >= 0)
            SetMix(id, v, v);
    }

    void Voice::SetPitch(float p)
    {
        pitch = p;
        if (available && id >= 0 && sound)
            ndspChnSetRate(id, sound->rate * p);
    }

    void Voice::Update()
    {
        if (!playing || !loop)
            return;
        //Os dois buffers se alternam: o que terminou volta para o fim da fila (o outro está tocando).
        for (int k = 0; k < 2; k++)
            if (buf[k].status == NDSP_WBUF_DONE)
                Queue(k);
    }

    //MusicStream

    bool MusicStream::StartThread()
    {
        if (thread)
            return true;
        LightLock_Init(&lock);
        LightEvent_Init(&wake, RESET_ONESHOT);
        //Prioridade logo acima da do jogo: acorda na hora, e enquanto espera o cartão SD o jogo segue rodando.
        s32 priority = 0x30;
        svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
        thread = threadCreate(ThreadMain, this, 32 * 1024, priority - 1, -2, false);
        return thread != nullptr;
    }

    void MusicStream::ThreadMain(void* arg)
    {
        MusicStream& m = *(MusicStream*)arg;
        while (true)
        {
            LightEvent_Wait(&m.wake);
            if (m.quit)
                break;
            LightLock_Lock(&m.lock);
            if (m.pendingOpen)
            {
                m.pendingOpen = false;
                m.loop = m.pendingLoop;
                m.Open(m.pendingPath);
            }
            //Na ordem da fila: o mais antigo termina primeiro.
            while (m.playing && m.buf[0][m.nextFill].status == NDSP_WBUF_DONE
                && (m.channels < 2 || m.buf[1][m.nextFill].status == NDSP_WBUF_DONE))
            {
                if (!m.Fill(m.nextFill, false))
                    break;
                m.nextFill = (m.nextFill + 1) % Buffers;
            }
            LightLock_Unlock(&m.lock);
        }
    }

    MusicStream::~MusicStream()
    {
        if (thread)
        {
            quit = true;
            LightEvent_Signal(&wake);
            threadJoin(thread, U64_MAX);
            threadFree(thread);
            thread = nullptr;
        }
        StopLocked();
        if (memory)
            linearFree(memory);
    }

    bool MusicStream::Play(const char* path, bool looping)
    {
        if (!available || ids[0] < 0 || !StartThread())
            return false;
        LightLock_Lock(&lock);
        StopLocked();
        std::snprintf(pendingPath, sizeof pendingPath, "%s", path);
        pendingOpen = true;
        pendingLoop = looping;
        LightLock_Unlock(&lock);
        LightEvent_Signal(&wake);
        return true;
    }

    //Na thread de leitura, com o lock.
    bool MusicStream::Open(const char* path)
    {
        file = std::fopen(path, "rb");
        if (!file)
            return false;
        //O cabeçalho do .vrs (Docs/03_Data.md), como o vrassets::Sound::Load, sem ler os dados.
        struct Header { char magic[4]; u16 version, channels; u32 rate, samples, loop, bytesPerChannel; } h;
        struct ChannelHeader { u16 coefs[16]; u16 predScale, history0, history1, pad; } ch[2];
        bool ok = std::fread(&h, sizeof h, 1, file) == 1 && std::memcmp(h.magic, "VRSN", 4) == 0
            && (h.version == 1 || h.version == 2) && h.channels >= 1 && h.channels <= 2
            && std::fread(ch, sizeof ch, 1, file) == 1;
        //Versão 2: o loop é a amostra do ponto do laço (múltiplo de 14) e, logo depois dos canais, o estado ADPCM
        //nela (preditor/escala e os dois últimos valores) de cada canal (Docs/03_Data.md).
        u16 loopContext[2][3] = {};
        if (ok && h.version == 2)
            ok = std::fread(loopContext, sizeof loopContext, 1, file) == 1 && h.loop < h.samples && h.loop % 14 == 0;
        if (!ok)
        {
            StopLocked();
            return false;
        }
        loopStart = h.version == 2 ? h.loop : 0;
        channels = h.channels;
        rate = h.rate;
        samples = h.samples;
        nextSample = 0;
        long pos = sizeof h + sizeof ch;
        for (int c = 0; c < channels; c++)
        {
            pos = (pos + 31) & ~31L;
            dataOffset[c] = pos;
            pos += h.bytesPerChannel;
            std::memcpy(coefs[c], ch[c].coefs, sizeof coefs[c]);
            start[c].index = ch[c].predScale;
            start[c].history0 = (s16)ch[c].history0;
            start[c].history1 = (s16)ch[c].history1;
            loopState[c] = start[c];
            if (h.version == 2)
            {
                loopState[c].index = loopContext[c][0];
                loopState[c].history0 = (s16)loopContext[c][1];
                loopState[c].history1 = (s16)loopContext[c][2];
            }
        }
        if (!memory)
            memory = (u8*)linearAlloc(2 * Buffers * ChunkBytes);
        if (!memory)
        {
            StopLocked();
            return false;
        }
        for (int c = 0; c < 2; c++)
        {
            Prepare(ids[c], rate, coefs[channels == 2 ? c : 0]);
            //Mono: o mesmo canal nos dois lados (o segundo canal fica parado).
            if (channels == 2)
                SetMix(ids[c], c == 0 ? volume : 0.0f, c == 1 ? volume : 0.0f);
            else
                SetMix(ids[c], c == 0 ? volume : 0.0f, c == 0 ? volume : 0.0f);
            std::memset(buf[c], 0, sizeof buf[c]);
        }
        playing = true;
        nextFill = 0;
        for (int k = 0; k < Buffers; k++)
            if (!Fill(k, k == 0))
                break;
        return true;
    }

    bool MusicStream::Fill(int k, bool first)
    {
        ndspAdpcmData* state = first ? start : nullptr;
        if (nextSample >= samples)
        {
            //No laço, o próximo buffer recomeça do ponto do laço (o começo, na versão 1), com o estado ADPCM dele.
            if (!loop || samples == 0)
                return false;
            nextSample = loopStart;
            state = loopState;
        }
        u32 n = samples - nextSample;
        if (n > ChunkBytes / BytesPerFrame * SamplesPerFrame)
            n = ChunkBytes / BytesPerFrame * SamplesPerFrame;
        u32 bytes = (n + SamplesPerFrame - 1) / SamplesPerFrame * BytesPerFrame;
        for (int c = 0; c < channels; c++)
        {
            u8* data = memory + (c * Buffers + k) * ChunkBytes;
            std::fseek(file, dataOffset[c] + (long)(nextSample / SamplesPerFrame * BytesPerFrame), SEEK_SET);
            size_t got = std::fread(data, 1, bytes, file);
            if (got < bytes)
                std::memset(data + got, 0, bytes - got);
            DSP_FlushDataCache(data, bytes);
            ndspWaveBuf& b = buf[c][k];
            std::memset(&b, 0, sizeof b);
            b.data_adpcm = data;
            b.nsamples = n;
            //Só o primeiro buffer e o que recomeça no ponto do laço levam um estado ADPCM; os outros continuam do
            //estado em que o anterior terminou.
            b.adpcm_data = state ? &state[c] : nullptr;
            ndspChnWaveBufAdd(ids[c], &b);
        }
        nextSample += n;
        return true;
    }

    void MusicStream::Update()
    {
        if (thread && (playing || pendingOpen))
            LightEvent_Signal(&wake);
    }

    bool MusicStream::IsPlaying() const
    {
        if (pendingOpen)
            return true;
        if (!playing)
            return false;
        if (nextSample < samples)
            return true;
        for (int k = 0; k < Buffers; k++)
            if (buf[0][k].status == NDSP_WBUF_QUEUED || buf[0][k].status == NDSP_WBUF_PLAYING)
                return true;
        return false;
    }

    void MusicStream::Stop()
    {
        if (!thread)
        {
            StopLocked();
            return;
        }
        LightLock_Lock(&lock);
        pendingOpen = false;
        StopLocked();
        LightLock_Unlock(&lock);
    }

    void MusicStream::StopLocked()
    {
        if (available)
            for (int c = 0; c < 2; c++)
                if (ids[c] >= 0)
                    ndspChnWaveBufClear(ids[c]);
        if (file)
            std::fclose(file);
        file = nullptr;
        playing = false;
    }

    void MusicStream::SetVolume(float v)
    {
        volume = v;
        if (!available || !playing)
            return;
        if (channels == 2)
        {
            SetMix(ids[0], v, 0.0f);
            SetMix(ids[1], 0.0f, v);
        }
        else
            SetMix(ids[0], v, v);
    }

    void MusicStream::SetPaused(bool paused)
    {
        if (available)
            for (int c = 0; c < 2; c++)
                if (ids[c] >= 0)
                    ndspChnSetPaused(ids[c], paused);
    }
}
