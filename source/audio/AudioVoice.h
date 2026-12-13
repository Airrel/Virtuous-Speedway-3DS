//As vozes do jogo no ndsp (Docs/06_Sound.md):
//- Voice: um canal do DSP tocando um som da memória (.vrs mono, DSP-ADPCM), uma vez ou em loop;
//- MusicStream: a música lida do romfs por partes (streaming), em estéreo com dois canais do DSP (o ndsp só toca
//  ADPCM em mono).
//A Voice não usa threads: Update() a cada quadro desenhado põe de volta na fila o que o DSP já tocou. A MusicStream lê
//o romfs numa thread própria (abrir o arquivo e encher os buffers no quadro do jogo dava uma congelada no checkpoint,
//no aparelho); o Update dela só acorda essa thread.
#pragma once
#include <3ds.h>
#include <cstdio>
#include "SoundFile.h"

namespace vraudio
{
    //ndspInit com a saída em estéreo. Sem o firmware do DSP (sdmc:/3ds/dspfirm.cdc) o jogo roda mudo.
    bool Init();
    void Exit();
    bool Available();

    class Voice
    {
    public:
        void Bind(int channel) { id = channel; }
        //Reinicia o canal com o som. O som tem que viver enquanto toca. offset: a amostra onde começar
        //(só com os pontos de busca do som, Sound::BuildSeekTable; sem eles, do início).
        void Play(const vrassets::Sound& sound, bool loop, u32 offset = 0);
        //A amostra do som que toca agora (0 parado).
        u32 Position() const;
        void Stop();
        bool IsPlaying() const;
        //Volume linear e pitch (multiplica a taxa do som).
        void SetVolume(float volume);
        void SetPitch(float pitch);
        //Passa-baixa Butterworth de 2ª ordem no DSP (o biquad do canal), em Hz; 0 = sem. Vale a partir do próximo
        //Play (o ndspChnReset do Play o limparia) e já no que toca.
        void SetLowPass(float hz);
        float Volume() const { return volume; }
        //No loop, põe de volta na fila o buffer que terminou.
        void Update();
        int Channel() const { return id; }
        void SetPaused(bool paused) { if (Available() && id >= 0) ndspChnSetPaused(id, paused); }

    private:
        int id = -1;
        const vrassets::Sound* sound = nullptr;
        bool loop = false, playing = false;
        float volume = 1.0f, pitch = 1.0f, lowPass = 0.0f;
        void ApplyFilter();
        //Dois buffers com os mesmos dados no loop: cada um começa do estado ADPCM do início do som.
        ndspWaveBuf buf[2];
        ndspAdpcmData start[2];
        u32 bufStart[2] = { 0, 0 };   //a amostra do som onde cada buffer começa
        void Queue(int k, u32 from = 0, const ndspAdpcmData* state = nullptr);
    };

    class MusicStream
    {
    public:
        MusicStream() = default;
        MusicStream(const MusicStream&) = delete;
        MusicStream& operator=(const MusicStream&) = delete;
        ~MusicStream();
        //Os dois canais do DSP (esquerdo e direito).
        void Bind(int left, int right) { ids[0] = left; ids[1] = right; }
        //Pede a música: a thread de leitura abre o arquivo e começa a tocar logo em seguida. looping: volta ao começo no
        //fim (a música dos menus); sem ele, toca uma vez (a da corrida e o sound test).
        bool Play(const char* path, bool looping = false);
        void Stop();
        bool IsPlaying() const;
        void SetVolume(float volume);
        float Volume() const { return volume; }
        void Update();
        void SetPaused(bool paused);

    private:
        static const int Buffers = 4;
        static const u32 ChunkBytes = 8192;           //por canal: 14.336 amostras (~0,33 s a 44,1 kHz)
        int ids[2] = { -1, -1 };
        FILE* file = nullptr;
        int channels = 0;
        u32 rate = 0, samples = 0, nextSample = 0;
        long dataOffset[2] = { 0, 0 };
        u16 coefs[2][16];
        ndspAdpcmData start[2];
        //O ponto do laço (.vrs versão 2, as músicas gravadas da ROM com introdução): a amostra onde o laço recomeça
        //e o estado ADPCM nela; na versão 1, o começo.
        u32 loopStart = 0;
        ndspAdpcmData loopState[2];
        u8* memory = nullptr;                         //Buffers x canais x ChunkBytes, memória linear
        ndspWaveBuf buf[2][Buffers];
        float volume = 1.0f;
        bool playing = false;
        int nextFill = 0;                             //o próximo buffer a terminar (a ordem da fila)
        bool Fill(int k, bool first);

        //A thread de leitura. O lock protege o arquivo, os buffers e o pedido; o quadro do jogo só o segura no Play e
        //no Stop (no máximo o tempo de uma leitura de 8 KiB).
        Thread thread = nullptr;
        LightLock lock;
        LightEvent wake;
        volatile bool quit = false;
        bool pendingOpen = false, pendingLoop = false, loop = false;
        char pendingPath[128];
        bool StartThread();
        static void ThreadMain(void* arg);
        bool Open(const char* path);
        void StopLocked();
    };
}
