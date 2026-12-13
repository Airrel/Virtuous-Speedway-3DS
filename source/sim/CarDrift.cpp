//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//suspension_steering_damping ($009802): despacho por C8CC (tipo x 4) na tabela em $980C.
void CarDrift::ApplyLateralDrift(Car& e, RaceState& race)
{
    switch (race.Player.CarType4)
    {
        case 0: DriftFormula(e); break;          //$009818
        case 4: DriftStockCar(e, race); break;   //$0099AA
        default: DriftPrototype(e, race); break; //$00987E
    }
}

//$009818 (Formula): f94 += 1,5 x (f4C >> 7) enquanto |f4C| > $37; f96 = f94 / 2.
void CarDrift::DriftFormula(Car& e)
{
    if ((e.GuidedTicks | e.RicochetTicks) == 0)
    {
        int16_t d0 = e.Lean;
        if (d0 < 0)
            d0 = (int16_t)(-d0);
        if (d0 > 0x37)
        {
            d0 = (int16_t)(e.Lean >> 7);
            int16_t d1 = d0;
            d0 = (int16_t)(d0 >> 1);
            d0 = (int16_t)(d0 + d1);
            e.Drift = (int16_t)(e.Drift + d0);
            e.DriftHeading = (int16_t)(e.Drift >> 1);
            return;
        }
    }
    //decai 1/4 por tick
    int16_t before = e.Drift;
    e.Drift = (int16_t)(e.Drift - (int16_t)(before >> 2));
    e.DriftHeading = e.Drift;
    ClearSmallDrift(e, before, e.Drift);
}

//Fim comum dos três ($9862 / $998E / $9AEA): com o sinal de antes, se o valor novo ainda é do
//mesmo lado, não cresceu e é no máximo 15, zera f94.
void CarDrift::ClearSmallDrift(Car& e, int16_t d1, int16_t d0)
{
    if (d1 < 0)
    {
        d0 = (int16_t)(-d0);
        d1 = (int16_t)(-d1);
    }
    if (d1 < d0 || d0 < 0 || d0 > 15)
        return;
    e.Drift = 0;
}

//$00987E (Prototype): o grip cai com |direção| x freio; a deriva soma em f94 escalada por
//($200 - grip) e dividida por DriftDivisor; acima de SlideThreshold o carro "desliza" (C31B), f94 cresce mais
//devagar, o rumo f3C gira contra (f94 x DriftCounterSteer >> 8) e, passando de SpinThreshold, pede uma rodada.
void CarDrift::DriftPrototype(Car& e, RaceState& race)
{
    CarParameters& p = race.Parameters;
    int16_t d0 = race.Steering.Speed;
    if (d0 < 0)
        d0 = (int16_t)(-d0);
    d0 = (int16_t)((int16_t)Fx::Muls(d0, e.Brake) >> 8); //MULS, ASR.W #8 só na word
    int16_t d1 = (int16_t)(e.Grip - d0);
    if (d1 < 0x7F)
        d1 = 0x7F;
    e.Grip = d1;
    race.Player.Sliding = 0;
    if ((int16_t)(e.GuidedTicks + e.RicochetTicks) == 0 && Abs(e.Lean) > 0x37)
    {
        d1 = Abs(e.Drift);
        d0 = Fx::W(Fx::Divs(e.Lean, p.DriftDivisor));
        if (d1 <= p.SlideThreshold)
        {
            int16_t d2 = (int16_t)(0x200 - e.Grip);
            d0 = (int16_t)(Fx::Muls(d0, d2) >> 8);
            e.Drift = (int16_t)(e.Drift + d0);
            e.DriftHeading = (int16_t)(e.Drift >> 1);
            return;
        }
        race.Player.Sliding = 1;
        d0 = (int16_t)(d0 >> 2);
        d1 = (int16_t)(d0 >> 1);
        d0 = (int16_t)(d0 + d1);
        e.Drift = (int16_t)(e.Drift + d0);
        d0 = e.Drift;
        d1 = Abs(d0);
        e.DriftHeading = d0;
        e.Heading = (int16_t)(e.Heading - (int16_t)(Fx::Muls(d0, p.DriftCounterSteer) >> 8));
        if (d1 < p.SpinThreshold || (int16_t)(e.SpinTicks + e.CrashTicks) != 0)
            return;
        RequestSpin(e, race);
        race.Player.Sliding = 0;
        return;
    }
    DecayDrift(e, p.DriftDecay, 0x100, false);
}

