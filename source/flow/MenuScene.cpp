//Os menus antes da corrida (Docs/07_Flow.md). Numa cena só, com a música $81 (02. Select BGM) seguindo de uma tela
//para a outra: MODE SELECT ($8926D2), CAR SELECT + TRANSMISSION ($88E5CE) e COURSE SELECT ($88D48A), as OPTIONS
//($893054) e a RECORDS ($891D0A) do MODE SELECT e o COURSE SELECT do Time Attack ($88D4A4, com a faixa LAPS). O 2P
//fica sempre escurecido (o port não tem multijogador); o caminho dele até o RESULT da corrida gravada, na cena Records
//(Exit::Replay), continua no código. As OPTIONS (silenciosas) e a RECORDS (com a música $8F) não tocam a do menu: ela
//sai no fade para elas e recomeça no MODE SELECT. Depois da TA RESULT, o menu abre no COURSE SELECT do Time Attack
//($891862).
//  - fluxo: fades de entrada e de saída (preto por alpha nas duas telas, os quadros de cada tela), o controle guardado
//    até o quadro do ciclo da tela, o rumo do modelo ($80 por ciclo, interpolado, seguindo entre as telas), os sons
//    $A9 / $A8 e o fim: a corrida pela Loading. L+R+B: fade de saída, com a música saindo, e o logo;
//  - as duas telas (o xadrez, o modelo da escolha na de cima e o fade) são do MenuRig, o mesmo da Records; aqui fica o
//    2D de cada tela, com a origem em x 0, linha 8.
//Os valores derivados do layout (quadros por ciclo e de fade, as subidas das faixas e o zigue-zague do COURSE SELECT)
//são calculados aqui ao carregar.
#include "Game.h"
#include "InputScript.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include "TextureFile.h"
#include "UiLayout.h"
#include "MenuRig.h"
#include "OptionsPanel.h"
#include "VersionLabel.h"

using namespace vrsim;

namespace vrflow
{
    namespace
    {
        enum ScreenId { ModeSelect, CarSelect, CourseSelect, OptionsScreen, Rankings, TimeAttackCourse, ScreenCount };
        const char* const ScreenNames[ScreenCount] = { "ModeSelect", "CarSelect", "CourseSelect", "Options", "Rankings",
            "TimeAttackCourse" };
        //As OPTIONS, a RECORDS e o COURSE SELECT do Time Attack não têm modelos próprios: o Options do MODE SELECT, os
        //carros do CAR SELECT e as pistas do COURSE SELECT (no mesmo registro).
        const char* const ModelPrefixes[ScreenCount] = { "Option", "Car", "Course", nullptr, nullptr, nullptr };
        //Quadros por ciclo e de fade de cada tela ($8926D2, $88E90C, $88D864, $88D888; OPTIONS e RECORDS: uma passada a
        //cada 2).
        const int FramesPerTick[ScreenCount] = { 3, 2, 3, 2, 2, 3 };
        const int FadeFrames[ScreenCount] = { 32, 20, 30, 32, 20, 30 };

        const int HeadingStep = 0x80;
        const int PadUp = MenuPad::Up, PadDown = MenuPad::Down, PadLeft = MenuPad::Left, PadRight = MenuPad::Right;
        const int PadB = MenuPad::ButtonB, PadDecide = MenuPad::Decide;
        const int CursorSound = 0xA9, DecideSound = 0xA8, MenuMusic = 0x81, RecordsMusic = 0x8F;

        //MODE SELECT: 5 opções (a 6ª, $FDA8 bit 7, não é portada); a 1ª, a 3ª e a 5ª sobem ModeRaise linhas.
        const int Options = 5, ModeRaise = 74;
        const int RaceOption = 0, TimeAttackOption = 1, SavedReplayOption = 2, RecordsOption = 3, OptionsOption = 4;

        //OPTIONS: os 4 primeiros itens com valor (A01A..A020), com volta. O CONTROL da ROM (os botões do Mega Drive)
        //não é portado. A lista tem 8 itens: LEVEL, B.G.M., S.E., VOICE, CONTROL SETTINGS, AUDIO SETTINGS, VIDEO
        //SETTINGS e EXIT; os SETTINGS abrem as páginas (OptionsPanel).
        const int LevelItem = OptionsPanel::LevelItem, BgmItem = OptionsPanel::BgmItem, VoiceItem = OptionsPanel::VoiceItem;
        const int ExitItem = OptionsPanel::ExitItem, OptionItems = OptionsPanel::Items;
        const int OptionCounts[4] = { 3, 26, 13, 10 };   //$8936C2, $8936EA, $893734, $89377A

        //RECORDS: os glifos do tempo e do nome.
        const int ApostropheGlyph = 10, QuoteGlyph = 11;
        const int UnknownGlyph = 0x36, ExclamationGlyph = 0x35, PeriodGlyph = 0x34, SpaceGlyph = -1;
        //COURSE SELECT: a pista menor e mais perto, a barra dos tempos em CourseBarY, a faixa em CourseRowY e
        //as pistas pares CourseRaise acima.
        const float CourseScale = 0.7f, CourseDistance = 0.8f;
        const int CourseBarY = 36, CourseRowY = 146, CourseRaise = 50;
        //COURSE SELECT do Time Attack: as duas linhas (pistas e LAPS).
        const int CourseRow = 0, LapsRow = 1;
        const u32 Dimmed = 0x808080FF;                  //o painel escurecido (desligado)

        const int Margin = 8;                           //a margem de cima das duas telas (240 - 224) / 2

        struct ScreenData
        {
            vrassets::UiLayout layout;
            C3D_Tex atlas{};
            bool hasAtlas = false;
            std::vector<std::unique_ptr<MenuModel>> models;
        };

        class Menu
        {
        public:
            explicit Menu(Game& g) : game(g), rig(g) {}
            ~Menu();
            bool Load();
            SceneId Run();

        private:
            enum class State { FadeIn, Select, FadeOut, Done };
            enum class Exit { None, Race, Replay, Logo };

            Game& game;
            MenuRig rig;
            ScreenData screens[ScreenCount];

