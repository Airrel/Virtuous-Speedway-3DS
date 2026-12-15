//As duas telas dos menus, usadas pela cena Menu e pela Records: o xadrez das duas telas (o do MODE SELECT ou o cinza
//das OPTIONS), o modelo girando na tela de cima, na câmera com a projeção do SH2 ampliada e a luz de ui/ModeSelect.txt,
//o 3D dos menus e o fade preto por alpha nas duas telas.
#pragma once
#include <vector>
#include "Game.h"
#include "UiLayout.h"

namespace vrflow
{
    //MenuPad: os bits do NameEntry (C86C), os mesmos nas telas do Menu e na Records. Read: o d-pad, B, Y (o C), A e
    //START deste quadro (o SELECT vale como START); Stick: o Circle Pad para cima ou para baixo, passando da metade do curso (~156).
    namespace MenuPad
    {
        const int Up = vrsim::NameEntry::Up, Down = vrsim::NameEntry::Down, Left = vrsim::NameEntry::Left,
            Right = vrsim::NameEntry::Right, ButtonB = vrsim::NameEntry::ButtonB, ButtonC = vrsim::NameEntry::ButtonC,
            ButtonA = vrsim::NameEntry::ButtonA, Start = vrsim::NameEntry::Start;
        const int Decide = ButtonA | ButtonC | Start;   //START/A/C escolhem ($E0)
        const int StickThreshold = 78;

        inline int Read(u32 keys)
        {
            int p = 0;
            if (keys & KEY_DUP) p |= Up;
            if (keys & KEY_DDOWN) p |= Down;
            if (keys & KEY_DLEFT) p |= Left;
            if (keys & KEY_DRIGHT) p |= Right;
            if (keys & KEY_B) p |= ButtonB;
            if (keys & KEY_Y) p |= ButtonC;
            if (keys & KEY_A) p |= ButtonA;
            if (keys & (KEY_START | KEY_SELECT)) p |= Start;
            return p;
        }

        inline int Stick()
        {
            circlePosition c;
            hidCircleRead(&c);
            return c.dy > StickThreshold ? Up : c.dy < -StickThreshold ? Down : 0;
        }
    }

    //Um modelo da tela de cima, com o registro dele no layout da tela (modelPositions / modelAngles).
    struct MenuModel
    {
        vrassets::Model model;
        C3D_Tex palette{};
        bool loaded = false;
        float x = 0, y = 0, z = 0, scale = 1.0f;
        int angleX = 0, angleZ = 0;

        MenuModel() = default;
        MenuModel(const MenuModel&) = delete;
        MenuModel& operator=(const MenuModel&) = delete;
        ~MenuModel()
        {
            if (loaded)
                C3D_TexDelete(&palette);
        }
        //romfs:/models/<screen>/<prefix><index>/<prefix><index>.vrm e a Palette.t3x dele.
        bool Load(const char* screen, const char* prefix, int index);
        //O registro do layout: posição x distance, ângulos X e Z.
        void Place(const vrassets::UiLayout& layout, int index, float distance, float modelScale);
    };

    class MenuRig
    {
    public:
        explicit MenuRig(Game& g) : game(g) {}
        ~MenuRig();
        MenuRig(const MenuRig&) = delete;
        MenuRig& operator=(const MenuRig&) = delete;
        //Os xadrezes, a luz e a câmera (de ui/ModeSelect.txt).
        bool Load();
        const vrassets::UiLayout& ModeLayout() const { return mode; }

        //O quadro inteiro: a tela de cima (o xadrez longe, o modelo com o rumo heading, em $2000 por volta, e o fade) e,
        //sem o console, a de baixo (o xadrez, o 2D de drawBottom e o fade). gray: o xadrez das OPTIONS.
        template <class F> void Draw(const MenuModel* model, float heading, float fade, bool gray, F drawBottom)
        {
            BeginFrame();
            DrawTop(model, heading, fade, gray);
            if (!game.showStats)
            {
                BeginBottom(gray);
                drawBottom();
                EndBottom(fade);
            }
            game.renderer.EndFrame();
        }

    private:
        Game& game;
        vrassets::UiLayout mode;
        C3D_Tex back{}, optionsBack{};
        bool hasBack = false, hasOptionsBack = false;
        float light[3] = { 0.707f, -0.5f, 0.5f };
        float frustum[4] = {};                      //esquerda, direita, embaixo, em cima (tangentes)

        void BeginFrame();
        void DrawTop(const MenuModel* model, float heading, float fade, bool gray);
        void DrawModel(const MenuModel& m, float heading);
        void BeginBottom(bool gray);
        void EndBottom(float fade);
        C3D_Tex& Checker(bool gray) { return gray ? optionsBack : back; }
        int CheckerScroll(bool gray) const { return gray ? 0 : mode.Value("backScroll", 4); }
    };
}
