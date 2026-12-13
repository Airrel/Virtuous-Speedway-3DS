//Leitura das tabelas da física (Physics.bin, gerado por tools/pack_tables.py).
#pragma once
#include "sim.h"

namespace vrsim
{
    //Preenche t com as tabelas do arquivo; false se o arquivo não for um Physics.bin válido.
    bool LoadTables(const std::vector<uint8_t>& bin, PhysicsTables& t);
}
