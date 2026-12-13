//Conferência dos dados convertidos (Docs/03_Data.md): carrega cada modelo (.vrm), textura (.t3x) e som
//(.vrs) listados no romfs, um de cada vez, e calcula um FNV-1a do que ficou na memória linear. Com `report`, grava
//uma linha por arquivo, para comparar com o mesmo hash calculado sobre build/romfs no PC.
#pragma once
#include <cstdio>
#include <3ds.h>

namespace vrdebug
{
    struct DataCheckResult
    {
        int models = 0, textures = 0, sounds = 0, failures = 0;
        u64 modelBytes = 0, textureBytes = 0, soundBytes = 0;
        u64 ticks = 0;   //tempo total de carga (relógio do sistema)
    };

    DataCheckResult CheckData(FILE* report);
}
