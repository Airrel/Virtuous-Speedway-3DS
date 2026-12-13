//A linha do trace da simulação, no mesmo formato dos traces gravados no BizHawk e do SimTest em C# da reimplementação
//anterior (para comparar byte a byte). Usada pelo autoteste no 3DS/emulador (source/main.cpp) e pelo SimTest no PC
//(ferramenta do autor, fora do pacote público).
#pragma once
#include <string>
#include "sim.h"

namespace vrsim
{
    //Um tick: as globais e os campos de cada carro como offset=valor (offsets da entidade em $FF9000 +
    //$100 x n); camera: também as globais do diretor do replay e o registro CAMERA. Sem o fim de linha.
    std::string TraceLine(int k, RaceState& race, bool camera = false);

    //Bytes em hexa maiúsculo, sem separador (o BitConverter.ToString(...).Replace("-", "") do C#).
    std::string HexBytes(const std::vector<uint8_t>& b, int start, int count);
}