            //O fluxo: a tela, o estado e o destino do fade de saída.
            ScreenId screen = ModeSelect;
            State state = State::FadeIn;
            ScreenId next = ModeSelect;
            Exit exit = Exit::None;
            int frame = 0, heading = 0, pressed = 0;
            int held = 0;                               //os botões segurados (a rolagem da RECORDS)
            bool entered = false;
            //O fade em andamento.
            int fadeLeft = 0, fadeFrames = 1;
            bool fadeOut = false, fadeMusic = false;
            float fade = 1.0f;

            //As telas: MODE SELECT (option), CAR SELECT (car, gearbox, carLine) e COURSE SELECT (track).
            bool enabledOptions[Options] = { true, false, false, true, true };
            bool enabledCars[CarTypes] = { true, true, true };
            bool enabledGearboxes[2] = { true, true };
            bool enabledTracks[TrackCount] = { true, true, true, true, true };
            int option = 0, car = 0, gearbox = 0, carLine = 0, track = 0;
            //COURSE SELECT do Time Attack: o painel LAPS (A026) e a linha ativa (A027); os painéis LAPS, todos ligados.
            int lapChoice = 0, courseLine = CourseRow;
            bool enabledLaps[Game::LapChoiceCount] = { true, true, true, true };
            //OPTIONS: o item (A019), os valores, o pisca (A024 / A026) e a página aberta.
            int optionItem = 0, optionValues[4] = {}, blink = 0;
            bool lit = true;
            OptionsPanel panel;
            OptionsPanel::Page page = OptionsPanel::Page::Main;
            VolumePage volumePage;
            VideoPage videoPage;
            ControlPage controlPage;
            //RECORDS: o tipo de carro, a pista, a linha (A01A), o primeiro recorde da lista (A02C) e a rolagem.
            int rankCar = 0, rankCourse = 0, rankRow = 0, rankTop = 0, rankScroll = 0, scrollStep = 0, scrollLeft = 0;
            //As subidas das faixas, peças e painéis (CenterInFrame / CourseZigzag / TimeAttackZigzag), por tela.
            std::vector<int> rowLift[ScreenCount], pieceLift[ScreenCount], panelLift[ScreenCount];
            int timeLift[ScreenCount] = {};

            bool LoadScreen(ScreenId id);
            void CenterInFrame(ScreenId id);
            void CourseZigzag(ScreenId id);
            void TimeAttackZigzag(ScreenId id);

            void Step60();
            void Enter(ScreenId target);
            void StartFadeOut(ScreenId target, Exit to, bool sound, bool music);
            void StartFade(int frames, bool toBlack, bool music);
            bool StepFade();
            void Select(int p);
            void SelectOptions(int p);
            void SelectRankings(int p);
            void MoveOptionCursor(int direction);
            void OpenPage(OptionsPanel::Page next);
            void LeaveOptions(bool sound);
            void BackToTitle();
            bool Move(const bool* enabled, int count, int& index, int p);
            MenuModel* CurrentModel();
            static bool StopsMenuMusic(ScreenId id) { return id == OptionsScreen || id == Rankings; }

            void Draw();
            void DrawBottom();
            void DrawModeSelect(ScreenData& s, int phase);
            void DrawOptions(ScreenData& s, int phase);
            void DrawRankings(ScreenData& s, int phase);
            void DrawRecord(ScreenData& s, std::vector<uint8_t>& data, int offset, int x, int y, int clip);
            void Frame(ScreenData& s, int phase);
            void Piece(ScreenData& s, const std::vector<int>& piece, u32 color = 0xFFFFFFFF);
            void Item(ScreenData& s, const std::vector<int>& series, int index, int x, int y, int clip = 1 << 30);
            void DrawSelect(ScreenId id, int phase, int activeFrame, const int* selected, const bool* enabled,
                const int* times, int timeCount);
            void Quad(ScreenData& s, int u, int v, int width, int height, int x, int y, u32 color = 0xFFFFFFFF);
        };

        //A próxima ligada no sentido, com volta; a mesma se não houver outra.
        int Next(const bool* enabled, int count, int from, int direction)
        {
            for (int i = 1; i <= count; i++)
            {
                int k = ((from + direction * i) % count + count) % count;
                if (enabled[k])
                    return k;
            }
            return from;
        }

        //index, se estiver ligado; senão a próxima ligada.
        int Enabled(const bool* enabled, int count, int index)
        {
            if (index >= 0 && index < count && enabled[index])
                return index;
            return Next(enabled, count, index < 0 || index >= count ? 0 : index, 1);
        }

        //O glifo de uma letra do nome ($892618): A..Z, a..z, ., ! e o ? para o resto; o espaço não desenha nada.
        int NameGlyph(uint8_t c)
        {
            if (c > 0x60)
                return c - 0x47 <= 0x33 ? c - 0x47 : UnknownGlyph;
            if (c > 0x40)
                return c - 0x41 <= 0x19 ? c - 0x41 : UnknownGlyph;
            if (c == 0x20)
                return SpaceGlyph;
            if (c == 0x21)
                return ExclamationGlyph;
            return c == 0x2E ? PeriodGlyph : UnknownGlyph;
        }

        bool Inside(int y, int height, int top, int bottom, int& first, int& last)
        {
            if (y < top || y + height > bottom)
                return false;
            if (y < first) first = y;
            if (y + height > last) last = y + height;
            return true;
        }

        int Lift(const std::vector<int>& lifts, int index)
        {
            return index < (int)lifts.size() ? lifts[index] : 0;
        }
    }

    Menu::~Menu()
    {
        for (ScreenData& s : screens)
            if (s.hasAtlas)
                C3D_TexDelete(&s.atlas);
    }

    bool Menu::Load()
    {
        if (!rig.Load())
            return false;
        for (int i = 0; i < ScreenCount; i++)
            if (!LoadScreen((ScreenId)i))
                return false;
        panel.Bind(screens[OptionsScreen].layout, screens[OptionsScreen].atlas, Margin);
        CenterInFrame(CarSelect);
        CourseZigzag(CourseSelect);
        TimeAttackZigzag(TimeAttackCourse);
        //O Time Attack existe. O 2P fica sempre escurecido: o port não tem multijogador.
        enabledOptions[TimeAttackOption] = true;
        enabledOptions[SavedReplayOption] = false;
        return true;
    }