//$0099AA (Stock Car): como o Prototype, mas o grip cai também com o acelerador acima de 200 km/h
//e fica em $40..$FF; f96 = 2 x f94; acima de SlideThreshold a deriva entra pela metade.
void CarDrift::DriftStockCar(Car& e, RaceState& race)
{
    CarParameters& p = race.Parameters;
    //D6/D7: o x dos dois registros da fumaça ($FF617A/$FF618E), gravados no fim por todos os
    //caminhos ($9B04); só a derrapagem abaixo os mexe, então gravar já aqui dá no mesmo.
    race.Effects.SmokeX = 0xB5;
    race.Effects.SmokeMirrorX = 0xB5;
    int16_t d0 = race.Steering.Speed;
    if (d0 < 0)
        d0 = (int16_t)(-d0);
    d0 = (int16_t)(Fx::Muls(d0, e.Brake) >> 7);
    int16_t d1 = 0;
    if (e.Speed > 0xC8 && (race.Input.Pad & 0x10) != 0)
    {
        d1 = (int16_t)(0xFF - e.Throttle);
        d1 = (int16_t)(d1 << 3);
    }
    d0 = (int16_t)(d0 + d1);
    d1 = (int16_t)(e.Grip - d0);
    if (d1 > 0xFF) d1 = 0xFF;
    if (d1 < 0x40) d1 = 0x40;
    e.Grip = d1;
    if ((int16_t)(e.GuidedTicks + e.RicochetTicks) == 0 && Abs(e.Lean) > 0x37)
    {
        d1 = Abs(e.Drift);
        int16_t d2 = (int16_t)(0x200 - e.Grip);
        int m = Fx::Muls(e.Lean, d2) >> 8;
        d0 = Fx::W(Fx::Divs(m, p.DriftDivisor));
        if (d1 > p.SlideThreshold)
            d0 = (int16_t)(d0 >> 1);
        e.Drift = (int16_t)(e.Drift + d0);
        d0 = e.Drift;
        e.DriftHeading = (int16_t)(d0 + d0);
        d1 = Abs(d0);
        if (d1 >= 0x100)
        {
            //$9A54: a fumaça se abre para o lado de fora da derrapagem
            int16_t side = (int16_t)(d0 < 0 ? 0x7F : -0x7F);
            race.Effects.SmokeX = (int16_t)(race.Effects.SmokeX + side);
            race.Effects.SmokeMirrorX = (int16_t)(race.Effects.SmokeMirrorX - side);
            if (e.SkidTimer < 0x0B)
                e.SkidTimer = (int16_t)(e.SkidTimer + 4);
        }
        e.Heading = (int16_t)(e.Heading - (int16_t)(Fx::Muls(d0, p.DriftCounterSteer) >> 8));
        if (d1 < p.SpinThreshold || (int16_t)(e.SpinTicks + e.CrashTicks) != 0)
            return;
        RequestSpin(e, race);
        return;
    }
    DecayDrift(e, p.DriftDecay, 0x200, true);
}

//Pedido de rodada ($993E / $9A98): bit $2000 com f94 negativo, $1000 com positivo; som $B2.
//effect_timer_mgmt ($A350) atende no tick seguinte.
void CarDrift::RequestSpin(Car& e, RaceState& race)
{
    int16_t bit = e.Drift < 0 ? (int16_t)0x2000 : (int16_t)0x1000;
    race.Sound.Request = 0xB2;
    e.Flags = (int16_t)(e.Flags | bit);
}

//Decaimento dos tipos 1 e 2 ($9950 / $9AA6): tira f94 x DriftDecay >> 8, com |f94| tratado como no
//mínimo 'piso'; se cruzar o zero, zera. Stock Car: f96 = 1,5 x f94; Prototype: f96 = f94.
void CarDrift::DecayDrift(Car& e, int16_t c0F4, int16_t ground, bool stock)
{
    int16_t d0 = e.Drift;
    if (d0 >= 0)
    {
        if (d0 <= ground)
            d0 = ground;
    }
    else if (d0 >= (int16_t)(-ground))
    {
        d0 = (int16_t)(-ground);
    }
    int16_t d1 = d0;
    d0 = (int16_t)(Fx::Muls(d0, c0F4) >> 8);
    e.Drift = (int16_t)(e.Drift - d0);
    if ((int16_t)(d0 ^ e.Drift) < 0)
        e.Drift = 0;
    d0 = e.Drift;
    e.DriftHeading = stock ? (int16_t)((int16_t)(d0 >> 1) + d0) : d0;
    ClearSmallDrift(e, d1, d0);
}

int16_t CarDrift::Abs(int16_t v)
{
    return v < 0 ? (int16_t)(-v) : v;
}

//$0070AA (lida na ROM): inclinação e deslocamentos de desenho, e a deriva f4C do próximo tick.
//  f3E rolagem = tabela $93A02C pela altura do canto 1 menos a do 0 (largura);
//  f3A arfagem = tabela $93A42C pela altura do canto 2 menos a do 0 (comprimento);
//  DrawRoll = rolagem pela direção x velocidade + CrashRoll (batida); CrashDrawPitch = CrashPitch (giro da batida);
//  f46 = f4C + (CrashYaw da batida, ou f94 x 8 + f6E da rodada);
//  f4C = -(f8E >> 8) x f04 >> 5.
void CarDrift::UpdateTilt(Car& e, PhysicsTables& t)
{
    e.GroundRoll = ApplyTilt(t.sideTilt, (int16_t)(e.GroundHeight2 - e.GroundHeight1));
    e.GroundPitch = ApplyTilt(t.frontTilt, (int16_t)(e.GroundHeight3 - e.GroundHeight1));

    int16_t d0 = (int16_t)(-e.Steering);
    int m = Fx::Muls(d0, e.Speed) >> 15;
    e.DrawRoll = (int16_t)((int16_t)m + e.CrashRoll);
    e.CrashDrawPitch = e.CrashPitch;
    d0 = e.CrashYaw;
    if (d0 == 0)
    {
        d0 = (int16_t)(e.Drift << 3);
        d0 = (int16_t)(d0 + e.SpinHeading);
    }
    e.BodyYaw = (int16_t)(d0 + e.Lean);
    d0 = (int16_t)(e.Steering >> 8);
    d0 = (int16_t)(-d0);
    e.Lean = (int16_t)(Fx::Muls(d0, e.Speed) >> 5);
}

//ADD.W D0,D0 / BMI: índice = diferença x 2 & $3FF (em bytes); negativa, pela simetria.
int16_t CarDrift::ApplyTilt(std::vector<int>& table, int16_t diff)
{
    int16_t d0 = (int16_t)(diff + diff);
    if (d0 < 0)
    {
        d0 = (int16_t)(-d0);
        return (int16_t)(-table[(d0 & 0x3FF) >> 1]);
    }
    return (int16_t)table[(d0 & 0x3FF) >> 1];
}

} //namespace vrsim
