//Traduzido da reimplementação anterior em C# (ROM: seno e cosseno, $8F52 / $8F4E); mantido à mão.
#include "sim.h"

namespace vrsim
{

void Trig::Init(std::vector<int>& sine)
{
    table = sine;
}

//$008F52
int16_t Trig::Sine(int angle)
{
    int a = (uint16_t)angle;
    int i = a >> 6;
    switch (a >> 14)
    {
        case 0: return (int16_t)table[i];
        case 1: return (int16_t)table[512 - i];
        case 2: return (int16_t)(-table[i - 512]);
        default: return (int16_t)(-table[1024 - i]);
    }
}

//$008F4E: soma $4000 e cai no seno.
int16_t Trig::Cosine(int angle)
{
    return Sine(angle + 0x4000);
}

} //namespace vrsim
