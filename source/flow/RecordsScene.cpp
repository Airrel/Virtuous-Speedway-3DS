//A NAME ENTRY e o RESULT depois da corrida (Docs/07_Flow.md). A lógica é a do original (NameEntry,
//ResultSheet, no sim); aqui ficam o ritmo, o controle, o som, os fades e as telas: as duas do MenuRig (o xadrez do MODE
//SELECT e, na de cima, o carro do jogador girando, o do CAR SELECT, $80 a cada 2 quadros) e o 2D na de baixo.
//  NAME ENTRY ($88FB98): só se a corrida entrou no ranking ou fez a melhor volta (A014); música $92. Uma passada a cada
//    NameEntry::PassFrames quadros; o fade e a saída da música são os da NameEntry. No fim, os recordes vão para o save.
//  RESULT ($8909AE): música $8E; uma passada por quadro: fade de entrada (10), a espera (A, C ou START escolhem, com o
//    $A8, o fade de saída e a música saindo) e o fade de saída (10). Com as 5 voltas feitas, o INSTANT REPLAY ? YES NO:
//    esquerda/direita andam o cursor ($A9), B escolhe o NO; o do cursor pulsa ($8919B8). YES carrega a corrida de novo
//    em replay (pela Loading); senão, o MODE SELECT (no original, o logo). Depois do replay o RESULT volta sem a NAME
//    ENTRY.
//  TA RESULT ($891142): sem o TOTAL e sem a pergunta; uma passada a cada 2 quadros. Cima ou baixo segurados (ou o Circle
//    Pad) rolam as voltas na janela de 5 linhas (2 linhas de pixel por passada, 8 passadas por volta, até A02A); A, B,
//    C ou START saem para o COURSE SELECT do Time Attack ($891862).
//  Com Game::replaySaved (o 2P do MODE SELECT, que fica escurecido), abre aqui o RESULT da corrida gravada, sem a NAME
//  ENTRY.
//Controle da NAME ENTRY: esquerda/direita andam o cursor, cima/baixo trocam maiúsculas/minúsculas, A e Y são o A e o C
//do original, START termina e B apaga (MenuPad).
#include "Game.h"
#include "InputScript.h"
#include <cstdio>
#include <memory>
#include "MenuRig.h"
#include "TextureFile.h"
#include "UiLayout.h"

using namespace vrsim;

namespace vrflow
{
    namespace
    {
        const int FramesPerTick = 2;        //o ciclo do CAR SELECT, de onde vem o carro
        const int HeadingStep = 0x80;
        const int ResultFade = NameEntry::FadePasses;
        const int ScrollStep = 2, ScrollPasses = 7; //$1B0 / $D8; A02E
        const int RowHeight = 16, Margin = 8;
        const uint8_t NameEntryMusic = 0x92, ResultMusic = 0x8E, CursorSound = 0xA9, DecideSound = 0xA8;
        //$890674: o glifo de cada caractere.
        const int PeriodGlyph = 52, ExclamationGlyph = 53, OtherGlyph = 54, SpaceGlyph = 55, BackspaceGlyph = 56,
            EndGlyph = 57, LowerGlyph = 26;
        const int ApostropheGlyph = 10, QuoteGlyph = 11;

        class Records
        {
        public:
            explicit Records(Game& g) : game(g), rig(g), book(g.Records()) {}
            ~Records()
            {
                if (hasAtlas)
                    C3D_TexDelete(&atlas);
            }
            bool Load();
            SceneId Run();

        private:
            enum class State { NameEntry, ResultFadeIn, Result, ResultFadeOut, Done };

            Game& game;
            MenuRig rig;
            RecordBook& book;
            vrassets::UiLayout layout;
            C3D_Tex atlas{};
            bool hasAtlas = false;
            std::unique_ptr<MenuModel> cars[CarTypes];

            State state = State::NameEntry;
            NameEntry entry;
            ResultSheet sheet;
            std::vector<uint8_t> chars;
            int wait = 0, pressed = 0, frameCount = 0, heading = 0;
            int cursor = 0, pulse = 0, pulseStep = 2;   //A019 (0 YES, 1 NO), A01A e A01C
            int resultFrame = 0;
            int scroll = 0, shownScroll = 0, scrollStep = 0, scrollCount = 0;
            //O fade em andamento (o valor atual e a contagem).
            float fade = 1.0f;
            int fadeLeft = 0, fadeFrames = 1;
            bool fadeOut = false, fadeMusic = false;
            //A janela do quadro do RESULT: Quad corta o que passa dela.
            int clipTop = -(1 << 30), clipBottom = 1 << 30;

