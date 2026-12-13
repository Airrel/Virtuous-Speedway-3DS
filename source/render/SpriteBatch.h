//O 2D (Docs/05_UI.md). Quads em pixels inteiros da tela (400 x 240 em cima, 320 x 240 embaixo, y = 0 em cima),
//com retângulos dos atlas em pixels (do canto de cima à esquerda) e uma cor por vértice. Os quads seguidos com a
//mesma textura viram um draw call só.
//
//Sem profundidade, sem culling, com alpha (os atlas RGBA5551 têm alpha 0 ou 1; os fades usam alpha da cor).
#pragma once
#include <citro3d.h>

namespace vrrender
{
    class SpriteBatch
    {
    public:
        bool Init();
        void Exit();

        //No começo de cada quadro (depois do C3D_FrameBegin, que espera a GPU do quadro anterior): o buffer de
        //vértices recomeça.
        void NewFrame() { used = 0; }

        //Começa o 2D numa tela já escolhida (Renderer::BeginEye ou BeginBottom), com a largura dela (400 ou 320).
        void Begin(int screenWidth);
        void End() { Flush(); }

        //Um retângulo do atlas (u, v do canto de cima, em pixels), 1:1, na posição x, y da tela. color = RGBA
        //(0xRRGGBBAA) multiplicada pela textura.
        void Image(C3D_Tex& tex, int u, int v, int width, int height, int x, int y, u32 color = 0xFFFFFFFF);
        //A forma geral: a área x0..x1, y0..y1 da tela com as coordenadas de textura u0..u1 (esquerda, direita) e
        //v0..v1 (em cima, embaixo; v = 1 é a linha de cima da textura). Repetir: textura com wrap e u ou v além de 0..1.
        void Area(C3D_Tex& tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
            u32 color = 0xFFFFFFFF);
        //Um retângulo de cor lisa (faixas pretas, fades).
        void Fill(float x0, float y0, float x1, float y1, u32 color);
        //Um quadrilátero qualquer (4 cantos x, y na ordem do contorno) com uma cor só do atlas (u, v em 0..1; o centro de
        //um texel): o ponteiro do conta-giros e o "GOAL" / "GAME OVER".
        void Polygon(C3D_Tex& tex, const float* xy, float u, float v, u32 color = 0xFFFFFFFF);
        //Desloca na horizontal tudo o que vier depois (pixels; o HUD de cima no 3D). Volta a 0 no Begin.
        void SetOffset(float x) { offsetX = x; }

        int drawCalls = 0;

    private:
        struct Vertex
        {
            float x, y, u, v;
            u8 r, g, b, a;
        };
        enum { MaxVertices = 6 * 2048 };

        void Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u32 color);
        void Use(C3D_Tex* tex);
        void Flush();

        DVLB_s* dvlb = nullptr;
        shaderProgram_s program;
        int locProjection = -1;
        C3D_Mtx projectionTop, projectionBottom;
        Vertex* vertices = nullptr;     //memória linear
        int used = 0, first = 0;
        C3D_Tex* texture = nullptr;     //textura da sequência atual; nullptr = cor lisa
        bool started = false;
        float offsetX = 0.0f;
    };
}
