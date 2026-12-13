//O 2D da demo (Docs/05_UI.md):
//  - tela de cima, por cima do 3D: as metades do logo nas faixas fechando, com o fundo quadriculado na largura
//    toda, o "V.R." grande que pisca, o "PRESS START BUTTON" que pisca e o fade. As faixas pretas são a janela do
//    3D (Renderer::SetViewWindow, de Screen.ViewTop/ViewBottom).
//  - tela de baixo: o logo do jogo, escurecido com o ranking, e por cima o cabeçalho, o RANKING, o nome da pista,
//    as 5 linhas escritas 2 caracteres por tick e o © SEGA.
//Tudo do estado da Sim no tick atual, sem interpolar: são passos inteiros por tick, como no original.
#pragma once
#include "SpriteBatch.h"
#include "UiLayout.h"
#include "sim.h"
#include <vector>

namespace vrrender
{
    class DemoScreens
    {
    public:
        DemoScreens() = default;
        DemoScreens(const DemoScreens&) = delete;
        DemoScreens& operator=(const DemoScreens&) = delete;
        ~DemoScreens() { Free(); }

        bool Load();
        void Free();

        void DrawTop(SpriteBatch& sprites, vrsim::RaceState& race);
        void DrawBottom(SpriteBatch& sprites, vrsim::RaceState& race, vrsim::PhysicsTables& tables);

        //Linha do original (de 224) -> linha da tela de 240, arredondada.
        static int Px(float line);

    private:
        //Um sprite do atlas (u, v, largura, altura) e a posição na tela do original (x, y).
        struct Sprite
        {
            int u = 0, v = 0, width = 0, height = 0, x = 0, y = 0;
        };
        static Sprite MakeSprite(const vrassets::UiLayout& layout, const char* rect, const char* position);
        void Strip(SpriteBatch& sprites, C3D_Tex& tex, int from, int to, int firstRow, bool back);

        C3D_Tex logo{}, bigLogo{}, back{}, overlay{};
        bool loaded = false;
        Sprite header, ranking, sega, pressStart, tracks[5];
        std::vector<int> rows;
        int glyphHeight = 14;
        std::vector<uint8_t> text;
    };
}