    bool Menu::LoadScreen(ScreenId id)
    {
        ScreenData& s = screens[id];
        char path[96];
        std::snprintf(path, sizeof path, "romfs:/ui/%s.txt", ScreenNames[id]);
        if (!s.layout.Load(path))
            return false;
        std::snprintf(path, sizeof path, "romfs:/ui/%s.t3x", ScreenNames[id]);
        if (!vrassets::LoadTexture(path, s.atlas))
            return false;
        s.hasAtlas = true;
        //Os modelos da tela: posição x distância, escala, ângulos X e Z.
        int count = id == ModeSelect ? Options : id == CarSelect ? CarTypes : id == CourseSelect ? TrackCount : 0;
        float distance = id == CourseSelect ? CourseDistance : 1.0f;
        for (int i = 0; i < count; i++)
        {
            std::unique_ptr<MenuModel> m(new MenuModel());
            if (!m->Load(ScreenNames[id], ModelPrefixes[id], i))
                return false;
            m->Place(s.layout, i, distance, id == CourseSelect ? CourseScale : 1.0f);
            s.models.push_back(std::move(m));
        }
        return true;
    }

    //O que fica inteiro dentro da primeira moldura sobe junto até o meio dela.
    void Menu::CenterInFrame(ScreenId id)
    {
        const vrassets::UiLayout& l = screens[id].layout;
        const std::vector<int>& f = l.Get("frames");
        const std::vector<int>& rows = l.Get("rows");
        const std::vector<int>& pieces = l.Get("pieces");
        if (f.size() < 6)
            return;
        int top = f[1] + f[3], bottom = f[5];
        int first = 1 << 30, last = -(1 << 30);
        int rowCount = (int)rows.size() / 8, pieceCount = (int)pieces.size() / 6;
        std::vector<bool> rowInside(rowCount), pieceInside(pieceCount);
        for (int r = 0; r < rowCount; r++)
            rowInside[r] = Inside(rows[r * 8 + 5], rows[r * 8 + 7], top, bottom, first, last);
        for (int p = 0; p < pieceCount; p++)
            pieceInside[p] = Inside(pieces[p * 6 + 5], pieces[p * 6 + 3], top, bottom, first, last);
        int lift = first > last ? 0 : (top + bottom) / 2 - (first + last) / 2;
        rowLift[id].assign(rowCount, 0);
        pieceLift[id].assign(pieceCount, 0);
        for (int r = 0; r < rowCount; r++)
            rowLift[id][r] = rowInside[r] ? lift : 0;
        for (int p = 0; p < pieceCount; p++)
            pieceLift[id][p] = pieceInside[p] ? lift : 0;
        timeLift[id] = lift;
    }

    //O zigue-zague do COURSE SELECT: a barra (a peça 1, "bestBar") e os tempos em CourseBarY, a faixa em CourseRowY e
    //as pistas pares CourseRaise acima.
    void Menu::CourseZigzag(ScreenId id)
    {
        const vrassets::UiLayout& l = screens[id].layout;
        const std::vector<int>& rows = l.Get("rows");
        const std::vector<int>& pieces = l.Get("pieces");
        const std::vector<int>& panels = l.Get("panels");
        const int Bar = 1;
        int barLift = (int)pieces.size() >= Bar * 6 + 6 ? CourseBarY - pieces[Bar * 6 + 5] : 0;
        pieceLift[id].assign(pieces.size() / 6, 0);
        if (barLift)
            pieceLift[id][Bar] = barLift;
        timeLift[id] = barLift;
        rowLift[id].assign(1, rows.size() >= 6 ? CourseRowY - rows[5] : 0);
        panelLift[id].assign(panels.size() / 3, 0);
        for (size_t p = 0; p < panelLift[id].size(); p += 2)
            panelLift[id][p] = -CourseRaise;
    }

    //O COURSE SELECT do Time Attack: o mesmo zigue-zague (as pistas pares CourseRaise acima), com o conjunto no meio da
    //caixa de cima, que é menor; a caixa LAPS fica como no original.
    void Menu::TimeAttackZigzag(ScreenId id)
    {
        const vrassets::UiLayout& l = screens[id].layout;
        const std::vector<int>& f = l.Get("frames");
        const std::vector<int>& rows = l.Get("rows");
        const std::vector<int>& pieces = l.Get("pieces");
        const std::vector<int>& panels = l.Get("panels");
        if (f.size() < 6 || rows.size() < 8)
            return;
        int top = f[1] + f[3], bottom = f[5];
        int rowY = (top + bottom) / 2 - (rows[7] + CourseRaise) / 2 + CourseRaise;
        pieceLift[id].assign(pieces.size() / 6, 0);
        timeLift[id] = 0;
        rowLift[id].assign(rows.size() / 8, 0);
        rowLift[id][0] = rowY - rows[5];
        panelLift[id].assign(panels.size() / 3, 0);
        int index = 0;
        for (size_t p = 0; p < panelLift[id].size(); p++)
            if (panels[p * 3] == CourseRow && index++ % 2 == 0)
                panelLift[id][p] = -CourseRaise;
    }

    SceneId Menu::Run()
    {
        game.sound.StopAll();
        game.sound.SetBank(vraudio::RaceSound::Bank::Menu);
        game.sound.Play(MenuMusic);
        game.Records();
        option = Enabled(enabledOptions, Options, option);
        //Depois da TA RESULT ($891862), o COURSE SELECT do Time Attack; senão o MODE SELECT.
        bool course = game.backToTimeAttackCourse && game.timeAttack;
        game.backToTimeAttackCourse = false;
        Enter(course ? TimeAttackCourse : ModeSelect);
        while (aptMainLoop())
        {
            vrdebug::ScanInput();
            u32 down = vrdebug::KeysDown(), keys = vrdebug::KeysHeld();
            game.ToggleStats(down);
            if (state == State::Select)
            {
                //A espera do botão da CONTROL SETTINGS, a cada quadro; o botão escolhido não vale na lista.
                if (screen == OptionsScreen && page == OptionsPanel::Page::Control && controlPage.capturing)
                {
                    if (controlPage.Capture(game, down))
                    {
                        game.sound.Play(CursorSound);
                        pressed = 0;
                    }
                    down = 0;
                }
                int fresh = MenuPad::Read(down);
                pressed |= fresh;
                held = MenuPad::Read(keys);
                //L+R+B em qualquer tela: o fade de saída, com a música saindo, e o logo.
                if ((fresh & PadB) && (keys & KEY_L) && (keys & KEY_R))
                    BackToTitle();
            }
            for (int i = 0; i < game.logicPerDraw && state != State::Done; i++)
                Step60();
            game.sound.Update();
            Draw();
            if (game.showStats && frame % 60 < game.logicPerDraw)
            {
                char title[48];
                std::snprintf(title, sizeof title, "MENU: %s", ScreenNames[screen]);
                game.PrintHeader(title);
                std::printf("L+R+B: logo\nLEVEL salvo: %d  save: %s   \n", game.Level(),
                    game.save.LastWriteFailed() ? "FALHOU" : "ok");
            }
            if (state == State::Done)
                break;
        }
        if (state != State::Done)
            return SceneId::Quit;
        game.sound.StopAll();
        if (exit == Exit::Logo)
            return SceneId::Logo;
        //O 2P: o RESULT da corrida gravada, na Records (cena leve, sem a Loading).
        if (exit == Exit::Replay)
        {
            game.replaySaved = true;
            return SceneId::Records;
        }
        //Fim do COURSE SELECT ($88E00C): a corrida, pesada, vai pela Loading.
        game.afterLoading = SceneId::Race;
        return SceneId::Loading;
    }

