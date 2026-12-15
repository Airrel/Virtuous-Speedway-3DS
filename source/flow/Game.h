//O fluxo do jogo (Docs/07_Flow.md): o estado que as cenas compartilham (o console, a rotação das demos, as escolhas
//da corrida, a fita do replay e o save). Cada cena é uma função Run*(Game&) num arquivo desta pasta: roda até sair e
//devolve a próxima; o laço do main.cpp chama a da vez. As cenas leves (Logo, Demo, Menu, Records) entram direto; a
//corrida, pesada, passa pela Loading, para a cena anterior já ter saído da memória.
#pragma once
#include <3ds.h>
#include <cstdint>
#include <memory>
#include <vector>
#include "sim.h"
#include "Renderer.h"
#include "SpriteBatch.h"
#include "DemoScreens.h"
#include "RaceHud.h"
#include "RaceView.h"
#include "RaceSound.h"
#include "SaveSystem.h"

namespace vrflow
{
    enum class SceneId { Logo, Demo, Menu, Loading, Race, Records, Quit };

    const int TrackCount = 5, CarTypes = 3;
    extern const char* const Tracks[TrackCount];

    struct TrackFiles
    {
        std::vector<uint8_t> map, data, corners, segments;
    };
    bool ReadFile(const char* path, std::vector<uint8_t>& out);
    //As tabelas da pista e os cantos do carro (car: o tipo, 0..2).
    bool LoadTrack(int index, TrackFiles& files, int car);

    //O que a Loading carrega para a corrida (a cena pesada), e a corrida usa e libera.
    struct RaceAssets
    {
        TrackFiles files;
        vrrender::RaceView view;
    };

    //As estatísticas de uma cena, no console da tela de baixo (SELECT).
    struct Stats
    {
        int ticks = 0, frames = 0, late = 0;
        u64 simSum = 0, simWorst = 0;     //simulação por tick (relógio do sistema)
        float gpuSum = 0, gpuWorst = 0;   //desenho na GPU por quadro (ms, C3D_GetDrawingTime)
        float cpuSum = 0, cpuWorst = 0;   //montagem do quadro na CPU (ms, C3D_GetProcessingTime)
        u64 lastFrame = 0;

        void Tick(u64 spent);
        //Depois do EndFrame: os tempos do quadro anterior e os atrasos (counting: fora da pausa).
        void Frame(int fps, bool counting);
    };

    struct Game
    {
        vrrender::Renderer& renderer;
        vrrender::SpriteBatch& sprites;
        vrrender::DemoScreens& demoScreens;
        vrrender::RaceHud& raceHud;
        vraudio::RaceSound& sound;
        vrsim::PhysicsTables& tables;
        bool isNew = false;
        //Quadros lógicos de 60 Hz por desenho: 1 no New 3DS (60 FPS), 3 no Old (20 FPS).
        int logicPerDraw = 1, fps = 60;
        bool showStats = false;         //o console na tela de baixo em vez do 2D (SELECT; na corrida, L+R+B na pausa)

