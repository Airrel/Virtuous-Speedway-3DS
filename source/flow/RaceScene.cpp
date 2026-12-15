//A corrida, o Time Attack e o INSTANT REPLAY, com o que a Loading carregou (Game::raceAssets) e as escolhas do Menu.
//START pausa (PAUSE na tela de cima). Com o som.
//  - pausa: o menu na tela de baixo, sobre uma sombra, no desenho das OPTIONS: CONTINUE e QUIT (cima/baixo andam; A
//    ou Y escolhem; B ou START continuam). QUIT sai para o menu (no replay, de volta ao RESULT); o SELECT da pausa abre
//    a VIDEO SETTINGS, que muda na hora vendo a corrida, e o L+R+B da pausa troca a tela de baixo pelo console de
//    estatísticas (na corrida o SELECT não faz isso: ficou para o vídeo, à mão sem sair da pausa);
//  - controle: os botões de cada ação vêm da CONTROL SETTINGS (Settings.h, RaceBindings);
//  - corrida: o pad de cada tick vai para a fita (InstantReplay.RecordInput); no fim da sequência do fim ($43D0), as
//    voltas na fita, o resultado no RecordBook e, com as 5 voltas, o replay no save; depois a Records (NAME ENTRY e
//    RESULT), leve, sem a Loading;
//  - Time Attack ($885100 / $885308): sem oponentes, as voltas do painel LAPS; no fim, as melhores voltas no save e a
//    TA RESULT;
//  - replay (Game::replayPlaying, o YES do RESULT): a fita no lugar do controle (C80E bit 3), a música $9A, sem
//    relógio nem motor; o controle vai ao diretor das câmeras (A ou Y livre, B as de TV, X as vistas da corrida). No
//    fim, a Records de novo, sem a NAME ENTRY.
#include "Game.h"
#include "InputScript.h"
#include <cstdio>
#include "MenuRig.h"
#include "OptionsPanel.h"
#include "TextureFile.h"

using namespace vrsim;

namespace vrflow
{
    namespace
    {
        //O controle da corrida para o pad do Mega Drive ($C971): d-pad <- / -> (bits 2 e 3), a
        //ação ACCEL acelera (bit 4; o Y também, se nenhuma ação o usa), BRAKE freia (bit 6); SHIFT UP / SHIFT DOWN trocam
        //a marcha (MT); VIEW troca a câmera. Padrões: A, B, R, L e X (RaceBindings). O Circle Pad é a direção analógica do
        //port (Input.Analog): fora da zona morta 0,2, de 24 a 127; de 0,9 em diante, 127.
        struct RaceInput
        {
            uint8_t pendingShifts = 0, pendingButtons = 0;
            RaceBindings::Map map;

            //Uma vez por quadro desenhado: as bordas caem em qualquer quadro e ficam até o tick.
            void Read(u32 down)
            {
                if (down & map.keys[RaceBindings::ShiftUp]) pendingShifts |= 0x02;
                if (down & map.keys[RaceBindings::ShiftDown]) pendingShifts |= 0x01;
                if (down & map.keys[RaceBindings::View]) pendingButtons |= 0x04;
            }

            //No quadro do tick, antes dele.
            void Apply(RaceState& race, u32 held)
            {
                int pad = 0;
                if (held & KEY_DLEFT) pad |= 1 << 2;
                if (held & KEY_DRIGHT) pad |= 1 << 3;
                if (held & (map.keys[RaceBindings::Accel] | map.extraAccel)) pad |= 1 << 4;
                if (held & map.keys[RaceBindings::Brake]) pad |= 1 << 6;
                race.Input.Pad = (uint8_t)pad;
                race.Input.Analog = Analog();
                race.Input.Shift = pendingShifts;
                race.Input.Buttons = pendingButtons;
                pendingShifts = 0;
                pendingButtons = 0;
            }

            //O Circle Pad do libctru vai a cerca de +-156; normalizado para -1..1 antes da zona morta. O sinal é
            //invertido: positivo no Input.Analog é para a esquerda.
            static int8_t Analog()
            {
                const float DeadZone = 0.2f, Full = 0.9f, CircleRange = 156.0f;
                const int Minimum = 24, Maximum = 127;
                circlePosition cp;
                hidCircleRead(&cp);
                float x = cp.dx / CircleRange;
                float a = x < 0.0f ? -x : x;
                if (a < DeadZone)
                    return 0;
                float k = (a - DeadZone) / (Full - DeadZone);
                if (k > 1.0f)
                    k = 1.0f;
                int limit = (int)(Minimum + k * (Maximum - Minimum) + 0.5f);
                return (int8_t)(x < 0.0f ? limit : -limit);
            }
        };

