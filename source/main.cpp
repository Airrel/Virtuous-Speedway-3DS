//A inicialização do console e o laço das cenas (source/flow, Docs/07_Flow.md): logo SEGA -> demo da vez -> (START)
//menu -> Loading -> corrida -> ... O 3D está em Docs/04_Render.md, o 2D das duas telas em Docs/05_UI.md e o som em
//Docs/06_Sound.md. SELECT, em qualquer cena, troca a tela de baixo pelo console de estatísticas.
//
//Autoteste: com o arquivo sdmc:/vrport/autotest, roda as 7 demos de referência sem esperar o vblank, grava os traces
//em sdmc:/vrport/<nome>.trace.txt (formato de SimTrace.h, CRLF), escreve sdmc:/vrport/done.txt e sai. Os traces de
//referência ("golden") vêm da reimplementação anterior em C#; a comparação é feita no PC por ferramentas do autor, fora
//do pacote público. Carrega também todos os modelos, texturas e sons do romfs, um de cada vez, e grava
//sdmc:/vrport/datacheck.txt (um FNV-1a por arquivo, DataCheck.h; Docs/03_Data.md).
#include <3ds.h>
#include <cstdio>
#include <vector>
#include <sys/stat.h>
#include "sim.h"
#include "TablesFile.h"
#include "SimTrace.h"
#include "DataCheck.h"
#include "DspFirmware.h"
#include "Game.h"
#include "InputScript.h"
#include "FpsCounter.h"

using namespace vrsim;

namespace
{
    //As demos de referência (os cenários dos traces golden): nome, pista, C8E2 do começo, carro.
    struct GoldenDemo { const char* name; int track; int16_t seed; int car; };
    const GoldenDemo GoldenDemos[] = {
        { "demo_track0", 0, 0, 0 }, { "demo_track1", 1, 2817, 0 }, { "demo_track2", 2, 31047, 0 },
        { "demo_track3", 3, 31047, 0 }, { "demo_track4", 4, 21851, 0 }, { "demo_car1_track0", 0, 21851, 1 },
        { "demo_car2_track4", 4, 17, 2 },
    };

    //O cenário demotrace dos golden: a demo inteira, uma linha de trace por tick.
    bool DemoTrace(const GoldenDemo& d, PhysicsTables& tables)
    {
        vrflow::TrackFiles files;
        if (!vrflow::LoadTrack(d.track, files, d.car))
            return false;
        TrackCollision track(files.map, files.data, files.corners, files.segments);
        RaceState race;
        race.Player.Gears = tables.cars[0].gears;   //na demo, sempre os do Formula
        race.Parameters = CarParameters(tables.cars[0].parameters);
        race.Player.SetCarType(d.car);
        race.Track = (int16_t)d.track;
        race.Scenery.Timer = d.seed;
        Car car;
        PlayerSpeed::UpdateSpeedLimit(car, race, tables);
        DemoDirector::Init(car, race, tables, track);
        char path[96];
        std::snprintf(path, sizeof path, "sdmc:/vrport/%s.trace.txt", d.name);
        FILE* f = std::fopen(path, "wb");
        if (!f)
            return false;
        static char buffer[1 << 16];
        std::setvbuf(f, buffer, _IOFBF, sizeof buffer);
        for (int k = 1; k <= 1200 && race.Demo.Finished == 0; k++)
        {
            for (int fr = 0; fr < 3; fr++)
            {
                DemoDirector::SoundFrame(race);
                if (fr == 0)
                    DemoDirector::Tick(car, race, tables, track, false);
            }
            std::string line = TraceLine(k, race);
            std::fputs(line.c_str(), f);
            std::fputs("\r\n", f);
        }
        std::fclose(f);
        return true;
    }

    void AutoTest(PhysicsTables& tables, PrintConsole& top)
    {
        consoleSelect(&top);
        std::printf("Autoteste: dados... ");
        FILE* report = std::fopen("sdmc:/vrport/datacheck.txt", "wb");
        vrdebug::DataCheckResult data = vrdebug::CheckData(report);
        if (report)
            std::fclose(report);
        std::printf("%d modelos, %d texturas, %d sons, %d erros\n", data.models, data.textures, data.sounds,
            data.failures);
        std::printf("Autoteste: demos dos golden\n");
        for (const GoldenDemo& d : GoldenDemos)
        {
            std::printf("  %s... ", d.name);
            gfxFlushBuffers();
            gfxSwapBuffers();
            std::printf(DemoTrace(d, tables) ? "ok\n" : "ERRO\n");
        }
        FILE* f = std::fopen("sdmc:/vrport/done.txt", "wb");
        if (f)
        {
            std::fputs("done\r\n", f);
            std::fclose(f);
        }
    }

    //Grava o save ao suspender: o HOME e o sono suspendem o jogo sem avisar antes, e é a última chance de gravar
    //(o jogo pode ser fechado pelo menu HOME). O libctru chama o gancho de dentro do
    //aptMainLoop, na thread principal, entre dois quadros: nada da cena está no meio de uma gravação.
    void OnApt(APT_HookType hook, void* param)
    {
        if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT)
            static_cast<vrflow::Game*>(param)->save.Flush();
    }
}