    void Menu::Step60()
    {
        int ticks = FramesPerTick[screen];
        int tickFrame = frame % ticks;
        switch (state)
        {
            case State::FadeIn:
                if (StepFade())
                    state = State::Select;
                pressed = 0;
                break;
            case State::Select:
                if (tickFrame == ticks - 1)
                {
                    Select(pressed);
                    pressed = 0;
                }
                break;
            case State::FadeOut:
                if (StepFade())
                {
                    if (exit == Exit::None)
                        Enter(next);
                    else
                        state = State::Done;
                }
                break;
            case State::Done:
                break;
        }
        if (tickFrame == 0)
            heading = (heading + HeadingStep) & 0xFFFF; //depois do registro: o quadro mostra o rumo de antes
        frame++;
    }

    //A instalação da tela e o fade de entrada (no CAR SELECT e nos COURSE SELECT, a última escolha do modo, na primeira
    //linha).
    void Menu::Enter(ScreenId target)
    {
        //De volta de uma tela sem a música do menu, ela recomeça.
        if (entered && StopsMenuMusic(screen) && !StopsMenuMusic(target))
            game.sound.Play(MenuMusic);
        entered = true;
        screen = target;
        int mode = game.Mode();
        if (target == CarSelect)
        {
            car = Enabled(enabledCars, CarTypes, game.savedCar[mode]);
            gearbox = Enabled(enabledGearboxes, 2, game.savedManual[mode] ? 1 : 0);
            carLine = 0;
        }
        else if (target == CourseSelect || target == TimeAttackCourse)
        {
            //A última escolha do modo (FEA5, ou FEA7 e FEA8 no Time Attack), na linha das pistas.
            track = Enabled(enabledTracks, TrackCount, game.savedTrack[mode]);
            lapChoice = game.savedLaps < 0 ? 0 : game.savedLaps >= Game::LapChoiceCount ? Game::LapChoiceCount - 1
                : game.savedLaps;
            courseLine = CourseRow;
        }
        else if (target == OptionsScreen)
        {
            //$893054: o cursor no LEVEL, o LEVEL do save, os outros no primeiro, o cursor aceso; a tela em silêncio.
            optionItem = LevelItem;
            optionValues[LevelItem] = game.Level();
            for (int i = BgmItem; i < 4; i++)
                optionValues[i] = 0;
            page = OptionsPanel::Page::Main;
            blink = screens[OptionsScreen].layout.Value("blinkPasses", 8);
            lit = true;
            game.sound.StopAll();
        }
        else if (target == Rankings)
        {
            //$891D0A: sempre no Formula e em Big Forest, na linha do tipo de carro; a música dela.
            rankCar = rankCourse = rankRow = rankTop = 0;
            rankScroll = scrollStep = scrollLeft = 0;
            game.sound.Play(RecordsMusic);
        }
        state = State::FadeIn;
        StartFade(FadeFrames[target], false, false);
    }

    //De volta ao logo SEGA, com o fade de saída e a música saindo: o L+R+B e o B do MODE SELECT.
    void Menu::BackToTitle()
    {
        pressed = 0;
        StartFadeOut(ModeSelect, Exit::Logo, false, true);
    }

    void Menu::StartFadeOut(ScreenId target, Exit to, bool sound, bool music)
    {
        if (sound)
            game.sound.Play(DecideSound);
        next = target;
        exit = to;
        state = State::FadeOut;
        StartFade(FadeFrames[screen], true, music);
    }

    void Menu::StartFade(int frames, bool toBlack, bool music)
    {
        fadeFrames = fadeLeft = frames > 1 ? frames : 1;
        fadeOut = toBlack;
        fadeMusic = toBlack && music;
        if (!toBlack)
            fade = 1.0f;
    }

    bool Menu::StepFade()
    {
        if (fadeLeft <= 0)
            return true;
        float k = --fadeLeft / (float)fadeFrames;
        fade = fadeOut ? 1.0f - k : k;
        if (fadeMusic)
            game.sound.SetMusicLevel(k);
        return fadeLeft == 0;
    }

    //Esquerda/direita, a próxima ligada com volta, e o $A9. true se andou.
    bool Menu::Move(const bool* enabled, int count, int& index, int p)
    {
        int direction = (p & PadRight) ? 1 : (p & PadLeft) ? -1 : 0;
        if (direction == 0)
            return false;
        int moved = Next(enabled, count, index, direction);
        if (moved == index)
            return false;
        index = moved;
        game.sound.Play(CursorSound);
        return true;
    }