            void Step60(int held);
            void NameEntryPass(int held);
            void ResultPass();
            bool PassFrame();
            void TimeAttackPass(int held);
            void StartScroll(int step) { scrollStep = step; scrollCount = ScrollPasses; }
            void MoveCursor(int to);
            void Decide();
            void Pulse();
            void StartResult();
            SceneId Leave();
            void StartFade(int frames, bool toBlack, bool music);
            bool StepFade();

            void Draw();
            void DrawBottom();
            void DrawNameEntry();
            void DrawResult();
            void Quad(int u, int v, int width, int height, int x, int y);
            void Piece(const char* key);
            void Piece(const std::vector<int>& piece, int x, int y);
            void Item(const char* series, int index, int x, int y);
            void Item(const std::vector<int>& series, int index, int x, int y);
            void Time(int time, int x, int y, const std::vector<int>& font);
            void Letter(int c, int position);
            int At(const char* key, int i) const;
        };

        bool Records::Load()
        {
            if (!rig.Load() || !layout.Load("romfs:/ui/Records.txt"))
                return false;
            if (!vrassets::LoadTexture("romfs:/ui/Records.t3x", atlas))
                return false;
            hasAtlas = true;
            //Os carros do CAR SELECT, no tamanho e na distância de lá (o registro do layout dele).
            vrassets::UiLayout carSelect;
            if (!carSelect.Load("romfs:/ui/CarSelect.txt"))
                return false;
            for (int i = 0; i < CarTypes; i++)
            {
                cars[i].reset(new MenuModel());
                if (!cars[i]->Load("CarSelect", "Car", i))
                    return false;
                cars[i]->Place(carSelect, i, 1.0f, 1.0f);
            }
            for (int c : layout.Get("chars"))
                chars.push_back((uint8_t)c);
            return true;
        }

        SceneId Records::Run()
        {
            game.sound.StopAll();
            game.sound.SetBank(vraudio::RaceSound::Bank::Menu);
            //A corrida gravada: o livro recebe Type, Track, Laps e RaceBest dela.
            if (game.replaySaved && !game.LoadReplay(book))
                game.replaySaved = false;
            if (!book.HasRace)
                return SceneId::Menu;   //sem corrida: de volta ao menu
            bool afterReplay = game.replayReturning;
            game.replayReturning = false;
            if (book.NewRecordFlags != 0 && !afterReplay && !game.replaySaved)
            {
                entry = NameEntry(book, chars);
                state = State::NameEntry;
                game.sound.Play(NameEntryMusic);
                fade = 1.0f;
            }
            else
                StartResult();

            while (aptMainLoop())
            {
                vrdebug::ScanInput();
                u32 down = vrdebug::KeysDown(), keys = vrdebug::KeysHeld();
                game.ToggleStats(down, keys);
                int held = MenuPad::Read(keys);
                pressed |= MenuPad::Read(down);
                //A lógica roda um quadro de 60 Hz por vez (3 por desenho no Old 3DS) e o desenho fica com o último.
                for (int i = 0; i < game.logicPerDraw && state != State::Done; i++)
                    Step60(held);
                game.sound.Update();
                Draw();
                if (game.showStats && frameCount % 60 < game.logicPerDraw)
                {
                    game.PrintHeader(state == State::NameEntry ? "RECORDS: NAME ENTRY"
                        : sheet.TimeAttack ? "RECORDS: TA RESULT" : "RECORDS: RESULT");
                    std::printf("recordes %02X  fita %d ticks   \nsave: %s   \n", book.NewRecordFlags, game.tape.Count,
                        game.save.LastWriteFailed() ? "FALHOU" : "ok");
                }
                if (state == State::Done)
                    return Leave();
            }
            return SceneId::Quit;
        }

        void Records::Step60(int held)
        {
            if (state == State::NameEntry)
            {
                if (--wait <= 0)
                    NameEntryPass(held);
            }
            else if (PassFrame())
            {
                switch (state)
                {
                    case State::ResultFadeIn:
                        if (StepFade())
                            state = State::Result;
                        break;
                    case State::Result:
                        if (sheet.TimeAttack)
                            TimeAttackPass(held | MenuPad::Stick());
                        else
                            ResultPass();
                        break;
                    case State::ResultFadeOut:
                        if (StepFade())
                            state = State::Done;
                        break;
                    default:
                        break;
                }
                pressed = 0;
                Pulse();
            }
            if (frameCount % FramesPerTick == 0)
                heading = (heading + HeadingStep) & 0xFFFF;
            frameCount++;
        }

