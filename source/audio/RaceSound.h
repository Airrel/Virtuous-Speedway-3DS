//O "driver" de som da corrida, da demo e dos menus: recebe os comandos do driver SMPS do original e os toca com
//gravações (Docs/06_Sound.md). Três fontes fixas: música ($81..$9F, a nova corta a anterior), motor ($A0..$A2: um
//loop do 32X a cada $40 do valor, o mais próximo tocando, com transição curta na troca; mais a cópia desafinada do
//túnel) e efeito ($A6..$A9 e $B0..$D2, um por vez, com a prioridade do driver); $F0..$FF silenciam tudo. Três bancos
//(comando -> gravação): o da demo, o da corrida e o dos menus (as músicas dos menus e os efeitos $A8 / $A9); um
//comando fora do banco atual é ignorado.
#pragma once
#include <cstdint>
#include "AudioVoice.h"

namespace vraudio
{
    class RaceSound
    {
    public:
        enum class Bank { Demo, Race, Menu };

        //Carrega os efeitos, as vozes e os loops do motor (memória; a música vem do romfs ao tocar).
        bool Load();
        void Free();
        void SetBank(Bank bank);

        void Play(int command);
        //O sound test das OPTIONS: música (uma vez), efeito ou voz pelo comando, fora dos bancos.
        void PlayTest(int command);
        //frequency: C8760, $1A5E = marcha lenta ($232E)
        void SetEngine(int frequency);
        void FadeMusic(int frames);
        //O volume da música, 1 = o cheio (a música saindo com o fade dos menus).
        void SetMusicLevel(float level);
        //Os volumes da AUDIO SETTINGS: MASTER (tudo), ENGINE (o motor), MUSIC e SFX (efeitos e vozes), de 0 a
        //VolumeSteps; o máximo é o nível cheio, e cada passo abaixo tira 3 dB (0 = mudo). O master multiplica os outros
        //três.
        static const int VolumeSteps = 10;
        void SetVolumes(int master, int engine, int music, int sfx);
        void MusicFrame();
        void StopAll();
        //A pausa: tudo para e volta de onde estava.
        void SetPaused(bool paused);
        //A cada quadro desenhado: o streaming da música e os loops.
        void Update();

        //Para o console de estatísticas.
        int Loaded() const { return loaded; }
        int LastCommand() const { return lastCommand; }

    private:
        static const int EngineVoices = 4, LoopsPerCar = 32, Cars = 3;
        struct EngineLoop { int value = 0; vrassets::Sound sound; };
        struct LoopSet { int count = 0; EngineLoop loops[LoopsPerCar]; };

        Bank bank = Bank::Race;
        vrassets::Sound effects[0x40];          //$A0..$DF: efeitos, vozes, luzes e os dos menus
        LoopSet engineLoops[Cars];
        MusicStream music;
        Voice engine[EngineVoices];             //0, 1: o motor (o loop atual e o que sai na troca); 2, 3: a cópia do túnel
        Voice effect;
        int loaded = 0, lastCommand = 0;

        int engineCommand = 0;
        LoopSet* engineSet = nullptr;
        bool engineOn = false, tunnel = false;
        int sourceLoop[EngineVoices] = { -1, -1, -1, -1 };
        int zone = -1, fadingZone = -1, fade = 0, slot = 0;   //o loop atual (na voz slot), o que sai e os quadros da troca
        int engineFrequency = 0x1A5E;
        int effectPriority = 0;
        float musicFadeStep = 0.0f;
        float musicGain = 1.0f, sfxGain = 1.0f, engineGain = 1.0f, musicLevel = 1.0f;

        void PlayEffect(int command);
        void PlayLoop(int car, int voice, int k, float weight, float ratio);
        void StopEngine();
        void SetTunnel(bool on);
        const vrassets::Sound* FindEffect(int command) const;
        const char* FindMusic(int command) const;
    };
}