    //Uma vez por ciclo, com os apertos desde o ciclo anterior.
    void Menu::Select(int p)
    {
        int mode = game.Mode();
        switch (screen)
        {
            case ModeSelect:
                //$892CC2: primeiro o cursor, depois a escolha (os dois no mesmo ciclo valem). B volta ao logo (B é o
                //voltar do 3DS; no original B não faz nada).
                Move(enabledOptions, Options, option, p);
                if (p & PadB)
                {
                    BackToTitle();
                    break;
                }
                if (!(p & PadDecide))
                    break;
                if (option == RaceOption || option == TimeAttackOption)
                {
                    game.timeAttack = option == TimeAttackOption;
                    StartFadeOut(CarSelect, Exit::None, true, false);
                }
                else if (option == SavedReplayOption)
                    StartFadeOut(ModeSelect, Exit::Replay, true, true);
                else if (option == RecordsOption)
                    StartFadeOut(Rankings, Exit::None, true, true);
                else if (option == OptionsOption)
                    StartFadeOut(OptionsScreen, Exit::None, true, true);
                break;
            case OptionsScreen:
                SelectOptions(p);
                break;
            case Rankings:
                SelectRankings(p);
                break;
            case CarSelect:
                //$88EA0E: a linha ativa anda; cima/baixo trocam de linha. Depois, $88EE3C: START/A/C ou B.
                if (carLine == 0)
                {
                    if (!Move(enabledCars, CarTypes, car, p) && (p & PadDown))
                    {
                        carLine = 1;
                        game.sound.Play(CursorSound);
                    }
                }
                else if (!Move(enabledGearboxes, 2, gearbox, p) && (p & PadUp))
                {
                    carLine = 0;
                    game.sound.Play(CursorSound);
                }
                if (p & PadDecide)
                {
                    game.raceCar = game.savedCar[mode] = car;
                    game.manualGearbox = game.savedManual[mode] = gearbox == 1;
                    StartFadeOut(game.timeAttack ? TimeAttackCourse : CourseSelect, Exit::None, true, false);
                }
                else if (p & PadB)
                    StartFadeOut(ModeSelect, Exit::None, true, false);
                break;
            case CourseSelect:
                Move(enabledTracks, TrackCount, track, p);
                if (p & PadDecide)
                {
                    game.raceTrack = game.savedTrack[mode] = track;
                    StartFadeOut(CourseSelect, Exit::Race, true, true);
                }
                else if (p & PadB)
                    StartFadeOut(CarSelect, Exit::None, true, false);
                break;
            case TimeAttackCourse:
                //$88D9EA: cima/baixo trocam a linha ativa (o $A9 só quando troca); esquerda/direita andam nela.
                if (courseLine == CourseRow)
                {
                    if (!Move(enabledTracks, TrackCount, track, p) && (p & PadDown))
                    {
                        courseLine = LapsRow;
                        game.sound.Play(CursorSound);
                    }
                }
                else if (!Move(enabledLaps, Game::LapChoiceCount, lapChoice, p) && (p & PadUp))
                {
                    courseLine = CourseRow;
                    game.sound.Play(CursorSound);
                }
                if (p & PadDecide)
                {
                    //FEA7, FEA8; as voltas ($88D44C -> C81A -> C310) saem de savedLaps na corrida.
                    game.raceTrack = game.savedTrack[mode] = track;
                    game.savedLaps = lapChoice;
                    StartFadeOut(TimeAttackCourse, Exit::Race, true, true);
                }
                else if (p & PadB)
                    StartFadeOut(CarSelect, Exit::None, true, false);
                break;
            default:
                break;
        }
    }

    //$893312: cima/baixo andam com volta; esquerda/direita trocam o valor, com volta; START ou B saem sem som (B é o
    //voltar do 3DS); A ou C: o sound test, num SETTINGS a página dele, ou no EXIT a saída. O pisca troca a cada
    //blinkPasses passadas.
    void Menu::SelectOptions(int p)
    {
        if (page != OptionsPanel::Page::Main)
        {
            //Nas páginas: o som do cursor (depois do volume novo) e, ao sair, a lista com o cursor no item da página.
            bool cursor = false, leave;
            if (page == OptionsPanel::Page::Audio)
                leave = volumePage.Select(game, p, cursor);
            else if (page == OptionsPanel::Page::Control)
                leave = controlPage.Select(game, p, cursor);
            else
                leave = videoPage.Select(game, p, cursor);
            if (cursor)
                game.sound.Play(CursorSound);
            if (leave)
                OpenPage(OptionsPanel::Page::Main);
        }
        else if (p & (PadUp | PadDown))
            MoveOptionCursor((p & PadDown) ? 1 : -1);
        else if (p & (PadLeft | PadRight))
        {
            if (optionItem < 4)
            {
                game.sound.Play(CursorSound);
                int n = OptionCounts[optionItem];
                optionValues[optionItem] = (optionValues[optionItem] + ((p & PadRight) ? 1 : -1) + n) % n;
            }
        }
        else if (p & (NameEntry::Start | NameEntry::ButtonB))
            LeaveOptions(false);
        else if (p & (NameEntry::ButtonA | NameEntry::ButtonC))
        {
            //$8936AA: a música, o efeito ou a voz da tabela ($89AC62, $89ACB0, $89ACE6); no LEVEL nada.
            const char* const keys[4] = { nullptr, "bgmCommands", "seCommands", "voiceCommands" };
            if (optionItem == ExitItem)
                LeaveOptions(true);
            else if (optionItem == OptionsPanel::ControlItem)
                OpenPage(OptionsPanel::Page::Control);
            else if (optionItem == OptionsPanel::AudioItem)
                OpenPage(OptionsPanel::Page::Audio);
            else if (optionItem == OptionsPanel::VideoItem)
                OpenPage(OptionsPanel::Page::Video);
            else if (optionItem >= BgmItem && optionItem <= VoiceItem)
            {
                const std::vector<int>& commands = screens[OptionsScreen].layout.Get(keys[optionItem]);
                int index = optionValues[optionItem];
                if (index < (int)commands.size())
                    game.sound.PlayTest(commands[index]);
            }
        }
        if (--blink <= 0)
        {
            blink = screens[OptionsScreen].layout.Value("blinkPasses", 8);
            lit = !lit;
        }
    }

    //Cima/baixo, com volta. Para o que o sound test estiver tocando ($88205E).
    void Menu::MoveOptionCursor(int direction)
    {
        game.sound.StopAll();
        game.sound.Play(CursorSound);
        optionItem = (optionItem + direction + OptionItems) % OptionItems;
    }