        const uint8_t ReplayMusic = 0x9A, DriverCommands = 0xF0;
        const int ReplayMusicFade = 48;   //$2066 (FF8504 = $30)

        //O controle de verdade do replay (C86C segurados, C86D apertos desde o tick
        //anterior) e o X, a tecla de câmera da corrida.
        struct ReplayInput
        {
            int held = 0, pressed = 0;
            bool nextView = false;

            void Read(u32 down, u32 keys)
            {
                held = MenuPad::Read(keys);
                pressed |= MenuPad::Read(down);
                nextView |= (down & KEY_X) != 0;
            }

            void Apply(RaceState& race)
            {
                race.Replay.PadHeld = (uint8_t)held;
                race.Replay.PadPressed = (uint8_t)pressed;
                race.Replay.NextView = nextView;
                pressed = 0;
                nextView = false;
            }
        };

        //O menu da pausa: CONTINUE / QUIT ou a VIDEO SETTINGS, no atlas das OPTIONS.
        struct PauseMenu
        {
            enum class Page { Menu, Video };
            static const int BlinkFrames = 16;      //o cursor da VIDEO SETTINGS: aceso 16 quadros de 60 Hz, apagado 16
            vrassets::UiLayout layout;
            C3D_Tex atlas{};
            bool loaded = false;
            OptionsPanel panel;
            VideoPage video;
            Page page = Page::Menu;
            int item = 0, frame = 0;

            bool Load()
            {
                if (!layout.Load("romfs:/ui/Options.txt") || !vrassets::LoadTexture("romfs:/ui/Options.t3x", atlas))
                    return false;
                loaded = true;
                panel.Bind(layout, atlas, 8);
                return true;
            }
            ~PauseMenu()
            {
                if (loaded)
                    C3D_TexDelete(&atlas);
            }
            void Open()
            {
                page = Page::Menu;
                item = OptionsPanel::ContinueItem;
            }
            void Draw(Game& game)
            {
                vrrender::SpriteBatch& sprites = game.sprites;
                sprites.Begin(320);
                sprites.Fill(0.0f, 0.0f, 320.0f, 240.0f, 0x000000BF);   //a sombra (alpha 0,75)
                if (loaded)
                {
                    if (page == Page::Video)
                        panel.Draw(game, sprites, frame, OptionsPanel::Page::Video, video.item,
                            frame / BlinkFrames % 2 == 0, nullptr, nullptr, nullptr);
                    else
                        panel.Draw(game, sprites, 0, OptionsPanel::Page::Pause, item, true, nullptr, nullptr, nullptr);
                }
                sprites.End();
                frame++;
            }
        };

        //A cena que vem depois da corrida, com o som parado e os dados da corrida liberados.
        SceneId Leave(Game& game, SceneId next)
        {
            game.sound.SetPaused(false);
            game.sound.StopAll();
            game.raceAssets.reset();
            return next;
        }
    }