int main()
{
    gfxInitDefault();
    PrintConsole top, bottom;
    consoleInit(GFX_BOTTOM, &bottom);

    bool isNew = false;
    APT_CheckNew3DS(&isNew);
    if (isNew)
        osSetSpeedupEnable(true);   //804 MHz e cache L2 no New 3DS

    PhysicsTables tables;
    std::vector<uint8_t> bin;
    Result rc = romfsInit();
    bool ok = !rc && vrflow::ReadFile("romfs:/tables/Physics.bin", bin) && LoadTables(bin, tables);
    if (!ok)
    {
        std::printf("Erro: romfs ou Physics.bin (romfsInit %08lX)\nSTART sai.\n", rc);
        while (aptMainLoop())
        {
            gspWaitForVBlank();
            hidScanInput();
            if (hidKeysDown() & KEY_START)
                break;
        }
        romfsExit();
        gfxExit();
        return 0;
    }
    Trig::Init(tables.sine);

    struct stat st;
    if (stat("sdmc:/vrport/autotest", &st) == 0)
    {
        consoleInit(GFX_TOP, &top);
        AutoTest(tables, top);
        romfsExit();
        gfxExit();
        return 0;
    }

    vrrender::Renderer renderer;
    if (!renderer.Init())
    {
        std::printf("Erro: citro3d\n");
        romfsExit();
        gfxExit();
        return 0;
    }
    vrrender::SpriteBatch sprites;
    vrrender::DemoScreens demoScreens;
    vrrender::RaceHud raceHud;
    //O som: sem o DSP ou com algum arquivo faltando, o jogo segue (mudo no que faltar). Sem o firmware do DSP no SD, ele
    //é extraído do próprio console (DspFirmware.h) e o aviso fica 3 s na tela de baixo.
    if (vraudio::EnsureDspFirmware() == vraudio::DspFirmwareStatus::Extracted)
    {
        std::printf("Som: %s\ne gravado em sdmc:/3ds/dspfirm.cdc\n(so nesta primeira vez)\n",
            vraudio::DspFirmwareMessage());
        for (int i = 0; i < 180 && aptMainLoop(); i++)
            gspWaitForVBlank();
        consoleClear();
    }
    vraudio::Init();
    static vraudio::RaceSound sound;
    sound.Load();
    if (!sprites.Init() || !demoScreens.Load() || !raceHud.Load())
    {
        std::printf("Erro: 2D (sprite ou romfs:/ui)\n");
        renderer.Exit();
        romfsExit();
        gfxExit();
        return 0;
    }
    //O contador de FPS da tela de baixo, em todas as cenas.
    static vrrender::FpsCounter fpsCounter;
    if (fpsCounter.Load())
    {
        fpsCounter.sprites = &sprites;
        renderer.SetBottomOverlay(&vrrender::FpsCounter::Overlay, &fpsCounter);
    }

    vrflow::Game game{ renderer, sprites, demoScreens, raceHud, sound, tables };
    game.isNew = isNew;
    game.ApplyVolumes();
    //No New 3DS desenha todo quadro (60 FPS); no Old 3DS, 3 quadros lógicos por desenho (20 FPS, um desenho
    //por tick do jogo, que roda a cada 3 quadros).
    game.logicPerDraw = isNew ? 1 : 3;
    game.fps = 60 / game.logicPerDraw;
    C3D_FrameRate((float)game.fps);

    vrdebug::LoadInputScript();   //o roteiro de teclas do emulador (sdmc:/vrport/keys.txt), se existir
    aptHookCookie aptCookie;
    aptHook(&aptCookie, OnApt, &game);
    vrflow::SceneId scene = vrflow::SceneId::Logo;
    while (scene != vrflow::SceneId::Quit && aptMainLoop())
    {
        switch (scene)
        {
            case vrflow::SceneId::Logo: scene = vrflow::RunLogo(game); break;
            case vrflow::SceneId::Demo: scene = vrflow::RunDemo(game); break;
            case vrflow::SceneId::Menu: scene = vrflow::RunMenu(game); break;
            case vrflow::SceneId::Loading: scene = vrflow::RunLoading(game); break;
            case vrflow::SceneId::Race: scene = vrflow::RunRace(game); break;
            case vrflow::SceneId::Records: scene = vrflow::RunRecords(game); break;
            case vrflow::SceneId::Quit: break;
        }
        //Grava a cada troca de cena (só o que mudou, se mudou).
        game.save.Flush();
    }
    aptUnhook(&aptCookie);
    game.save.Flush();
    game.raceAssets.reset();
    demoScreens.Free();
    raceHud.Free();
    sound.Free();
    vraudio::Exit();
    renderer.SetBottomOverlay(nullptr, nullptr);
    fpsCounter.Free();
    sprites.Exit();
    renderer.Exit();
    romfsExit();
    gfxExit();
    return 0;
}