    void Menu::OpenPage(OptionsPanel::Page next)
    {
        if (next == OptionsPanel::Page::Audio)
            volumePage.Enter(game);
        else if (next == OptionsPanel::Page::Video)
            videoPage.Enter();
        else if (next == OptionsPanel::Page::Control)
            controlPage.Enter();
        page = next;
        blink = screens[OptionsScreen].layout.Value("blinkPasses", 8);
        lit = true;
        game.sound.Play(CursorSound);
    }

    //$893824: o LEVEL vira o FDA9 (no save, que a corrida lê) e o MODE SELECT (com o $A8 só pelo EXIT). O volume, o vídeo
    //e o controle já foram ao sair das páginas.
    void Menu::LeaveOptions(bool sound)
    {
        game.save.SetGameplaySetting(SaveSystem::LevelLabel, optionValues[LevelItem]);
        game.save.Flush();
        game.sound.StopAll();
        StartFadeOut(ModeSelect, Exit::None, sound, false);
    }

    //$892314..$8924FE: a rolagem em curso (sem ler o controle até acabar); senão B ou START
    //saem, esquerda/direita trocam o valor da linha, cima/baixo a linha, A segurado (ou o Circle Pad para cima) sobe e C
    //(Y) segurado (ou para baixo) desce a lista.
    void Menu::SelectRankings(int p)
    {
        const vrassets::UiLayout& l = screens[Rankings].layout;
        int lines = l.Value("scrollLines", 2), passes = l.Value("scrollPasses", 8), lastTop = l.Value("lastTop", 15);
        if (scrollLeft > 0)
        {
            rankScroll += scrollStep;
            if (--scrollLeft > 0)
                return;
            if (scrollStep < 0)
                rankTop++;
            rankScroll = scrollStep = 0;
        }
        int stick = MenuPad::Stick();
        if (p & (PadB | NameEntry::Start))
        {
            game.sound.StopAll();
            StartFadeOut(ModeSelect, Exit::None, true, false);
        }
        else if (p & (PadLeft | PadRight))
        {
            game.sound.Play(CursorSound);
            int direction = (p & PadRight) ? 1 : -1;
            if (rankRow == 0)
                rankCar = (rankCar + direction + CarTypes) % CarTypes;
            else
                rankCourse = (rankCourse + direction + TrackCount) % TrackCount;
        }
        else if (p & PadUp)
        {
            if (rankRow == 1)
            {
                game.sound.Play(CursorSound);
                rankRow = 0;
            }
        }
        else if (p & PadDown)
        {
            if (rankRow == 0)
            {
                game.sound.Play(CursorSound);
                rankRow = 1;
            }
        }
        else if ((held & NameEntry::ButtonA) || stick == PadUp)
        {
            if (rankTop > 0)
            {
                rankTop--;
                scrollStep = lines;
                scrollLeft = passes;
                rankScroll = -lines * passes;
            }
        }
        else if (((held & NameEntry::ButtonC) || stick == PadDown) && rankTop < lastTop)
        {
            scrollStep = -lines;
            scrollLeft = passes;
        }
    }

    //O modelo da tela de cima: o da escolha; nas OPTIONS o Options do MODE SELECT, na
    //RECORDS o carro do tipo escolhido (o do CAR SELECT).
    MenuModel* Menu::CurrentModel()
    {
        ScreenId owner = screen;
        int i = 0;
        switch (screen)
        {
            case ModeSelect: i = option; break;
            case CarSelect: i = car; break;
            case CourseSelect: i = track; break;
            case OptionsScreen: owner = ModeSelect; i = OptionsOption; break;
            case Rankings: owner = CarSelect; i = rankCar; break;
            case TimeAttackCourse: owner = CourseSelect; i = track; break;
            default: return nullptr;
        }
        std::vector<std::unique_ptr<MenuModel>>& models = screens[owner].models;
        return i >= 0 && i < (int)models.size() ? models[i].get() : nullptr;
    }

    //O rumo do modelo interpolado dentro do ciclo; as duas telas são do MenuRig.
    void Menu::Draw()
    {
        int ticks = FramesPerTick[screen];
        int tickFrame = (frame - 1) % ticks;
        if (tickFrame < 0)
            tickFrame += ticks;
        float h = heading - HeadingStep + HeadingStep * tickFrame / (float)ticks;
        rig.Draw(CurrentModel(), h, fade, screen == OptionsScreen, [this] { DrawBottom(); });
    }

    void Menu::Quad(ScreenData& s, int u, int v, int width, int height, int x, int y, u32 color)
    {
        game.sprites.Image(s.atlas, u, v, width, height, x, y + Margin, color);
    }

    //O 2D da tela, por cima do xadrez do MenuRig.
    void Menu::DrawBottom()
    {
        int last = frame - 1 < 0 ? 0 : frame - 1;
        int phases = screens[screen].layout.Value("phases", 8);
        int phase = last % phases;
        if (screen == ModeSelect)
            DrawModeSelect(screens[ModeSelect], phase);
        else if (screen == CarSelect)
        {
            int selected[2] = { car, gearbox };
            bool enabled[CarTypes + 2];
            for (int i = 0; i < CarTypes; i++)
                enabled[i] = enabledCars[i];
            enabled[CarTypes] = enabledGearboxes[0];
            enabled[CarTypes + 1] = enabledGearboxes[1];
            DrawSelect(CarSelect, phase, carLine, selected, enabled, nullptr, 0);
        }
        else if (screen == OptionsScreen)
            DrawOptions(screens[OptionsScreen], phase);
        else if (screen == Rankings)
            DrawRankings(screens[Rankings], phase);
        else if (screen == TimeAttackCourse)
        {
            //As duas linhas com o destaque da escolha; a moldura da linha ativa anda.
            int selected[2] = { track, lapChoice };
            bool enabled[TrackCount + Game::LapChoiceCount];
            for (int i = 0; i < TrackCount; i++)
                enabled[i] = enabledTracks[i];
            for (int i = 0; i < Game::LapChoiceCount; i++)
                enabled[TrackCount + i] = enabledLaps[i];
            DrawSelect(TimeAttackCourse, phase, courseLine, selected, enabled, nullptr, 0);
        }
        else
        {
            //$88DD54 / $88DD90: o 1º do ranking e a melhor volta do carro escolhido (FEB1) na pista.
            RecordBook& book = game.Records();
            int times[2] = {
                RecordBook::ReadLong(book.Ranking, RecordBook::RankingOffset(game.raceCar, track) + 4),
                RecordBook::ReadLong(book.BestLaps, RecordBook::BestLapOffset(game.raceCar, track) + 4),
            };
            int selected[1] = { track };
            DrawSelect(CourseSelect, phase, 0, selected, enabledTracks, times, 2);
        }
    }

