//Traduzido da reimplementação anterior em C# (ROM: vácuo, zebra e batida, $9E6E / $A434 / $ACD4); mantido à mão.
#include "sim.h"

namespace vrsim
{

//$009E6E: o vácuo. Colado no carro da frente (+$A4: desvio lateral até $30 e |dx| + |dz| até $70),
//+$A8 = 12; senão desconta 1 por tick. Com +$A8 > 4 o atrito cai para 11/16 ($9312).
void CarContact::Slipstream(Car& e, RaceState& race)
{
    if (e.DraftTicks != 0)
        e.DraftTicks--;
    if (len(race.Cars) <= 1)
        return;
    Car& a = race.Cars[e.CarAhead & 15];
    if (OpponentDriver::Abs16(a.LateralOffset - e.LateralOffset) > 0x30)
        return;
    if ((int16_t)(OpponentDriver::Abs16(a.X - e.X) + OpponentDriver::Abs16(a.Z - e.Z)) > 0x70)
        return;
    e.DraftTicks = 12;
}

//ai_opponent_select ($00A434), que é do jogador: acima de $59 sobre o polígono do tipo 4 (a zebra),
//o som $B7 (BOUNDING), no máximo a cada 15 ticks (+$86). Não no Stock Car (C8C8 = 1). É a única
//rotina que liga as faíscas (+$86 só é gravado aqui; conferido na ROM).
void CarContact::CurbBounce(Car& e, RaceState& race)
{
    if (race.Player.CarType == 1 || e.Speed < 0x59 || race.Player.CenterSurface != 4 || e.SparksTimer != 0)
        return;
    e.SparksTimer = 15;
    race.Sound.Request = 0xB7;
    e.FastBounce = (int16_t)(e.Speed >= 0xC8 ? 1 : 0);
}

//$00ACD4: a batida do jogador com os vizinhos na pista (o da frente, +$A4, e o de trás, +$A6; os
//oponentes não batem entre si). Não roda durante a rodada, a volta à pista nem a batida forte.
//No contato, o som $B8. Com velocidades parecidas (diferença de f04 até C8CE), só o jogador é
//empurrado ($AED8). Senão a soma de f06 se divide: 3/4 para o mais rápido, 3/8 para o outro (até
//$4DC); se o jogador vem bem mais rápido (acima de C8D0), só o outro roda e o jogador fica com a
//sua f06; se não, os dois rodam (o lado pelo canto encostado) com o som $B2.
void CarContact::ResolveContacts(Car& e, RaceState& race, TrackCollision& track)
{
    cs::RefArray<Car>& cars = race.Cars;
    if (len(cars) <= 1)
        return;
    if (e.SpinTicks != 0 || race.Pipeline.VariantTicks > 0 || e.CrashTicks != 0)
        return;
    e.ContactCorners = 0;
    Car* a1p = &cars[e.CarAhead & 15];
    if (!Touching(e, *a1p, race, track))
    {
        a1p = &cars[e.CarBehind & 15];
        if (!Touching(e, *a1p, race, track))
            return;
    }
    Car& a1 = *a1p;
    race.Sound.Request = 0xB8;
    if (OpponentDriver::Abs16(e.Speed - a1.Speed) <= race.Parameters.ContactPushSpeed)
    {
        ContactPush(e);
        return;
    }
    int16_t sum = (int16_t)(e.DisplaySpeed + a1.DisplaySpeed);
    int16_t quarter = (int16_t)(sum >> 2);
    int16_t d2 = (int16_t)((sum >> 1) + quarter);
    int16_t d1 = (int16_t)((quarter >> 1) + quarter);
    if (d1 > 0x4DC) d1 = 0x4DC;
    if (d2 > 0x4DC) d2 = 0x4DC;
    if (a1.DisplaySpeed > e.DisplaySpeed)
    {
        int16_t s = d1; d1 = d2; d2 = s;
    }
    a1.DisplaySpeed = d2;
    if ((int16_t)(e.Speed - a1.Speed) > race.Parameters.ContactSpinSpeed)
    {
        a1.Flags |= 0x1000;
        e.Flags |= 0x0800;             //o bit $800 não é lido no 68000
        return;
    }
    e.DisplaySpeed = d1;
    if ((e.ContactCorners & 5) != 0)
    {
        e.Flags |= 0x1000;
        a1.Flags |= 0x2000;
    }
    else
    {
        e.Flags |= 0x2000;
        a1.Flags |= 0x1000;
    }
    race.Sound.Request = 0xB2;
}

//$00ADC4: perto o bastante (altura < $200, |dx| e |dz| < $40) e algum canto dentro da caixa.
bool CarContact::Touching(Car& a0, Car& a1, RaceState& race, TrackCollision& track)
{
    a1.ContactCorners = 0;
    if (OpponentDriver::Abs16(a1.Height - a0.Height) >= 0x200)
        return false;
    if (OpponentDriver::Abs16(a1.X - a0.X) >= 0x40 || OpponentDriver::Abs16(a1.Z - a0.Z) >= 0x40)
        return false;
    return HitTest(a0, a1, race, track) != 0;
}

int CarContact::HitTest(Car& a0, Car& a1, RaceState& race, TrackCollision& track)
{
    std::vector<int16_t>& box = race.Collision.HitBox;
    int index = (((int16_t)(a1.Heading - a0.MoveHeading) >> 5) + 0x800) & 0x7FE;
    int16_t d3 = (int16_t)(a0.X - a1.X), d4 = (int16_t)(a0.Z - a1.Z);
    for (int k = 0; k < 4; k++)
    {
        int16_t d6 = (int16_t)(track.Corner(k * 0x800 + index) + d3);
        int16_t d7 = (int16_t)(track.Corner(k * 0x800 + index + 1) + d4);
        if (d6 >= box[0] && d6 <= box[2] && d7 >= box[3] && d7 <= box[1])
            a0.ContactCorners |= (int16_t)(1 << k);
    }
    index = (((int16_t)(a0.Heading - a1.Heading) >> 5) + 0x800) & 0x7FE;
    d3 = (int16_t)(a1.X - a0.X);
    d4 = (int16_t)(a1.Z - a0.Z);
    int code = -1;                        //-1: na tabela; 0..2: nos bytes do código
    for (int k = 0; k < 4; k++)
    {
        int8_t cx, cz;
        if (code < 0)
        {
            cx = track.Corner(k * 0x800 + index);
            cz = track.Corner(k * 0x800 + index + 1);
        }
        else
        {
            cx = OpponentDriver::CodeBytes[code * 2];
            cz = OpponentDriver::CodeBytes[code * 2 + 1];
        }
        int16_t d6 = (int16_t)(cx + d3), d7 = (int16_t)(cz + d4);
        if (d6 >= box[4] && d6 <= box[5] && d7 >= box[6] && d7 <= box[7])
        {
            a1.ContactCorners |= (int16_t)(1 << k);
            code = 0;                     //a2 = $AE06 + $800
        }
        else if (code >= 0)
            code++;
    }
    return a0.ContactCorners & 0xFF;
}

//$00AED8: o empurrão leve, 24 na diagonal por canto encostado (bits 0..3 de +$88).
void CarContact::ContactPush(Car& e)
{
    int d0 = e.ContactCorners;
    const int16_t d1 = 24;
    if ((d0 & 1) != 0) { e.X += d1; e.Z -= d1; }
    if ((d0 & 2) != 0) { e.X -= d1; e.Z -= d1; }
    if ((d0 & 4) != 0) { e.X += d1; e.Z += d1; }
    if ((d0 & 8) != 0) { e.X -= d1; e.Z += d1; }
}

} //namespace vrsim
