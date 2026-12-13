//Texturas convertidas pelo tools/convert_textures.py (.t3x do tex3ds, formatos em Docs/03_Data.md).
#pragma once
#include <citro3d.h>

namespace vrassets
{
    //Lê um .t3x (romfs:/...) para a textura, em memória linear (vram = false) ou na VRAM. Filtro nearest
    //(pixels nítidos, como no original) e clamp; quem repete (céu, fundos) troca o wrap depois.
    bool LoadTexture(const char* path, C3D_Tex& tex, bool vram = false);
}
