//A versão no canto de baixo à esquerda da tela de baixo:
//"VER " + o número do arquivo VERSION (o VrVersion do link, sem a data), numa fonte de 3 x 5 pixels feita aqui (o 32X
//não tem fonte tão pequena), com uma sombra preta 1 pixel abaixo e à direita para ler sobre qualquer fundo. Na demo
//(DemoOverlay, longe do © SEGA) e nas OPTIONS. Cada pixel aceso é um retângulo de cor lisa (SpriteBatch::Fill): ~200
//quads, sem textura.
#pragma once
#include <cstring>
#include "SpriteBatch.h"

extern const char* const VrVersion;   //gerada no link (Makefile): "<versão> (aaaa-mm-dd hh:mm)"

namespace vrrender
{
    inline void DrawVersion(SpriteBatch& sprites, int margin = 3)
    {
        static const char Chars[] = "0123456789VERD. ?";
        //5 linhas de 3 colunas por caractere, na ordem de Chars ('#' = pixel aceso).
        static const char* const Glyphs[] = {
            "###", "# #", "# #", "# #", "###",   //0
            " # ", "## ", " # ", " # ", "###",   //1
            "###", "  #", "###", "#  ", "###",   //2
            "###", "  #", " ##", "  #", "###",   //3
            "# #", "# #", "###", "  #", "  #",   //4
            "###", "#  ", "###", "  #", "###",   //5
            "###", "#  ", "###", "# #", "###",   //6
            "###", "  #", "  #", "  #", "  #",   //7
            "###", "# #", "###", "# #", "###",   //8
            "###", "# #", "###", "  #", "###",   //9
            "# #", "# #", "# #", "# #", " # ",   //V
            "###", "#  ", "## ", "#  ", "###",   //E
            "## ", "# #", "## ", "# #", "# #",   //R
            "## ", "# #", "# #", "# #", "## ",   //D
            "   ", "   ", "   ", "   ", " # ",   //.
            "   ", "   ", "   ", "   ", "   ",   //espaço
            "###", "  #", " ##", "   ", " # ",   //?
        };
        const int GlyphHeight = 5, Cell = 4;
        const u32 TextColor = 0xC8C8C8FF, ShadowColor = 0x000000FF;
        char text[24] = "VER ";
        size_t n = std::strcspn(VrVersion, " ");
        if (n > sizeof text - 5)
            n = sizeof text - 5;
        std::strncat(text, VrVersion, n);
        int left = margin, top = 240 - margin - GlyphHeight - 1;    //- 1: a sombra
        for (int pass = 0; pass < 2; pass++)
        {
            int shift = pass == 0 ? 1 : 0;
            u32 tint = pass == 0 ? ShadowColor : TextColor;
            for (int i = 0; text[i]; i++)
            {
                const char* at = std::strchr(Chars, text[i]);
                int c = at ? (int)(at - Chars) : (int)(std::strchr(Chars, '?') - Chars);
                for (int row = 0; row < GlyphHeight; row++)
                    for (int col = 0; col < 3; col++)
                        if (Glyphs[c * GlyphHeight + row][col] == '#')
                        {
                            float x = (float)(left + i * Cell + col + shift), y = (float)(top + row + shift);
                            sprites.Fill(x, y, x + 1.0f, y + 1.0f, tint);
                        }
            }
        }
    }
}
