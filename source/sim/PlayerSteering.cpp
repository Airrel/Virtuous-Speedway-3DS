//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//steering_input_processing_and_velocity_update ($0094FA)
void PlayerSteering::ReadSteering(Car& e, RaceState& race)
{
    race.Input.PadPrevious = race.Input.PadCurrent;
    race.Input.PadCurrent = race.Input.Pad;

    int16_t before = race.Steering.Speed;
    int d1 = 0;
    if ((race.Input.PadCurrent & (1 << 2)) != 0) d1 = 1;  //esquerda
    if ((race.Input.PadCurrent & (1 << 3)) != 0) d1 -= 1; //direita
    //Direção analógica (port): sem o d-pad, o Circle Pad vale como esquerda/direita e dá o teto da
    //velocidade da direção (AnalogLimit, abaixo). Com AnalogSteering = 0, a rotina é a do original.
    int analog = 0;
    if ((race.Input.PadCurrent & 0x0C) == 0 && race.Input.Analog != 0)
    {
        analog = race.Input.Analog;
        d1 = analog > 0 ? 1 : -1;
    }

    if (d1 != race.Steering.LastDirection)
    {
        //Sentido novo: a velocidade da direção começa no valor da tabela.
        race.Steering.LastDirection = (int16_t)d1;
        int16_t v = SteeringAcceleration[d1 + 1];
        race.Steering.Speed = v;
        e.Steering = (int16_t)(v << 8);
    }
    else if (d1 == 0)
    {
        //Sem direção: volta ao centro 24 por tick.
        int index = race.Steering.Speed == 0 ? 0 : (race.Steering.Speed > 0 ? 1 : -1);
        race.Steering.Speed = (int16_t)(race.Steering.Speed - SteeringAcceleration[index + 1]);
    }
    else
    {
        race.Steering.LastDirection = (int16_t)d1;
        int16_t accel = SteeringAcceleration[d1 + 1];
        if (race.Player.CarType != 0 && (int16_t)(e.Drift ^ accel) >= 0)
        {
            accel = (int16_t)(accel >> 1);
            e.Drift = (int16_t)(e.Drift - (int16_t)(e.Drift >> 3));
        }
        race.Steering.Speed = (int16_t)(race.Steering.Speed + accel);
    }

    race.Steering.Speed = Fx::Clamp(race.Steering.Speed, -127, 127);
    if (analog != 0)
        AnalogLimit(race, before, analog);

    //Zona morta: |v| < 24 zera a RAM, mas a conta abaixo usa o valor de antes (D2).
    int16_t d2 = race.Steering.Speed;
    int abs = d2 < 0 ? -d2 : d2;
    if (abs < 24)
        race.Steering.Speed = 0;

    int newValue = ((int)d2 << 8) + e.Steering;
    newValue >>= 1;

    int16_t delta = (int16_t)(newValue - e.Steering);
    if (delta < 0)
        delta = (int16_t)(-delta);
    int accumulated = (int16_t)(delta >> 8) + e.SteeringActivity;
    e.SteeringActivity = Fx::Clamp(accumulated, 0, 200);

    int16_t final = (int16_t)newValue;
    int absFinal = final < 0 ? -final : final;
    if (absFinal < 24)
        final = 0;
    e.Steering = final;
}

//Port: o analógico inclinado em parte é um d-pad com teto. A velocidade da direção sobe 24 por tick
//como no d-pad, mas para em |analog|; acima dele (o analógico voltou um pouco) desce 24 por tick até
//ele, como o d-pad solto. No fim do curso (127) é igual ao d-pad.
void PlayerSteering::AnalogLimit(RaceState& race, int16_t before, int analog)
{
    int limit = analog < 0 ? -analog : analog;
    int v = race.Steering.Speed;
    int abs = v < 0 ? -v : v;
    if (abs <= limit || (v > 0) != (analog > 0))
        return;
    int previous = before < 0 ? -before : before;
    int capped = previous - SteeringAcceleration[2] > limit ? previous - SteeringAcceleration[2] : limit;
    race.Steering.Speed = (int16_t)(v > 0 ? capped : -capped);
}

