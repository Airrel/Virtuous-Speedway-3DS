//As sub-telas das OPTIONS e o menu da pausa. O desenho usa o atlas e o layout das OPTIONS (ui/Options), com as letras
//da ROM montadas pelo extrator (options_volume e options_extra), e serve às duas telas que o mostram:
//  - a cena Menu: a lista das OPTIONS (8 itens a cada 20 linhas: LEVEL, B.G.M., S.E., VOICE, CONTROL SETTINGS, AUDIO
//    SETTINGS, VIDEO SETTINGS e EXIT) e as três páginas;
//  - a corrida: a página Pause (CONTINUE e QUIT) e a VIDEO SETTINGS (o SELECT da pausa), na tela de baixo.
//Nas páginas: cima/baixo andam com volta; A ou Y (o C) escolhem; B ou START voltam (o EXIT também).
#pragma once
#include "Game.h"
#include "UiLayout.h"
#include "Settings.h"
#include "MenuRig.h"

namespace vrflow
{
    namespace OptionsInput
    {
        const int Back = MenuPad::ButtonB | MenuPad::Start;
        const int Choose = MenuPad::ButtonA | MenuPad::ButtonC;
        //Cima/baixo com volta; true se andou.
        bool Move(int pressed, int& item, int items);
        int Step(int pressed);
    }

    //AUDIO SETTINGS: o passo de 0 a 10 de cada canal (Game::VolumeLabel), aplicado na hora e salvo ao sair.
    struct VolumePage
    {
        enum { ExitItem = Game::VolumeChannels, Items = Game::VolumeChannels + 1 };
        int item = 0;
        int steps[Game::VolumeChannels] = {};
        void Enter(Game& game);
        //Devolve true para sair; cursor: houve movimento ou troca (o som do cursor).
        bool Select(Game& game, int pressed, bool& cursor);
    };

    //VIDEO SETTINGS: tudo vale na hora (a corrida lê ao começar e, na pausa, a cada mudança) e vai ao arquivo ao sair.
    struct VideoPage
    {
        enum { CarLodItem = 0, SmoothSkyItem = 1, DepthOfViewItem = 2, DepthLevelItem = 3, DefaultItem = 4, ExitItem = 5,
            Items = 6 };
        int item = 0;
        void Enter() { item = CarLodItem; }
        bool Select(Game& game, int pressed, bool& cursor);
    };

    //CONTROL SETTINGS (só os botões da corrida): A ou Y numa ação espera o botão novo (A, B, X, Y, L, R, ZL, ZR), START
    //cancela; DEFAULT volta às ligações padrão; B, START ou EXIT gravam e voltam.
    struct ControlPage
    {
        enum { DefaultItem = RaceBindings::Count, ExitItem = RaceBindings::Count + 1, Items = RaceBindings::Count + 2 };
        int item = 0;
        bool capturing = false;
        void Enter() { item = 0; capturing = false; }
        //Na espera, a cada quadro desenhado, com os botões que desceram nele. true quando acabou (o menu descarta os
        //apertos guardados, para o botão escolhido não valer também na lista).
        bool Capture(Game& game, u32 down);
        bool Select(Game& game, int pressed, bool& cursor);
    };

    class OptionsPanel
    {
    public:
        enum class Page { Main = 0, Audio = 1, Video = 2, Control = 3, Pause = 4 };
        enum { LevelItem = 0, BgmItem = 1, SeItem = 2, VoiceItem = 3, ControlItem = 4, AudioItem = 5, VideoItem = 6,
            ExitItem = 7, Items = 8 };
        enum { ContinueItem = 0, QuitItem = 1, PauseItems = 2 };

        //O layout e o atlas das OPTIONS; marginY: a linha da tela do y 0 do layout (a margem de cima, 8).
        void Bind(const vrassets::UiLayout& layout, C3D_Tex& atlas, int marginY)
        {
            l = &layout;
            tex = &atlas;
            margin = marginY;
        }
        //Com o 2D da tela de baixo já começado. values: LEVEL, B.G.M., S.E. e VOICE (só na lista).
        void Draw(Game& game, vrrender::SpriteBatch& sprites, int phase, Page page, int cursor, bool lit,
            const int* values, const VolumePage* volume, const ControlPage* control);

    private:
        const vrassets::UiLayout* l = nullptr;
        C3D_Tex* tex = nullptr;
        vrrender::SpriteBatch* batch = nullptr;
        int margin = 8;

        void Quad(int u, int v, int width, int height, int x, int y, u32 color = 0xFFFFFFFF);
        void Piece(const char* key, int x, int y);
        void Word(const char* key, int right, int y);
        void RomLabel(int rom, bool on, int right, int y);
        void Item(const char* key, int index, int x, int y);
        void Bar(int steps, bool on, int x, int y);
        void OnOff(bool value, bool on, int x, int y);
        void Number(int tenths, bool on, int x, int y);
        void Text(const char* text, bool lit, int x, int y);
        void Frame(int phase);
        void DrawMain(int cursor, bool lit, const int* values);
        void DrawAudio(int cursor, bool lit, const VolumePage& volume);
        void DrawVideo(Game& game, int cursor, bool lit);
        void DrawControl(Game& game, int cursor, bool lit, const ControlPage& control);
        void DrawPause(int cursor);
    };
}