    //Os 4 lados da moldura tracejada na fase (frame: x, y, largura, altura; frameAtlas: u, v).
    void Menu::Frame(ScreenData& s, int phase)
    {
        const std::vector<int>& f = s.layout.Get("frame");
        const std::vector<int>& atlas = s.layout.Get("frameAtlas");
        int p = phase * 8;
        if (f.size() < 16 || (int)atlas.size() < p + 8)
            return;
        for (int k = 0; k < 4; k++)
            Quad(s, atlas[p + k * 2], atlas[p + k * 2 + 1], f[k * 4 + 2], f[k * 4 + 3], f[k * 4], f[k * 4 + 1]);
    }

    //Uma peça: u, v, largura, altura, x, y.
    void Menu::Piece(ScreenData& s, const std::vector<int>& piece, u32 color)
    {
        if (piece.size() >= 6)
            Quad(s, piece[0], piece[1], piece[2], piece[3], piece[4], piece[5], color);
    }

    //O item index de uma série (u, v, largura, altura) em x, y, sem as linhas de clip para baixo.
    void Menu::Item(ScreenData& s, const std::vector<int>& series, int index, int x, int y, int clip)
    {
        if (index < 0 || index * 4 + 3 >= (int)series.size())
            return;
        int height = series[index * 4 + 3];
        if (clip - y < height)
            height = clip - y;
        if (height > 0)
            Quad(s, series[index * 4], series[index * 4 + 1], series[index * 4 + 2], height, x, y);
    }

    //$893346: a moldura, o título e a lista ou a página aberta (OptionsPanel), e a versão no canto de baixo à esquerda.
    void Menu::DrawOptions(ScreenData& s, int phase)
    {
        (void)s;
        int item = page == OptionsPanel::Page::Audio ? volumePage.item : page == OptionsPanel::Page::Video ? videoPage.item
            : page == OptionsPanel::Page::Control ? controlPage.item : optionItem;
        panel.Draw(game, game.sprites, phase, page, item, lit, optionValues, &volumePage, &controlPage);
        vrrender::DrawVersion(game.sprites);
    }

    //$892084 / $892224: a moldura, a lista (6 recordes a partir do primeiro, deslocados pela
    //rolagem, nada abaixo da clipLine), o cabeçalho por cima dela, as peças fixas, o FASTEST LAP e a escolha de cada linha
    //de painéis (destacada na linha ativa, escurecida na outra).
    void Menu::DrawRankings(ScreenData& s, int phase)
    {
        const vrassets::UiLayout& l = s.layout;
        RecordBook& book = game.Records();
        Frame(s, phase);
        int rankX = l.Value("rankX", 32), nameX = l.Value("nameX", 96), rowTop = l.Value("rowTop", 48);
        int rowLines = l.Value("rowLines", 16), rowsShown = l.Value("rowsShown", 6), clip = l.Value("clipLine", 128);
        int start = RecordBook::RankingOffset(rankCar, rankCourse);
        const std::vector<int>& ranks = l.Get("ranks");
        for (int i = 0; i < rowsShown && rankTop + i < RecordBook::Records; i++)
        {
            int y = rowTop + rankScroll + i * rowLines;
            Item(s, ranks, rankTop + i, rankX, y, clip);
            DrawRecord(s, book.Ranking, start + (rankTop + i) * RecordBook::RecordBytes, nameX, y, clip);
        }
        Piece(s, l.Get("header"));
        Piece(s, l.Get("title"));
        Piece(s, l.Get("carRow"));
        Piece(s, l.Get("courseRow"));
        Piece(s, l.Get("fastestLabel"));
        Piece(s, l.Get("help"));
        const std::vector<int>& fastest = l.Get("fastestRow");
        if (fastest.size() >= 2)
            DrawRecord(s, book.BestLaps, RecordBook::BestLapOffset(rankCar, rankCourse), fastest[0], fastest[1], 1 << 30);
        const std::vector<int>& carSpots = l.Get("carRowSpots");
        const std::vector<int>& courseSpots = l.Get("courseRowSpots");
        if ((int)carSpots.size() >= rankCar * 2 + 2)
            Item(s, l.Get(rankRow == 0 ? "carRowOn" : "carRowDim"), rankCar, carSpots[rankCar * 2],
                carSpots[rankCar * 2 + 1]);
        if ((int)courseSpots.size() >= rankCourse * 2 + 2)
            Item(s, l.Get(rankRow == 1 ? "courseRowOn" : "courseRowDim"), rankCourse, courseSpots[rankCourse * 2],
                courseSpots[rankCourse * 2 + 1]);
    }

    //Um recorde: as 3 letras ($89260A), o tempo ($89259C: m m ' s s " c d u) e o ícone da vista ($8926A6).
    void Menu::DrawRecord(ScreenData& s, std::vector<uint8_t>& data, int offset, int x, int y, int clip)
    {
        if (offset < 0 || offset + RecordBook::RecordBytes > (int)data.size())
            return;
        const vrassets::UiLayout& l = s.layout;
        const std::vector<int>& font = l.Get("font");
        const std::vector<int>& digits = l.Get("digits");
        int step = l.Value("nameStep", 8), timeX = l.Value("timeX", 40), iconX = l.Value("iconX", 144);
        for (int i = 0; i < 3; i++)
            Item(s, font, NameGlyph(data[offset + i]), x + step * i, y, clip);
        int time = RecordBook::ReadLong(data, offset + 4);
        int glyphs[9] = { time >> 28 & 15, time >> 24 & 15, ApostropheGlyph, time >> 20 & 15, time >> 16 & 15, QuoteGlyph,
            time >> 8 & 15, time >> 4 & 15, time & 15 };
        for (int i = 0; i < 9; i++)
            Item(s, digits, glyphs[i], x + timeX + step * i, y, clip);
        Item(s, l.Get("icons"), data[offset + 3] & 3, x + iconX, y, clip);
    }