        //A rotação das demos: a pista da próxima (FEB6), o carro (FEB5) e o relógio do cenário (C8E2) entre elas.
        int demoTrack = 0, demoCar = 0;
        int16_t sceneryTimer = 0;
        //As escolhas para a corrida (C89C pista, C8C8 carro, C30F câmbio, C80E bit 5 Time Attack) e as
        //últimas de cada modo, às quais os menus voltam (0 Virtua Racing: FEB1, FEA9, FEA5; 1 Time Attack: FEB2, FEAA,
        //FEA7).
        int raceTrack = 0, raceCar = 0;
        bool manualGearbox = false, timeAttack = false;
        int savedCar[2] = { 0, 0 }, savedTrack[2] = { 0, 0 };
        bool savedManual[2] = { false, false };
        int Mode() const { return timeAttack ? 1 : 0; }
        //O Time Attack: o painel LAPS (FEA8) e as voltas dele ($88D44C, C310); a TA RESULT volta ao COURSE SELECT do
        //Time Attack ($891862 -> $88D4A4).
        static const int LapChoiceCount = 4;
        static const int LapChoices[LapChoiceCount];
        int savedLaps = 0;
        bool backToTimeAttackCourse = false;
        //O replay (RaceReplay.cpp): a fita da última corrida ($C9A0..$EEFF), o replay a tocar (C80E bit 3), o RESULT
        //depois dele, o RESULT da corrida gravada no save e o carro, o câmbio e o LEVEL da corrida da fita.
        vrsim::ReplayTape tape;
        bool replayPlaying = false, replayReturning = false, replaySaved = false;
        int replayCar = 0, replayLevel = SaveSystem::DefaultLevel;
        bool replayManual = false;
        bool HasSavedReplay() { return save.Replay() != nullptr; }
        //O volume das OPTIONS: o save guarda 0..100, a tela e o som usam passos de 10.
        int VolumeStep(const char* label)
        {
            int v = (save.GetAudioSetting(label) + 5) / 10;
            return v < 0 ? 0 : v > vraudio::RaceSound::VolumeSteps ? vraudio::RaceSound::VolumeSteps : v;
        }
        //Os 4 canais da AUDIO SETTINGS, na ordem da página.
        static const int VolumeChannels = 4;
        static const char* VolumeLabel(int channel)
        {
            const char* const labels[VolumeChannels] = { SaveSystem::MasterMixLabel, SaveSystem::EngineVolumeLabel,
                SaveSystem::MusicVolumeLabel, SaveSystem::SFXVolumeLabel };
            return labels[channel];
        }
        void SetVolumes(const int* steps) { sound.SetVolumes(steps[0], steps[1], steps[2], steps[3]); }
        void ApplyVolumes()
        {
            int steps[VolumeChannels];
            for (int i = 0; i < VolumeChannels; i++)
                steps[i] = VolumeStep(VolumeLabel(i));
            SetVolumes(steps);
        }
        //A corrida com as 5 voltas (a fita e o resultado) vai para o save na hora.
        void StoreReplay(vrsim::RecordBook& book);
        //O replay gravado na fita e no livro (Type, Track, Laps, RaceBest). false sem replay ou ilegível.
        bool LoadReplay(vrsim::RecordBook& book);
        //O save e os recordes: o livro é montado na primeira consulta, com os padrões da ROM e, por cima, o gravado;
        //SaveRecords o grava na hora (depois da NAME ENTRY e do Time Attack).
        SaveSystem save;
        std::unique_ptr<vrsim::RecordBook> records;
        vrsim::RecordBook& Records();
        void SaveRecords();
        //O LEVEL das OPTIONS (FDA9), 0..2.
        int Level();
        //A cena que a Loading carrega e os dados dela.
        SceneId afterLoading = SceneId::Race;
        std::unique_ptr<RaceAssets> raceAssets;

        //SELECT nas cenas fora da corrida: troca a tela de baixo pelo console. Devolve true se trocou.
        bool ToggleStats(u32 down);
        //A troca em si; a corrida a chama pelo L+R+B da pausa, porque lá o SELECT abre a VIDEO SETTINGS.
        void FlipStats();
        //Apaga o console só se ele está na tela de baixo. O console desenha direto no quadro da tela de baixo (sem
        //buffer duplo): apagá-lo com o 2D à mostra deixava a tela preta enquanto a cena seguinte carregava (o QUIT da
        //corrida).
        void ClearConsole();
        //As linhas comuns do console: aparelho, versão, a cena e o som.
        void PrintHeader(const char* scene) const;
        void PrintStats(const Stats& s) const;
    };

    SceneId RunLogo(Game& game);
    SceneId RunDemo(Game& game);
    SceneId RunMenu(Game& game);
    SceneId RunLoading(Game& game);
    SceneId RunRace(Game& game);
    SceneId RunRecords(Game& game);
}
