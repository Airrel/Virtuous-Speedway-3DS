#include "TextureFile.h"
#include <tex3ds.h>
#include <cstdio>

namespace vrassets
{
    bool LoadTexture(const char* path, C3D_Tex& tex, bool vram)
    {
        FILE* f = std::fopen(path, "rb");
        if (!f)
            return false;
        Tex3DS_Texture t3x = Tex3DS_TextureImportStdio(f, &tex, nullptr, vram);
        std::fclose(f);
        if (!t3x)
            return false;
        Tex3DS_TextureFree(t3x);   //só os metadados das subtexturas; a textura fica
        C3D_TexSetFilter(&tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        return true;
    }
}