    //MODE SELECT: a moldura na fase, a faixa opção por opção (escurecidas as desligadas, a escolhida com destaque) e o
    //título.
    void Menu::DrawModeSelect(ScreenData& s, int phase)
    {
        const vrassets::UiLayout& l = s.layout;
        const std::vector<int>& strip = l.Get("strip");
        const std::vector<int>& stripRows = l.Get("stripRows");
        const std::vector<int>& panels = l.Get("panels");
        const std::vector<int>& title = l.Get("title");
        const std::vector<int>& frameRects = l.Get("frame");
        const std::vector<int>& frameAtlas = l.Get("frameAtlas");
        if (strip.size() < 6 || stripRows.size() < 3 || title.size() < 6 || frameRects.size() < 16)
            return;
        int p = phase * 8;
        if ((int)frameAtlas.size() >= p + 8)
            for (int k = 0; k < 4; k++)
                Quad(s, frameAtlas[p + k * 2], frameAtlas[p + k * 2 + 1], frameRects[k * 4 + 2], frameRects[k * 4 + 3],
                    frameRects[k * 4], frameRects[k * 4 + 1]);
        int x = strip[4];
        int count = (int)panels.size() / 2;
        auto panelY = [&](int index) { return strip[5] - (index % 2 == 0 ? ModeRaise : 0); };
        for (int i = 0; i < count; i++)
        {
            int px = panels[i * 2], width = panels[i * 2 + 1], py = panelY(i);
            Quad(s, strip[0] + px - x, stripRows[0], width, strip[3], px, py);
            //O escurecido do original ($E406 no 2P) deixa de fora a primeira e a última coluna do retângulo.
            if (i < Options && !enabledOptions[i])
                Quad(s, px - x + 1, stripRows[2], width - 2, strip[3], px + 1, py);
        }
        if (option >= 0 && option < count)
            Quad(s, panels[option * 2] - x, stripRows[1], panels[option * 2 + 1], strip[3], panels[option * 2],
                panelY(option));
        Quad(s, title[0], title[1], title[2], title[3], title[4], title[5]);
    }

    //CAR SELECT e COURSE SELECT: as molduras (a ativa andando, as outras paradas), as faixas painel por painel com o
    //destaque da escolha de cada uma, as peças e os tempos ($88E466: m ' s s " c d u).
    void Menu::DrawSelect(ScreenId id, int phase, int activeFrame, const int* selected, const bool* enabled,
        const int* times, int timeCount)
    {
        ScreenData& s = screens[id];
        const vrassets::UiLayout& l = s.layout;
        const std::vector<int>& frames = l.Get("frames");
        const std::vector<int>& frameAtlas = l.Get("frameAtlas");
        const std::vector<int>& rows = l.Get("rows");
        const std::vector<int>& panels = l.Get("panels");
        const std::vector<int>& pieces = l.Get("pieces");
        const std::vector<int>& digits = l.Get("digits");
        const std::vector<int>& timeSpots = l.Get("timeSpots");
        int phases = l.Value("phases", 8), timeStep = l.Value("timeStep", 8);
        for (int f = 0; f < (int)frames.size() / 16; f++)
        {
            int k = f == activeFrame ? phase % phases : phases;
            int a = (f * (phases + 1) + k) * 8;
            if ((int)frameAtlas.size() < a + 8)
                continue;
            for (int side = 0; side < 4; side++)
            {
                int g = f * 16 + side * 4;
                Quad(s, frameAtlas[a + side * 2], frameAtlas[a + side * 2 + 1], frames[g + 2], frames[g + 3], frames[g],
                    frames[g + 1]);
            }
        }
        int panelCount = (int)panels.size() / 3;
        for (int r = 0; r < (int)rows.size() / 8; r++)
        {
            int b = r * 8;
            int x = rows[b + 4], y = rows[b + 5] + Lift(rowLift[id], r), height = rows[b + 7];
            for (int p = 0; p < panelCount; p++)
                if (panels[p * 3] == r)
                    Quad(s, rows[b] + panels[p * 3 + 1] - x, rows[b + 1], panels[p * 3 + 2], height, panels[p * 3 + 1],
                        y + Lift(panelLift[id], p));
            int index = 0;
            for (int p = 0; p < panelCount; p++)
            {
                if (panels[p * 3] != r)
                    continue;
                int px = panels[p * 3 + 1], width = panels[p * 3 + 2], py = y + Lift(panelLift[id], p);
                if (selected[r] == index)
                    Quad(s, rows[b + 2] + px - x, rows[b + 3], width, height, px, py);
                else if (!enabled[p])
                    Quad(s, rows[b] + px - x, rows[b + 1], width, height, px, py, Dimmed);
                index++;
            }
        }
        for (int i = 0; i + 6 <= (int)pieces.size(); i += 6)
            Quad(s, pieces[i], pieces[i + 1], pieces[i + 2], pieces[i + 3], pieces[i + 4],
                pieces[i + 5] + Lift(pieceLift[id], i / 6));
        if (!times || digits.empty())
            return;
        //O tempo: o minuto em um dígito, ', os segundos, ", os milésimos.
        const int Apostrophe = 10, Quote = 11;
        for (int t = 0; t < timeCount && t * 2 + 1 < (int)timeSpots.size(); t++)
        {
            int time = times[t];
            int glyphs[8] = { time >> 24 & 15, Apostrophe, time >> 20 & 15, time >> 16 & 15, Quote, time >> 8 & 15,
                time >> 4 & 15, time & 15 };
            int x = timeSpots[t * 2], y = timeSpots[t * 2 + 1] + timeLift[id];
            for (int c = 0; c < 8; c++)
            {
                int g = glyphs[c];
                if (g * 4 + 3 < (int)digits.size())
                    Quad(s, digits[g * 4], digits[g * 4 + 1], digits[g * 4 + 2], digits[g * 4 + 3], x + timeStep * c, y);
            }
        }
    }

    SceneId RunMenu(Game& game)
    {
        game.ClearConsole();
        //Os dados do menu só existem nesta cena.
        std::unique_ptr<Menu> menu(new Menu(game));
        if (!menu->Load())
        {
            std::printf("Erro: arquivos do menu (romfs:/ui, romfs:/models)\n");
            return SceneId::Logo;
        }
        return menu->Run();
    }
}
