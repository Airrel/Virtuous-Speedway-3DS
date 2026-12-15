//A demo da tela de título: a pista e o carro da vez (FEB6 / FEB5), o relógio do cenário vindo da demo anterior (C8E2),
//o tick da demo (o jogo guia, o roteiro move a câmera) e o 2D das duas telas (DemoScreens). O controle só lê START (e
//A ou Y, o confirmar do 3DS), que o DemoDirector usa para fechar as faixas, tocar o $9D e sair (Demo.Finished = 2):
//o menu, direto (cena leve). No fim do roteiro (Finished = 1) a rotação passa à pista seguinte ($BBF4) e volta ao
//logo.
#include "Game.h"
#include "InputScript.h"
#include "Settings.h"
#include "VersionLabel.h"
#include <cstdio>

using namespace vrsim;

namespace vrflow
{
    namespace
    {
        //Guarda o C8E2 e, se a demo terminou sozinha, passa à pista seguinte (e, depois das 5,
        //ao carro seguinte).
        void FinishDemo(Game& game, int16_t timer, bool advance)
        {
            game.sceneryTimer = timer;
            if (!advance)
                return;
            if (++game.demoTrack >= TrackCount)
            {
                game.demoTrack = 0;
                game.demoCar = (game.demoCar + 1) % CarTypes;
            }
        }
    }

    SceneId RunDemo(Game& game)
    {
        vrrender::Renderer& renderer = game.renderer;
        vrrender::SpriteBatch& sprites = game.sprites;
        PhysicsTables& tables = game.tables;
        int trackIndex = game.demoTrack;
        TrackFiles files;
        vrrender::RaceView view;
        consoleClear();
        if (!LoadTrack(trackIndex, files, game.demoCar) || !view.Load(trackIndex, game.demoCar, tables.aiProfileIndex))
        {
            std::printf("Erro: arquivos da pista %s\n", Tracks[trackIndex]);
            return SceneId::Quit;
        }
        TrackCollision track(files.map, files.data, files.corners, files.segments);
        RaceState race;
        //Na demo o câmbio e os parâmetros são sempre os do Formula: só o C8C8 muda com FEB5.
        race.Player.Gears = tables.cars[0].gears;
        race.Parameters = CarParameters(tables.cars[0].parameters);
        race.Player.SetCarType(game.demoCar);
        race.Track = (int16_t)trackIndex;
        race.Scenery.Timer = game.sceneryTimer;
        race.Overlay.Records = game.Records().Ranking;  //o ranking da demo: o gravado ou o da ROM
        Car car;
        PlayerSpeed::UpdateSpeedLimit(car, race, tables);
        DemoDirector::Init(car, race, tables, track);
        view.Store(race, car);
        view.SetVideo(VideoSettings::Options(game.save));   //o 3D e o céu da VIDEO SETTINGS, como as câmeras da demo
        game.sound.StopAll();
        game.sound.SetBank(vraudio::RaceSound::Bank::Demo);

        Stats stats;
        int phase = 0;
        bool pendingStart = false;
        while (aptMainLoop())
        {
            vrdebug::ScanInput();
            u32 down = vrdebug::KeysDown();
            game.ToggleStats(down, vrdebug::KeysHeld());
            //O aperto fica guardado até o tick.
            if (down & (KEY_START | KEY_SELECT | KEY_A | KEY_Y))
                pendingStart = true;
            //Os quadros lógicos deste desenho (o tick roda na fase 0 de 3).
            int drawn = phase;
            for (int k = 0; k < game.logicPerDraw && race.Demo.Finished == 0; k++)
            {
                drawn = phase;
                //Um comando por quadro ao driver de som ($21CA).
                uint8_t command = DemoDirector::SoundFrame(race);
                if (command != 0)
                    game.sound.Play(command);
                if (phase == 0)
                {
                    view.Store(race, car);
                    u64 start = svcGetSystemTick();
                    DemoDirector::Tick(car, race, tables, track, pendingStart);
                    stats.Tick(svcGetSystemTick() - start);
                    pendingStart = false;
                }
                phase = (phase + 1) % 3;
            }
            if (race.Demo.Finished != 0)
            {
                game.sound.StopAll();
                bool menu = race.Demo.Finished == 2;
                FinishDemo(game, race.Scenery.Timer, !menu); //$BBF4: só sem START
                return menu ? SceneId::Menu : SceneId::Logo;
            }
            game.sound.Update();

            renderer.BeginFrame();
            sprites.NewFrame();
            sprites.drawCalls = 0;
            //A janela do 3D (as faixas pretas da demo): linhas ViewTop..ViewBottom de 224; -1 ou topo = fundo: sem 3D.
            int viewTop = race.Screen.ViewTop, viewBottom = race.Screen.ViewBottom;
            if (viewTop == -1 || viewTop == viewBottom)
                renderer.SetViewWindow(0, 0);
            else
                renderer.SetViewWindow(vrrender::DemoScreens::Px(viewTop), vrrender::DemoScreens::Px(viewBottom + 1));
            //O primeiro olho define o 3D (SetStereo na vista); o segundo só existe com o controle do 3D aberto.
            //Com a janela do 3D vazia, a vista não lê o controle do 3D: um olho só. O 2D da tela de cima fica no
            //plano da tela.
            int eyes = renderer.ViewHidden() ? 1 : 0;
            for (int eye = 0; eye < (eyes ? eyes : renderer.Eyes()); eye++)
            {
                renderer.BeginEye(eye);
                if (!renderer.ViewHidden())
                    view.Draw(renderer, race, car, drawn / 3.0f);
                sprites.Begin(400);
                game.demoScreens.DrawTop(sprites, race);
                sprites.End();
            }
            if (!game.showStats)
            {
                renderer.BeginBottom();
                sprites.Begin(320);
                game.demoScreens.DrawBottom(sprites, race, tables);
                vrrender::DrawVersion(sprites);   //a versão no canto de baixo à esquerda
                sprites.End();
            }
            renderer.EndFrame();
            stats.Frame(game.fps, true);
            if (game.showStats && stats.frames % game.fps == 0)
            {
                char title[48];
                std::snprintf(title, sizeof title, "DEMO %d de %d: %s", trackIndex + 1, TrackCount, Tracks[trackIndex]);
                game.PrintHeader(title);
                std::printf("tick %5d  registro %2d     \n", stats.ticks, race.Demo.Record);
                game.PrintStats(stats);
                std::printf("L+R+B: 2D  START: menu\n");
            }
        }
        return SceneId::Quit;
    }
}