        //Uma passada; a próxima vem PassFrames quadros depois (o valor de antes da passada).
        void Records::NameEntryPass(int held)
        {
            wait = entry.PassFrames();
            entry.Pass(held << 8 | pressed);
            pressed = 0;
            if (entry.Sound == NameEntry::SoundCursor)
                game.sound.Play(CursorSound);
            else if (entry.Sound == NameEntry::SoundDecide)
                game.sound.Play(DecideSound);
            float k = entry.FadeLeft / (float)NameEntry::FadePasses;
            if (entry.State == NameEntry::Step::Done)
                fade = 1.0f;
            else if (entry.FadeMode == 1)
                fade = k;
            else if (entry.FadeMode == 2)
            {
                fade = 1.0f - k;
                game.sound.SetMusicLevel(k);
            }
            else
                fade = 0.0f;
            if (entry.State == NameEntry::Step::Done)
            {
                game.SaveRecords();
                StartResult();
            }
        }

        //$89130E: A, C ou START escolhem; B escolhe o NO de uma vez (B é o voltar do 3DS; no original, com o cursor no
        //YES, B só levava o cursor ao NO); esquerda/direita andam o cursor (só com a pergunta).
        void Records::ResultPass()
        {
            bool question = !sheet.NoFifthLap;
            if (pressed & MenuPad::Decide)
                Decide();
            else if (pressed & MenuPad::ButtonB)
            {
                if (question)
                    cursor = 1;
                Decide();
            }
            else if (question && (pressed & MenuPad::Left))
            {
                if (cursor != 0)
                    MoveCursor(0);
            }
            else if (question && (pressed & MenuPad::Right) && cursor == 0)
                MoveCursor(1);
        }

        //O RESULT passa a cada quadro; a TA RESULT a cada 2, no segundo (os apertos ficam guardados).
        bool Records::PassFrame()
        {
            resultFrame++;
            return !sheet.TimeAttack || (resultFrame & 1) == 0;
        }

        //$89146E: o quadro é desenhado antes da rolagem andar; a rolagem em curso segura o controle até a última das 8
        //passadas, que já lê o controle.
        void Records::TimeAttackPass(int held)
        {
            shownScroll = scroll;
            if (scrollStep != 0)
            {
                scroll += scrollStep;
                if (scrollCount-- > 0)
                    return;
                scrollStep = 0;
            }
            if (pressed & (MenuPad::Decide | MenuPad::ButtonB))
                Decide();
            else if (held & MenuPad::Up)
            {
                if (scroll > 0)
                    StartScroll(-ScrollStep);
            }
            else if ((held & MenuPad::Down) && scroll < sheet.ScrollLimit)
                StartScroll(ScrollStep);
        }

        void Records::MoveCursor(int to)
        {
            game.sound.Play(CursorSound);
            cursor = to;
        }

        void Records::Decide()
        {
            game.sound.Play(DecideSound);
            state = State::ResultFadeOut;
            StartFade(ResultFade, true, true);
        }

        //$891A28: o brilho do cursor vai e volta de 0 a 31, 2 por quadro.
        void Records::Pulse()
        {
            int d0 = pulse + pulseStep;
            if (d0 > 0x1F)
            {
                d0 = 0x1F;
                pulseStep = -2;
            }
            else if (d0 < 0)
            {
                d0 = 0;
                pulseStep = 2;
            }
            pulse = d0;
        }

        //$8909AE
        void Records::StartResult()
        {
            sheet = ResultSheet(book);
            cursor = 0;
            pulse = 0;
            pulseStep = 2;
            resultFrame = 0;
            scroll = shownScroll = scrollStep = 0;
            state = State::ResultFadeIn;
            StartFade(ResultFade, false, false);
            game.sound.Play(ResultMusic); //de volta ao volume cheio
        }

        //$8917F4: YES com as 5 voltas, o replay (a corrida, pesada, pela Loading); senão o MODE SELECT. A TA RESULT
        //volta ao COURSE SELECT do Time Attack ($891862).
        SceneId Records::Leave()
        {
            game.sound.StopAll();
            if (!sheet.TimeAttack && !sheet.NoFifthLap && cursor == 0 && game.tape.Count > 0)
            {
                //A pista da corrida (ou da gravada) e o carro e o câmbio da fita.
                game.replayPlaying = true;
                game.raceTrack = book.Track;
                game.raceCar = game.replayCar;
                game.manualGearbox = game.replayManual;
                game.afterLoading = SceneId::Race;
                return SceneId::Loading;
            }
            game.backToTimeAttackCourse = sheet.TimeAttack;
            book.HasRace = false;
            game.replaySaved = false;
            return SceneId::Menu;
        }

