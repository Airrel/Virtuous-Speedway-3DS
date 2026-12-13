//Traduzido da reimplementação anterior em C# (ROM: a caixa de som e o motor, $20D6 / $232E); mantido à mão.
#include "sim.h"

namespace vrsim
{

//Largada ($4C42): o motor começa (C8A5, se C80B bit 0 estiver limpo) e $21EE põe os níveis.
void SoundMailbox::InitSound(RaceState& race)
{
    race.Sound.Mailbox = EngineStart[race.Player.CarType];
    race.Sound.EngineLevel = 0x0A;
    race.Sound.EngineLevel2 = (uint8_t)(race.Player.CarType != 0 ? 0x10 : 0x0F);
    race.Sound.EngineFrequency = EngineIdle;
}

//Um quadro do laço da corrida: devolve o comando mandado ao driver (0 = nenhum). frame = fase do
//tick na RaceScene (0 = o quadro do tick, antes dele; o original roda o jogo na fase 2, depois do
//envio de C822, e manda C8A4 e C8A5 nos dois quadros seguintes).
uint8_t SoundMailbox::SoundFrame(RaceState& race, int frame)
{
    uint8_t sent = 0;
    if (frame == 0)
    {
        //$212E
        if (race.Sound.PriorityMailbox != 0)
        {
            sent = race.Sound.PriorityMailbox;
            race.Sound.PriorityMailbox = 0;
            race.Sound.Request = 0;
            race.Sound.Mailbox = 0;
            race.Sound.LastSfx = 0;
            race.Sound.LastMusic = 0;
        }
    }
    else if (frame == 1)
    {
        //$20D6: com a corrida terminada (C30E bit 5) os efeitos não saem
        if ((race.Rules.Flags & 0x20) == 0 && race.Sound.Request != 0)
        {
            sent = race.Sound.Request;
            race.Sound.LastSfx = sent;
            race.Sound.Request = 0;
        }
    }
    else
    {
        //$210A
        if (race.Sound.Mailbox != 0)
        {
            sent = race.Sound.Mailbox;
            race.Sound.Mailbox = 0;
        }
    }
    return sent;
}

//$00232E, a cada quadro: frequência do motor do jogador (o campo de frequência de um canal de
//efeito do driver, $8790 -> $8760) pela velocidade bruta f74, com a fórmula de cada carro, média
//com o valor anterior, mínimo $1A5E e teto por carro; parado no mesmo valor, sorteia 0..15 a menos
//(o zumbido do limitador). Com fE5 bit 4 o som do motor troca de variante (C823).
void SoundMailbox::EngineFrame(Car& e, RaceState& race)
{
    if ((e.SurfaceFlags & 0x10) != 0)
    {
        if (race.Sound.EngineVariant != 1)
        {
            race.Sound.EngineVariant = 1;
            race.Sound.Mailbox = EngineSurface[race.Player.CarType];
        }
    }
    else if (race.Sound.EngineVariant != 0)
    {
        race.Sound.EngineVariant = 0;
        race.Sound.Mailbox = 0xAB;
    }

    int d0 = (uint16_t)e.GearSpeed;
    int d1, top;
    if (race.Player.CarType == 0)
    {
        //$23DC, Formula
        d0 >>= 4; d1 = d0; d0 >>= 1; d1 += d0; d0 >>= 1; d1 += d0; d0 >>= 2; d1 += d0;
        top = 0x21D0;
    }
    else if (race.Player.CarType == 2)
    {
        //$2426, Prototype
        d0 >>= 4; d1 = d0; d0 >>= 1; d1 += d0; d0 >>= 1; d1 += d0;
        top = 0x21A0;
    }
    else
    {
        //$2396, Stock Car
        d0 >>= 5; d1 = d0; d0 >>= 2; d1 += d0; d0 >>= 1; d1 += d0;
        top = 0x1E00;
    }
    d1 = (uint16_t)(d1 + EngineIdle);
    d1 = ((uint16_t)(d1 + (uint16_t)race.Sound.EngineFrequency)) >> 1;
    if (d1 > top)
        d1 = top;
    else if (d1 <= EngineIdle)
    {
        race.Sound.EngineFrequency = EngineIdle;
        return;
    }
    if (d1 == (uint16_t)race.Sound.EngineFrequency)
        d1 -= Random(race) & 0x0F;
    race.Sound.EngineFrequency = (int16_t)d1;
}

//$00496E: gerador do jogo. Semente $EF00 (0 vira $2A6D365A); x 41; devolve a soma das duas
//metades de 16 bits, e a semente nova é (soma << 16) | metade baixa.
int SoundMailbox::Random(RaceState& race)
{
    uint32_t s = race.Seed != 0 ? race.Seed : 0x2A6D365A;
    uint32_t m = s * 41;
    uint16_t lo = (uint16_t)m;
    uint16_t sum = (uint16_t)(lo + (uint16_t)(m >> 16));
    race.Seed = (uint32_t)sum << 16 | lo;
    return sum;
}

//tire_squeal_check ($0085C4), passo 3 do pipeline normal: com o drift |f94| acima de $20 o chiado
//começa ($BD; C8A2 conta 32 ticks e então esquece o último efeito mandado, para o chiado poder
//recomeçar); com |f94| <= $10 e o chiado tocando (último efeito mandado = $BD), ele para ($C8).
//O $BD é um efeito de duração fixa (SLIP2, ~1,3 s), não um loop: depois dos 32 ticks o $C8 já
//não sai, e é o fim do próprio som que o encerra.
void SoundMailbox::TireSqueal(Car& e, RaceState& race)
{
    if (race.Sound.SquealTimer != 0)
    {
        race.Sound.SquealTimer--;
        if (race.Sound.SquealTimer == 0)
            race.Sound.LastSfx = 0;
    }
    int d0 = e.Drift < 0 ? -e.Drift : e.Drift;
    if (d0 > 0x10)
    {
        if (d0 <= 0x20 || race.Sound.LastSfx == 0xBD)
            return;
        race.Sound.Request = 0xBD;
        race.Sound.SquealTimer = 0x20;
        return;
    }
    if (race.Sound.LastSfx == 0xBD)
        race.Sound.Request = 0xC8;
}

} //namespace vrsim
