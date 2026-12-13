#include "SoundFile.h"
#include <cstdio>
#include <cstring>

namespace vrassets
{
    namespace
    {
        struct Header
        {
            char magic[4];
            u16 version, channels;
            u32 rate, samples, loop, bytesPerChannel;
        };
        struct ChannelHeader
        {
            u16 coefs[16];
            u16 predScale, history0, history1, pad;
        };
        static_assert(sizeof(Header) == 24, "cabeçalho do .vrs");
        static_assert(sizeof(ChannelHeader) == 40, "canal do .vrs");
    }

    bool Sound::Load(const char* path)
    {
        Free();
        FILE* f = std::fopen(path, "rb");
        if (!f)
            return false;
        Header h;
        ChannelHeader ch[2];
        bool ok = std::fread(&h, sizeof h, 1, f) == 1 && std::memcmp(h.magic, "VRSN", 4) == 0
            && (h.version == 1 || h.version == 2)   //a 2 só acrescenta o ponto do laço, que só a música usa
            && h.channels >= 1 && h.channels <= 2 && std::fread(ch, sizeof ch, 1, f) == 1;
        if (ok)
        {
            rate = h.rate;
            samples = h.samples;
            bytesPerChannel = h.bytesPerChannel;
            channels = h.channels;
            loop = h.loop != 0;
            long pos = sizeof h + sizeof ch;
            for (int c = 0; c < channels && ok; c++)
            {
                std::memcpy(channel[c].coefs, ch[c].coefs, sizeof ch[c].coefs);
                channel[c].start.index = ch[c].predScale;
                channel[c].start.history0 = (s16)ch[c].history0;
                channel[c].start.history1 = (s16)ch[c].history1;
                pos = (pos + 31) & ~31L;   //cada canal começa alinhado em 32 bytes
                channel[c].data = (u8*)linearAlloc(bytesPerChannel ? bytesPerChannel : 1);
                ok = channel[c].data && std::fseek(f, pos, SEEK_SET) == 0
                    && std::fread(channel[c].data, 1, bytesPerChannel, f) == bytesPerChannel;
                if (ok)
                    DSP_FlushDataCache(channel[c].data, bytesPerChannel);
                pos += bytesPerChannel;
            }
        }
        std::fclose(f);
        if (!ok)
            Free();
        return ok;
    }

    bool Sound::BuildSeekTable()
    {
        const u32 Frame = 14, FrameBytes = 8;
        if (seek || channels < 1 || !channel[0].data || samples < Frame * SeekPoints)
            return seek != nullptr;
        seek = new ndspAdpcmData[SeekPoints];
        const s16* coefs = (const s16*)channel[0].coefs;
        const u8* data = channel[0].data;
        s32 h1 = channel[0].start.history0, h2 = channel[0].start.history1;
        int next = 0;
        for (u32 frame = 0; frame * Frame < samples && next < SeekPoints; frame++)
        {
            //O ponto k fica no primeiro quadro ADPCM em k/SeekPoints do som.
            if (frame * Frame >= (u32)((u64)samples * next / SeekPoints) / Frame * Frame)
            {
                seek[next].index = data[frame * FrameBytes];
                seek[next].history0 = (s16)h1;
                seek[next].history1 = (s16)h2;
                next++;
            }
            //Decodifica o quadro: 1 byte de preditor/escala e 14 amostras de 4 bits.
            u8 ps = data[frame * FrameBytes];
            s32 c1 = coefs[(ps >> 4) * 2], c2 = coefs[(ps >> 4) * 2 + 1], scale = 1 << (ps & 15);
            for (u32 i = 0; i < Frame; i++)
            {
                u8 b = data[frame * FrameBytes + 1 + i / 2];
                s32 n = i & 1 ? b & 15 : b >> 4;
                if (n >= 8)
                    n -= 16;
                s32 v = ((n * scale) << 11) + 1024 + c1 * h1 + c2 * h2;
                v >>= 11;
                v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
                h2 = h1;
                h1 = v;
            }
        }
        for (; next < SeekPoints; next++)
            seek[next] = channel[0].start;
        return true;
    }

    const ndspAdpcmData* Sound::Seek(u32 offset, u32* sample) const
    {
        if (!seek || !samples || offset == 0)
            return nullptr;
        int k = (int)((u64)(offset % samples) * SeekPoints / samples);
        if (k <= 0)
            return nullptr;
        *sample = (u32)((u64)samples * k / SeekPoints) / 14 * 14;
        return &seek[k];
    }

    void Sound::Free()
    {
        delete[] seek;
        seek = nullptr;
        for (SoundChannel& c : channel)
        {
            if (c.data)
                linearFree(c.data);
            c.data = nullptr;
        }
        channels = 0;
        rate = samples = bytesPerChannel = 0;
    }
}
