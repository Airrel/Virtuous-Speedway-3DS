//Traduzido da reimplementação anterior em C# (ROM: aritmética do 68000); mantido à mão.
#include "sim.h"

namespace vrsim
{

//MULS.W: word baixa x word baixa, com sinal, resultado em 32 bits.
int Fx::Muls(int a, int b)
{
    return (int16_t)a * (int16_t)b;
}

//MULU.W: word baixa x word baixa, sem sinal, resultado em 32 bits (sem sinal).
uint32_t Fx::Mulu(int a, int b)
{
    return (uint32_t)(uint16_t)a * (uint32_t)(uint16_t)b;
}

//DIVS.W <divisor>,Dn: dividendo de 32 bits, quociente na word baixa (arredonda para zero) e
//resto na alta. Estouro: o destino fica como estava. Divisão por zero: o 68000 gera exceção;
//aqui o destino fica como estava (o jogo nunca divide por zero nos trechos portados).
int Fx::Divs(int dividend, int divisor)
{
    int16_t d = (int16_t)divisor;
    if (d == 0)
        return dividend;
    int q = dividend / d;
    if (q < INT16_MIN || q > INT16_MAX)
        return dividend;
    int r = dividend % d;
    return (int)(((uint32_t)(uint16_t)r << 16) | (uint16_t)q);
}

//DIVU.W: dividendo de 32 bits sem sinal, divisor word sem sinal.
int Fx::Divu(int dividend, int divisor)
{
    uint16_t d = (uint16_t)divisor;
    if (d == 0)
        return dividend;
    uint32_t u = (uint32_t)dividend;
    uint32_t q = u / d;
    if (q > UINT16_MAX)
        return dividend;
    uint32_t r = u % d;
    return (int)((r << 16) | q);
}

//Word baixa de um registrador de 32 bits, com sinal (o que um MOVE.W Dn,<ea> grava).
int16_t Fx::W(int reg)
{
    return (int16_t)reg;
}

//LSR.L: shift lógico (sem sinal) de 32 bits.
int Fx::Lsr(int variable, int n)
{
    return (int)((uint32_t)variable >> n);
}

int16_t Fx::Clamp(int variable, int minimum, int maximum)
{
    if (variable < minimum)
        return (int16_t)minimum;
    if (variable > maximum)
        return (int16_t)maximum;
    return (int16_t)variable;
}

} //namespace vrsim
