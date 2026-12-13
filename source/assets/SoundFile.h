//Sons convertidos pelo tools/convert_sounds.py (.vrs, DSP-ADPCM, formato em Docs/03_Data.md): os dados de cada canal
//em memória linear, prontos para um ndspWaveBuf com NDSP_ENCODING_ADPCM.
#pragma once
#include <3ds.h>

namespace vrassets
{
    struct SoundChannel
    {
        u16 coefs[16];        //para ndspChnSetAdpcmCoefs
        ndspAdpcmData start;  //preditor/escala do 1º quadro e histórico (0, 0)
        u8* data = nullptr;   //memória linear
    };

    class Sound
    {
    public:
        u32 rate = 0, samples = 0, bytesPerChannel = 0;
        int channels = 0;
        bool loop = false;
        SoundChannel channel[2];
        ndspAdpcmData* seek = nullptr;   //SeekPoints estados (BuildSeekTable)

        Sound() = default;
        Sound(const Sound&) = delete;
        Sound& operator=(const Sound&) = delete;
        ~Sound() { Free(); }

        bool Load(const char* path);
        void Free();
        //Pontos de busca para começar a tocar no meio (o loop longo do motor do Prototype, Docs/06_Sound.md): o estado
        //do ADPCM do canal 0 a cada 1/SeekPoints do som, achado decodificando o som uma vez.
        //Sem eles, o som só começa do início.
        static const int SeekPoints = 32;
        bool BuildSeekTable();
        //O ponto de busca mais perto antes da amostra (a amostra dele vai para *sample), ou nullptr.
        const ndspAdpcmData* Seek(u32 offset, u32* sample) const;
    };
}