        void Records::StartFade(int frames, bool toBlack, bool music)
        {
            fadeFrames = fadeLeft = frames > 1 ? frames : 1;
            fadeOut = toBlack;
            fadeMusic = toBlack && music;
            fade = toBlack ? 0.0f : 1.0f;
        }

        bool Records::StepFade()
        {
            if (fadeLeft <= 0)
                return true;
            float k = --fadeLeft / (float)fadeFrames;
            fade = fadeOut ? 1.0f - k : k;
            if (fadeMusic)
                game.sound.SetMusicLevel(k);
            return fadeLeft == 0;
        }

        //O carro gira como o do CAR SELECT: $80 a cada 2 quadros, interpolado.
        void Records::Draw()
        {
            int last = frameCount - 1;
            int tickFrame = last < 0 ? 0 : last % FramesPerTick;
            float h = heading - HeadingStep + HeadingStep * tickFrame / (float)FramesPerTick;
            const MenuModel* car = book.Type >= 0 && book.Type < CarTypes ? cars[book.Type].get() : nullptr;
            rig.Draw(car, h, fade, false, [this] { DrawBottom(); });
        }

        void Records::Quad(int u, int v, int width, int height, int x, int y)
        {
            if (y < clipTop)
            {
                height -= clipTop - y;
                v += clipTop - y;
                y = clipTop;
            }
            if (y + height > clipBottom)
                height = clipBottom - y;
            if (height > 0)
                game.sprites.Image(atlas, u, v, width, height, x, y + Margin);
        }

        void Records::Piece(const char* key)
        {
            const std::vector<int>& p = layout.Get(key);
            if (p.size() >= 6)
                Piece(p, p[4], p[5]);
        }

        void Records::Piece(const std::vector<int>& piece, int x, int y)
        {
            if (piece.size() >= 4)
                Quad(piece[0], piece[1], piece[2], piece[3], x, y);
        }

        void Records::Item(const char* series, int index, int x, int y)
        {
            Item(layout.Get(series), index, x, y);
        }

        void Records::Item(const std::vector<int>& series, int index, int x, int y)
        {
            if (index >= 0 && index * 4 + 3 < (int)series.size())
                Quad(series[index * 4], series[index * 4 + 1], series[index * 4 + 2], series[index * 4 + 3], x, y);
        }

        //$890606: m m ' s s " c d u, um caractere a cada digitStep pixels (o dígito 12 é o traço).
        void Records::Time(int time, int x, int y, const std::vector<int>& font)
        {
            int step = layout.Value("digitStep", 8);
            int glyphs[9] = { time >> 28 & 15, time >> 24 & 15, ApostropheGlyph, time >> 20 & 15, time >> 16 & 15,
                QuoteGlyph, time >> 8 & 15, time >> 4 & 15, time & 15 };
            for (int i = 0; i < 9; i++)
                Item(font, glyphs[i], x + step * i, y);
        }

        //$890674
        void Records::Letter(int c, int position)
        {
            int glyph;
            if (c == ' ') glyph = SpaceGlyph;
            else if (c == NameEntry::Backspace) glyph = BackspaceGlyph;
            else if (c == NameEntry::End) glyph = EndGlyph;
            else if (c == '.') glyph = PeriodGlyph;
            else if (c == '!') glyph = ExclamationGlyph;
            else if (c >= 'A' && c <= 'Z') glyph = c - 'A';
            else if (c >= 'a' && c <= 'z') glyph = c - 'a' + LowerGlyph;
            else glyph = OtherGlyph;
            Item("letters", glyph, At("nameLetters", 0) + position * layout.Value("letterStep", 48), At("nameLetters", 1));
        }

        int Records::At(const char* key, int i) const
        {
            const std::vector<int>& v = layout.Get(key);
            return i < (int)v.size() ? v[i] : 0;
        }

        //A moldura tracejada do MODE SELECT ($E22C, 8 fases, um passo por quadro) e a tela da vez.
        void Records::DrawBottom()
        {
            int last = frameCount - 1 < 0 ? 0 : frameCount - 1;
            int phase = last % layout.Value("phases", 8);
            const std::vector<int>& f = layout.Get("frame");
            const std::vector<int>& atlasUv = layout.Get("frameAtlas");
            int p = phase * 8;
            if (f.size() >= 16 && (int)atlasUv.size() >= p + 8)
                for (int k = 0; k < 4; k++)
                    Quad(atlasUv[p + k * 2], atlasUv[p + k * 2 + 1], f[k * 4 + 2], f[k * 4 + 3], f[k * 4], f[k * 4 + 1]);
            if (state == State::NameEntry)
                DrawNameEntry();
            else
                DrawResult();
        }

