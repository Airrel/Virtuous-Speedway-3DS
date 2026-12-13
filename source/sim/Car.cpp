//Traduzido da reimplementação anterior em C# (ROM: o registro do carro, $9000 + n x $100); mantido à mão.
#include "sim.h"

namespace vrsim
{

Car Car::Copy()
{
return *this; //o vector já copia os arrays
}

} //namespace vrsim
