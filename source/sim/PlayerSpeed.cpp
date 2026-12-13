//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//speed_degrade_calc ($00859A)
void PlayerSpeed::SpinFrontWheels(Car& e)
{
    int d0 = e.Speed << 6;
    if (d0 < 0)
        d0 = 0;
    if ((uint32_t)d0 >= 0x1900)
    {
        d0 <<= 2;
        if ((uint32_t)d0 >= 0x7000)
            d0 = 0x7080;
    }
    e.WheelRotation = (int16_t)(e.WheelRotation - (int16_t)d0);
}

//entity_force_integration_and_speed_calc, entrada principal ($009312)
void PlayerSpeed::IntegrateForce(Car& e, RaceState& race, PhysicsTables& t)
{
    int d1 = e.GearSpeed;
    if (d1 < 0) d1 = 0;
    else if (d1 > 0x4268) d1 = 0x4268;
    d1 = (int16_t)d1 >> 7;

    std::vector<int>& drag = race.Player.ManualGearbox != 0 ? t.dragMT : t.dragAT;
    int d2 = drag[d1];

    int d3 = race.Player.Gears[e.Gear];
    d2 = (int)(Fx::Mulu(d2, d3) >> 5);

    d2 = Fx::Muls(d2, e.Throttle) >> 7;
    if (d2 <= 0 && d2 >= -512)
        d2 = -512;

    ApplySpeedMultipliers(e, race, t);
    d2 -= (int)e.EffectiveSpeed << 4;
    d2 -= Fx::Muls(e.Brake, 0x71C0) >> 7;
    if (d2 < 0)
        d2 += d2;

    e.Grip = 0x100;
    int minimum = (int16_t)(-race.Parameters.MinForce);
    if (d2 <= minimum)
    {
        //Desaceleração forte: força presa no mínimo; com o dobro do mínimo, a fumaça (f80 = 15) e
        //o som de derrapagem $B1 ($93B0).
        if (d2 <= minimum * 2 && (e.SkidTimer | e.CrashTicks) == 0 && e.Speed > 20)
        {
            e.SkidTimer = 15;
            race.Sound.Request = 0xB1;
        }
        d2 = minimum;
    }
    else
    {
        int maximum = (uint16_t)race.Parameters.MaxForce;
        if (d2 > maximum)
        {
            //Força acima do máximo: o grip cai na proporção do excesso (mínimo 0.5).
            int excess = (d2 - maximum) << 8;
            int16_t ratio = Fx::W(Fx::Divs(excess, maximum));
            e.Grip = (int16_t)(e.Grip - ratio);
            if (ratio > 0x80)
                e.Grip = 0x80;
            if (e.Gear == 0 && e.WheelspinTimer == 0)
            {
                e.WheelspinTimer = 15; //patinada em 1ª: fumaça e chiado $B4 ($93F0)
                race.Sound.Request = 0xB4;
            }
        }
    }

    d2 >>= 1;
    d2 = Fx::Muls(d2, e.Grip) >> 7;
    int16_t quarter = (int16_t)((int16_t)d2 >> 2);
    int16_t tilt = Fx::W(Fx::Divs(quarter, 400));
    e.SpeedDelta = tilt;
    e.DisplaySpeed = (int16_t)(e.DisplaySpeed + tilt);
    if (e.DisplaySpeed < 0)
        e.DisplaySpeed = 0;

    //Velocidade bruta = marcha x display x 596 / 4096 (cadeia de shifts em $942E).
    d3 = Fx::Muls(race.Player.Gears[e.Gear], e.DisplaySpeed);
    d3 <<= 2;
    d1 = d3;
    d3 <<= 2;
    d1 += d3;
    d3 <<= 2;
    d1 += d3;
    d3 <<= 3;
    d3 += d1;
    d3 = Fx::Lsr(d3, 12);
    if (d3 > 0x4268)
        d3 = 0x4268;
    e.GearSpeed = (int16_t)d3;
}

