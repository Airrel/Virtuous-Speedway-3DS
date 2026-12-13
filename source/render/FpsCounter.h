//O contador de FPS: no canto inferior direito da tela de baixo, 4 pixels da borda, em todas as cenas, com a fonte
//amarela 8 x 16 do SH2 da Loading (ui/DemoOverlay). O valor é a média do último segundo (quadros / tempo), trocado
//1 vez por segundo. Fica por cima de tudo (Renderer::SetBottomOverlay); com o console na tela de baixo (SELECT), só
//conta.
#pragma once
#include <3ds.h>
#include <citro3d.h>
#include "SpriteBatch.h"

namespace vrrender
{
    class FpsCounter
    {
    public:
        bool Load();
        void Free();
        //Liga ao Renderer: a partir daí conta e desenha em cada EndFrame.
        static void Overlay(void* self, bool bottomDrawn);

        SpriteBatch* sprites = nullptr;

    private:
        void Frame(bool bottomDrawn);

        C3D_Tex font{};
        bool loaded = false;
        int frames = 0, value = 0;
        u64 start = 0;
    };
}