//drift_physics_and_camera_offset_calc ($009688): direção -> rumo, e o fator de curva f76.
void PlayerSteering::TurnCar(Car& e, RaceState& race)
{
    int16_t d0 = (int16_t)(e.Steering >> 4);
    int d1 = (int16_t)(0x497 - e.DisplaySpeed);
    d1 = Fx::Muls(d0, d1);
    d1 = Fx::Divs(d1, 0x497);
    d0 = (int16_t)(d0 + Fx::W(d1));
    e.SteerAngle = d0;

    int r;
    if (e.Speed < 0x80)
    {
        int16_t saved = d0;
        int16_t angle = (int16_t)((int16_t)(e.Speed << 7) + ((int16_t)0x8000));
        int16_t s = Trig::Sine(angle);
        s = (int16_t)(s + 0x100);
        r = Fx::Muls(s, e.SteerAngle) >> 6;
        d0 = (int16_t)((int16_t)r + saved);
    }
    r = Fx::Muls(d0, e.Speed) >> 10;

    int16_t d2 = e.TurnFactor;
    int16_t d3 = e.SpeedDelta;
    if (d3 < 0)
    {
        d3 = (int16_t)(d3 + d3);
        d2 = (int16_t)(d2 - d3);
    }
    r = Fx::Muls(r, d2) >> 8;

    if (e.GuidedTicks > 0)
    {
        int16_t margin = (int16_t)(0x28 - e.GuidedTicks);
        r = Fx::Muls(r, margin) >> 5;
    }

    int16_t spin = (int16_t)r;
    int16_t half = (int16_t)(spin >> 1);
    int16_t total = (int16_t)(spin + half);
    if (race.Player.Sliding != 0)
        total = (int16_t)(total + half);
    e.Heading = (int16_t)(e.Heading + total);

    //Snap de volta ao rumo de referência da pista, depois de 4 ticks perto dele.
    int16_t diff = (int16_t)(e.Heading - e.TrackHeading);
    if (diff < 0)
        diff = (int16_t)(-diff);
    if (diff >= 0x222)
    {
        race.Steering.SnapCounter = 0;
    }
    else
    {
        race.Steering.SnapCounter++;
        if (race.Steering.SnapCounter >= 4)
        {
            int16_t correction = Fx::Clamp((int16_t)(e.TrackHeading - e.MoveHeading), -0x12, 0x12);
            e.Heading = (int16_t)(e.Heading + correction);
        }
    }

    //Fator de curva f76 (a análise chama de distância da câmera): base $188, menos um termo
    //de velocidade ao quadrado vezes a taxa de drift, mais o rastro, mais a inclinação.
    int16_t trail = (int16_t)(e.GroundHeight2 - e.GroundHeight1);
    int16_t rate = e.SteerAngle;
    if (rate < 0)
    {
        trail = (int16_t)(-trail);
        rate = (int16_t)(-rate);
    }
    trail = Fx::Clamp(trail, -50, 400);
    int16_t a = (int16_t)(trail << 4);
    int16_t b = a;
    a = (int16_t)(a + a);
    a = (int16_t)(a + a);
    a = (int16_t)(a + b);
    a = (int16_t)(a >> 8);

    int16_t v2 = (int16_t)(e.DisplaySpeed + e.DisplaySpeed);
    v2 = (int16_t)(v2 + v2);
    int16_t v3 = (int16_t)(v2 + v2);
    v3 = (int16_t)(v3 + v3);
    v2 = (int16_t)(v2 + v3);
    int quad = Fx::Muls(v2, v2);
    quad = (int16_t)(quad >> 16); //SWAP: a word baixa passa a ser a alta do produto
    quad = Fx::Muls(quad, rate) >> 13;
    int16_t term = (int16_t)((int16_t)quad >> 3);
    term = (int16_t)(term + (int16_t)(term >> 1));

    int16_t dist = (int16_t)(a + 0x188 - term);
    int16_t incl = (int16_t)(-e.SpeedDelta);
    incl = (int16_t)(incl << 4);
    incl = Fx::Clamp(incl, -16, 0x40);
    dist = (int16_t)(dist + incl);
    if (dist < 0x40)
        dist = 0x40;
    if (dist > race.Parameters.MaxTurnFactor)
        dist = race.Parameters.MaxTurnFactor;

    if (e.SteeringActivity > 0)
        e.SteeringActivity = (int16_t)(e.SteeringActivity - 8);
    if (e.SteeringActivity > 0x50)
    {
        e.TurnFactor = dist;
    }
    else
    {
        int16_t difference = (int16_t)(e.TurnFactor - dist);
        if (difference > 12)
            e.TurnFactor = (int16_t)(e.TurnFactor - 12);
        else
            e.TurnFactor = dist;
    }
}

} //namespace vrsim