//speed_calc_multiplier_chain ($009458)
void PlayerSpeed::ApplySpeedMultipliers(Car& e, RaceState& race, PhysicsTables& t)
{
    int d0 = t.speed[race.Player.SpeedTableStart() + e.Speed];
    d0 = Fx::Muls(d0, race.Parameters.SpeedFactor) >> 8;
    e.EffectiveSpeed = (int16_t)d0;

    if (race.Player.Turbo != 0)
    {
        d0 = 16 + e.LimitColumn;
        d0 = Fx::Muls(d0, e.EffectiveSpeed) >> 4;
        e.EffectiveSpeed = (int16_t)d0;
    }

    int16_t v = e.EffectiveSpeed;
    if (e.DraftTicks > 4)
    {
        int16_t s = v;
        v = (int16_t)(v + v);
        v = (int16_t)(v + v);
        v = (int16_t)(v + s);
        v = (int16_t)(v + v);
        v = (int16_t)(v + s);
        v = (int16_t)(v >> 4); //11/16
    }
    else if (e.DraftTicks != 0 && e.DisplaySpeed > e.MaxSpeed)
    {
        v = (int16_t)(v + (int16_t)(v >> 1)); //1.5x
    }
    e.EffectiveSpeed = v;
    e.EffectiveSpeed = (int16_t)(e.EffectiveSpeed + SoftGroundDrag(e, race));

    if (race.Player.Sliding != 0)
    {
        int16_t half = (int16_t)(e.EffectiveSpeed >> 1);
        int16_t quarter = (int16_t)(half >> 1);
        e.EffectiveSpeed = (int16_t)(e.EffectiveSpeed + (int16_t)(half + quarter));
    }

    if (e.DragTicks > 0)
    {
        e.DragTicks--;
        e.EffectiveSpeed = (int16_t)(e.EffectiveSpeed + 0x738);
    }
}

//speed_modifier ($009B32)
int16_t PlayerSpeed::SoftGroundDrag(Car& e, RaceState& race)
{
    if (race.Player.SoftCorners == 0)
        return 0;
    int d0 = Fx::Muls(e.Speed, e.Speed);
    d0 = Fx::Lsr(d0, 4);
    if (race.Player.SoftCorners <= 2)
        return (int16_t)((uint16_t)d0 >> 1); //LSR.W só na word baixa
    return (int16_t)d0;
}

//entity_speed_clamp ($009B12)
void PlayerSpeed::ClampSpeed(Car& e)
{
    int16_t d0 = e.DisplaySpeed;
    if (e.DraftTicks == 0 && d0 > e.MaxSpeed)
        d0 = e.MaxSpeed;
    e.Speed = (int16_t)(Fx::Muls(d0, 0x48) >> 8);
}

//$00A1FC (a desmontagem chama de race_state_read; physics_lookup_accessor é a entrada $A200):
//f0A = limite de velocidade da tabela $88A218, linha C8CA + C30F (soma em byte: tipo x 2 +
//câmbio), coluna f8A.
void PlayerSpeed::UpdateSpeedLimit(Car& e, RaceState& race, PhysicsTables& t)
{
    int d0 = (uint16_t)race.Player.CarType2;
    d0 = (d0 & 0xFF00) | ((d0 + race.Player.ManualGearbox) & 0xFF);
    d0 = (int16_t)(d0 << 5);
    d0 = (int16_t)(d0 + (int16_t)(e.LimitColumn + e.LimitColumn));
    e.MaxSpeed = (int16_t)t.speedLimit[d0 >> 1];
}

//tilt_adjust ($00961E): na verdade o acelerador (+$0E, botão B) e o freio (+$10, botão A).
void PlayerSpeed::ThrottleAndBrake(Car& e, RaceState& race)
{
    if ((e.SpinTicks | e.CrashTicks) != 0)
        return;

    int step = 0x30;
    if (race.Steering.ThrottleLimit < e.GuidedTicks || (race.Input.Pad & 0x10) == 0)
        step = -step;
    e.Throttle = Fx::Clamp(e.Throttle + step, -51, 0xFF);

    step = 0x30;
    if ((race.Input.Pad & 0x40) == 0)
        step = -step;
    e.Brake = Fx::Clamp(e.Brake + step, 0, 0xFF);
}

} //namespace vrsim