        //$890128 / $890148 / $89071C.
        void Records::DrawNameEntry()
        {
            Piece("laurel");
            Item("cars", book.Type, At("nameCar", 0), At("nameCar", 1));
            Item("courses", book.Track, At("nameCourse", 0), At("nameCourse", 1));
            Piece("nameLabels");
            Piece("nameTitle");
            const std::vector<int>& digits = layout.Get("digits");
            if (entry.Ranking())
            {
                Piece("nameTotal");
                Time(book.ResultTotal, At("nameTotalTime", 0), At("nameTotalTime", 1), digits);
                Piece((book.NewRecordFlags & 2) != 0 ? "nameFastestLap" : "nameBestLap");
                Time(book.RaceBest, At("nameBestTime", 0), At("nameBestTime", 1), digits);
                Piece("nameRanking");
                Item("ranks", book.NewRank, At("nameRank", 0), At("nameRank", 1));
            }
            else
            {
                Piece("nameFastestMade");
                Time(RecordBook::ReadLong(book.BestLaps, book.NewBestLapIndex + 4), At("nameFastestTime", 0),
                    At("nameFastestTime", 1), digits);
            }
            bool visible = entry.Visible != 0;
            if (entry.State == NameEntry::Step::Input)
            {
                //$890796: as gravadas e, piscando, a do cursor na próxima posição.
                for (int i = 0; i < entry.LetterCount; i++)
                    if (entry.Letter(i) != NameEntry::Space)
                        Letter(entry.Letter(i), i);
                if (visible && entry.LetterCount < NameEntry::Letters)
                    Letter(entry.CursorChar, entry.LetterCount);
            }
            else if (visible)
            {
                //$890506: o nome inteiro, sem os espaços e o END.
                for (int i = 0; i < NameEntry::Letters; i++)
                {
                    uint8_t c = entry.Letter(i);
                    if (c != NameEntry::Space && c != NameEntry::End)
                        Letter(c, i);
                }
            }
        }

        //$891B08 / $891240 / $8912A4.
        void Records::DrawResult()
        {
            Piece("resultTitle");
            Item("cars", book.Type, At("resultCar", 0), At("resultCar", 1));
            Item("courses", book.Track, At("resultCourse", 0), At("resultCourse", 1));
            Piece("resultLabels");
            Piece("resultHeader");
            const std::vector<int>& digits = layout.Get("digits");
            const std::vector<int>& bestDigits = layout.Get("bestDigits");
            int x = At("resultBoard", 0), y = At("resultBoard", 1);
            int bottom = y + layout.Value("boardRows", 5) * RowHeight, boardTime = layout.Value("boardTime", 48);
            clipTop = y;
            clipBottom = bottom;
            for (int i = 0; i < (int)sheet.Rows.size(); i++)
            {
                int rowY = y + i * RowHeight - shownScroll;
                if (rowY + RowHeight <= y || rowY >= bottom)
                    continue;
                Item("ranks", i, x, rowY);
                Time(sheet.Rows[i], x + boardTime, rowY, i == sheet.RedRow ? bestDigits : digits);
            }
            const std::vector<int>& bestLap = layout.Get("resultBestLap");
            if (sheet.BestLapRow >= 0 && bestLap.size() >= 6)
                Piece(bestLap, bestLap[4], bestLap[5] + sheet.BestLapRow * RowHeight - shownScroll);
            clipTop = -(1 << 30);
            clipBottom = 1 << 30;
            if (sheet.TimeAttack)
                return;
            Time(sheet.Total, At("resultTotalTime", 0), At("resultTotalTime", 1), digits);
            Piece("resultTotal");
            if (sheet.NoFifthLap || layout.Get("resultReplay").size() < 6)
                return;
            Piece("resultReplay");
            int level = pulse >> 1;
            Item("yes", cursor == 0 ? level : 0, At("resultYes", 0), At("resultYes", 1));
            Item("no", cursor == 1 ? level : 0, At("resultNo", 0), At("resultNo", 1));
        }
    }

    SceneId RunRecords(Game& game)
    {
        game.ClearConsole();
        //Os dados da tela só existem nesta cena.
        std::unique_ptr<Records> records(new Records(game));
        if (!records->Load())
        {
            std::printf("Erro: arquivos da Records (romfs:/ui, romfs:/models)\n");
            records.reset();
            return SceneId::Menu;
        }
        SceneId next = records->Run();
        consoleClear();
        return next;
    }
}
