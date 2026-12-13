//Traduzido da reimplementação anterior em C# (ROM: o câmbio, $9182); mantido à mão.
#include "sim.h"

namespace vrsim
{

//entity_speed_acceleration_and_braking ($009182), lida na ROM. Troca de marcha:
//  - durante batida forte ou rodada (f8C + f6A != 0, $9300): acelerador em -51 e só a redução
//    automática;
//  - manual (C30F != 0), a não ser com o carro no estado 1 do box (C05C): botões do C973;
//  - automático: sobe acima de upshiftThreshold (com f04 != 0), desce abaixo de downshiftThreshold.
//No fim, f7E segue f74 com passo de no máximo 1024.
void Gearbox::ShiftGears(Car& e, RaceState& race, PhysicsTables& t)
{
    if ((int16_t)(e.CrashTicks + e.SpinTicks) != 0)
    {
        e.Throttle = -51;
        AutoDownshift(e, t);
    }
    else if (race.Player.ManualGearbox != 0 && race.Pit.Slots[e.PitSlot] != 1)
    {
        if ((race.Input.Shift & 0x02) != 0)
        {
            if (e.Gear < 6)
                Upshift(e, race, t, e.GearSpeed);
        }
        else if ((race.Input.Shift & 0x01) != 0 && e.Gear > 0)
        {
            e.Gear--;
            int v = (int)e.GearSpeed << 8;
            int16_t q = Fx::W(Fx::Divu(v, t.gearRatio[e.Gear]));
            e.GearSpeed = q;
            if (q > 0x4268)
            {
                e.GearSpeed = 0x4268;
                if (e.DownshiftTimer == 0)
                    e.DownshiftTimer = 10;
                e.Brake = 0xFF;
            }
        }
    }
    else
    {
        int16_t d2 = e.GearSpeed;
        if (e.Speed != 0 && d2 > t.upshiftThreshold[e.Gear])
            Upshift(e, race, t, d2);
        else
            AutoDownshift(e, t);  //$0092AE
    }

    int delta = (int16_t)(e.GearSpeed - e.SmoothedGearSpeed);
    delta = Fx::Clamp(delta, -0x400, 0x400);
    e.SmoothedGearSpeed = (int16_t)(e.SmoothedGearSpeed + delta);
}

//Subida de marcha ($91BE / $9274): f74 na escala da marcha nova. Com f74 em $1F40 ou mais
//(giro alto na marcha nova) e até a 4ª, a fumaça (f82 = 15) e o som $B4. A ROM pula com
//CMPI.W #$1F40,$74(A0) / BLT ($91D8, $9288).
void Gearbox::Upshift(Car& e, RaceState& race, PhysicsTables& t, int16_t d2)
{
    int v = Fx::Muls(d2, t.gearRatio[e.Gear]);
    e.GearSpeed = (int16_t)Fx::Lsr(v, 8);
    e.Gear++;
    if (e.GearSpeed >= 0x1F40 && e.Gear < 4 && e.WheelspinTimer == 0)
    {
        e.WheelspinTimer = 15;
        race.Sound.Request = 0xB4;
    }
}

//$0092AE: redução automática, abaixo de downshiftThreshold da marcha atual.
void Gearbox::AutoDownshift(Car& e, PhysicsTables& t)
{
    int16_t d2 = e.GearSpeed;
    int gear = e.Gear;
    if (d2 >= t.downshiftThreshold[gear])
        return;
    e.Gear--;
    int v = (int)d2 << 8;
    e.GearSpeed = Fx::W(Fx::Divs(v, t.gearRatio[gear - 1]));
    if (e.DownshiftTimer == 0)
        e.DownshiftTimer = 10;
}

} //namespace vrsim