    SceneId RunRace(Game& game)
    {
        vrrender::Renderer& renderer = game.renderer;
        vrrender::SpriteBatch& sprites = game.sprites;
        vrrender::RaceHud& hud = game.raceHud;
        PhysicsTables& tables = game.tables;
        if (!game.raceAssets)
            return SceneId::Logo;
        RaceAssets& assets = *game.raceAssets;
        vrrender::RaceView& view = assets.view;
        //O replay usa o carro e o câmbio da fita (a gravada no save pode ser de outra corrida); a Records os pôs em
        //raceCar / manualGearbox e a pista em raceTrack.
        bool replay = game.replayPlaying;
        game.replayPlaying = false;
        bool timeAttack = !replay && game.timeAttack;
        int lapChoice = game.savedLaps < 0 ? 0 : game.savedLaps >= Game::LapChoiceCount ? Game::LapChoiceCount - 1
            : game.savedLaps;
        int trackIndex = game.raceTrack, carType = game.raceCar;
        game.sound.StopAll();
        game.sound.SetBank(vraudio::RaceSound::Bank::Race);
        game.ClearConsole();

        const int GridWordsPerType = 320, GridWordsPerTrack = 64;
        TrackCollision track(assets.files.map, assets.files.data, assets.files.corners, assets.files.segments);
        RecordBook& book = game.Records();
        RaceState race;
        race.Replay.Active = replay;
        //O LEVEL das OPTIONS (FDA9: o tempo inicial, a velocidade e os oponentes); o replay usa o da corrida gravada.
        int level = replay ? game.replayLevel : game.Level();
        race.Difficulty = (uint8_t)(level < 0 ? 0 : level > 2 ? 2 : level);
        if (!replay)
            game.replayLevel = race.Difficulty;
        race.Overlay.Records = book.Ranking;
        race.Player.ManualGearbox = game.manualGearbox ? 1 : 0;
        race.Track = (int16_t)trackIndex;
        race.Player.SetCarType(carType);
        race.Player.Gears = tables.cars[carType].gears;
        race.Parameters = CarParameters(tables.cars[carType].parameters);
        Car car;
        int g = race.Player.CarType * GridWordsPerType + race.Track * GridWordsPerTrack; //$CDD2: o carro 0 do grid
        car.X = (int16_t)tables.grid[g];
        car.Z = (int16_t)tables.grid[g + 2];
        car.Heading = (int16_t)tables.grid[g + 3];
        car.Height = OpponentDriver::GridHeight(race, tables);
        PlayerSpeed::UpdateSpeedLimit(car, race, tables);
        RaceTick::PrepareStart(car, race, track);
        CameraDirector::InitCamera(race, tables);
        CameraDirector::WriteCameraRecords(car, race);
        RaceRules::InitRace(car, race);
        if (timeAttack)
        {
            //$885100: sem oponentes, C310 voltas, FDAA.
            TimeAttackRules::Init(car, race, tables, Game::LapChoices[lapChoice], book.TimeAttack);
            HudList::InitHud(race, tables);
            TimeAttackRules::InitHud(race, tables, lapChoice);
            TimeAttackRules::FirstPass(car, race, tables);
        }
        else
        {
            HudList::InitHud(race, tables);
            OpponentDriver::InitOpponents(car, race, tables, track);
            if (replay)
            {
                InstantReplay::Init(car, race, tables, game.tape); //$D0F6 ($4BB0)
                race.Sound.Mailbox = ReplayMusic; //$4C8A: a música do replay (no lugar da partida do motor)
            }
            else
            {
                game.tape.Clear(); //$4B9C: C8C0 = $C9A0
                game.replayCar = carType;
                game.replayManual = game.manualGearbox;
                game.replaySaved = false;
            }
            RaceRules::FirstPass(car, race, tables);
        }
        view.Store(race, car);
        //A VIDEO SETTINGS (o LoD dos oponentes, o céu e o 3D, também o do HUD de cima).
        auto applyVideo = [&]()
        {
            vrrender::VideoOptions video = VideoSettings::Options(game.save);
            view.SetVideo(video);
            hud.SetStereo(video.depthOfView, video.depthLevel);
        };
        applyVideo();
        PauseMenu pause;
        pause.Load();

        RaceInput input;
        input.map.Load(game.save);
        ReplayInput replayInput;
        Stats stats;
        int phase = 0, drawn = 0;
        bool paused = false;
        while (aptMainLoop())
        {
            vrdebug::ScanInput();
            u32 down = vrdebug::KeysDown(), held = vrdebug::KeysHeld();
            //A pausa: START abre; o menu lê o controle a cada quadro desenhado, menos no que abriu.
            if (!paused)
            {
                if (down & KEY_START)
                {
                    paused = true;
                    game.sound.SetPaused(true);
                    pause.Open();
                }
            }
            else
            {
                int p = MenuPad::Read(down);
                bool quit = false, close = false;
                if (pause.page == PauseMenu::Page::Video)
                {
                    bool changed = false;
                    if (pause.video.Select(game, p, changed))
                        pause.page = PauseMenu::Page::Menu;
                    else if (changed)
                        applyVideo();
                }
                else if ((p & MenuPad::ButtonB) && (held & KEY_L) && (held & KEY_R))
                    game.FlipStats();
                else if (down & KEY_SELECT)
                {
                    pause.page = PauseMenu::Page::Video;
                    pause.video.Enter();
                }
                else if (p & (MenuPad::ButtonB | MenuPad::Start))
                    close = true;
                else if (p & (MenuPad::Up | MenuPad::Down))
                    pause.item = (pause.item + 1) % OptionsPanel::PauseItems;
                else if (p & (MenuPad::ButtonA | MenuPad::ButtonC))
                {
                    quit = pause.item == OptionsPanel::QuitItem;
                    close = !quit;
                }
                if (quit)
                {
                    //QUIT: a corrida volta ao menu; o replay, ao RESULT (o A+B+C do original).
                    if (!replay)
                        return Leave(game, SceneId::Menu);
                    game.replayReturning = true;
                    return Leave(game, SceneId::Records);
                }
                if (close)
                {
                    paused = false;
                    game.sound.SetPaused(false);
                    down = 0;
                }
            }
            if (!paused)
            {
                if (replay)
                    replayInput.Read(down, held);
                else
                    input.Read(down);
                //Os quadros de 60 Hz deste desenho: o relógio, o som e, no quadro 0, o tick.
                for (int k = 0; k < game.logicPerDraw; k++)
                {
                    drawn = phase;
                    if (replay)
                        InstantReplay::CountFrame(race); //$16A2: o contador de quadros do pisca
                    else
                        RaceRules::ClockFrame(race);
                    //Um comando por quadro ao driver, o motor ($232E) e o fade da música. No
                    //replay só a música dele e os comandos do driver; sem o motor.
                    uint8_t command = SoundMailbox::SoundFrame(race, phase);
                    if (replay && command != ReplayMusic && command < DriverCommands)
                        command = 0;
                    if (command != 0)
                        game.sound.Play(command);
                    SoundMailbox::EngineFrame(car, race);
                    if (!replay)
                        game.sound.SetEngine((uint16_t)race.Sound.EngineFrequency);
                    game.sound.MusicFrame();
                    if (phase == 0)
                    {
                        u64 start = svcGetSystemTick();
                        if (replay)
                        {
                            //O pad de verdade vai ao diretor; no fim ($44A6), o RESULT.
                            replayInput.Apply(race);
                            view.Store(race, car);
                            InstantReplay::Tick(car, race, tables, track, game.tape);
                            if (race.Replay.MusicFade)
                            {
                                race.Replay.MusicFade = false;
                                game.sound.FadeMusic(ReplayMusicFade);
                            }
                        }
                        else
                        {
                            input.Apply(race, held);
                            if (!timeAttack)
                                InstantReplay::RecordInput(race, game.tape); //$4D3A
                            view.Store(race, car);
                            if (timeAttack)
                                TimeAttackRules::Tick(car, race, tables, track);
                            else
                                RaceTick::Tick(car, race, tables, track);
                        }
                        stats.Tick(svcGetSystemTick() - start);
                    }
                    phase = (phase + 1) % 3;
                    if (replay)
                    {
                        if (race.Replay.Done)
                        {
                            game.replayReturning = true;
                            return Leave(game, SceneId::Records);
                        }
                    }
                    else if (timeAttack)
                    {
                        //Fim do Time Attack ($47E4): as melhores voltas no save e a TA RESULT (RecordResult só guarda
                        //as voltas).
                        if (race.TimeAttack.Done)
                        {
                            game.SaveRecords();
                            RaceResult::RecordResult(race, book);
                            return Leave(game, SceneId::Records);
                        }
                    }
                    else if (race.Rules.EndSequence == RaceRules::EndSequenceDone)
                    {
                        //Fim da sequência do fim ($43D0): a NAME ENTRY ($88FB98) e o RESULT.
                        InstantReplay::SaveReplayLaps(race, game.tape); //$EEE0 / $EEFC
                        RaceRules::DiscardUnfinishedRace(car, race);    //sem as 5 voltas, nada no ranking
                        RaceResult::RecordResult(race, book);           //ranking e melhor volta
                        if (race.Laps.Times[4] != 0)
                            game.StoreReplay(book); //com as 5 voltas, o replay fica no save
                        return Leave(game, SceneId::Records);
                    }
                }
            }
            game.sound.Update();

            renderer.BeginFrame();
            sprites.NewFrame();
            sprites.drawCalls = 0;
            renderer.SetViewWindow(0, 240);
            for (int eye = 0; eye < renderer.Eyes(); eye++)
            {
                renderer.BeginEye(eye);
                view.Draw(renderer, race, car, drawn / 3.0f);
                sprites.Begin(400);
                hud.DrawTop(renderer, sprites, race, paused);
                sprites.End();
            }
            if (!game.showStats)
            {
                renderer.BeginBottom();
                hud.DrawBottom(renderer, sprites, race, view.MapX(), view.MapZ(), view.MapYaw());
                if (paused)
                    pause.Draw(game);
            }
            renderer.EndFrame();
            stats.Frame(game.fps, !paused);
            if (game.showStats && stats.frames % game.fps == 0)
            {
                char title[48];
                std::snprintf(title, sizeof title, "%s: %s", replay ? "REPLAY" : timeAttack ? "TIME ATTACK" : "CORRIDA",
                    Tracks[trackIndex]);
                game.PrintHeader(title);
                std::printf("tick %5d  voltas %d  fim %2d     \n", stats.ticks, car.Laps, race.Rules.EndSequence);
                game.PrintStats(stats);
                std::printf("START: pausa\nNa pausa: L+R+B HUD  SELECT VIDEO\n");
            }
        }
        return SceneId::Quit;
    }
}
