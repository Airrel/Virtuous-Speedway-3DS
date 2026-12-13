//Traduzido da reimplementação anterior em C# (ROM: os efeitos do carro, $8548 / $7C4E / $9B54); mantido à mão.
#include "sim.h"

namespace vrsim
{

//timer_decrement_multi ($008548), lida na ROM: oito timers, cada um decrementa se for > 0.
void CarEffects::TickTimers(Car& e)
{
    if (e.GrassLeftTimer > 0) e.GrassLeftTimer--;
    if (e.GrassRightTimer > 0) e.GrassRightTimer--;
    if (e.SparksTimer > 0) e.SparksTimer--;
    if (e.SkidTimer > 0) e.SkidTimer--;
    if (e.WheelspinTimer > 0) e.WheelspinTimer--;
    if (e.DownshiftTimer > 0) e.DownshiftTimer--;
    if (e.DirtLeftTimer > 0) e.DirtLeftTimer--;
    if (e.DirtRightTimer > 0) e.DirtRightTimer--;
}

//$007C4E: grama e terra das rodas traseiras. Com o carro andando, cada temporizador zerado arma
//com 15 se o canto dele está na superfície: +$58 (canto 2, traseiro esquerdo) e +$59 (canto 3,
//traseiro direito); bit 3 = tipo 3 (grama), bit 4 = tipo 8 (terra). Cada disparo toca $D2 se
//não houver outro som no tick.
void CarEffects::ArmSprayTimers(Car& e, RaceState& race)
{
    if (e.Speed == 0)
        return;
    if (e.GrassLeftTimer == 0 && (e.CornerSurfaces[2] & 0x08) != 0)
    {
        e.GrassLeftTimer = 15;
        SpraySound(race);
    }
    if (e.GrassRightTimer == 0 && (e.CornerSurfaces[3] & 0x08) != 0)
    {
        e.GrassRightTimer = 15;
        SpraySound(race);
    }
    if (e.DirtLeftTimer == 0 && (e.CornerSurfaces[2] & 0x10) != 0)
    {
        e.DirtLeftTimer = 15;
        SpraySound(race);
    }
    if (e.DirtRightTimer == 0 && (e.CornerSurfaces[3] & 0x10) != 0)
    {
        e.DirtRightTimer = 15;
        SpraySound(race);
    }
}

void CarEffects::SpraySound(RaceState& race)
{
    if (race.Sound.Request == 0)
        race.Sound.Request = 0xD2;
}

//$009B54: os quadros dos efeitos. Fumaça, faíscas e escapamento começam desligados a cada tick;
//sem o carro de fora à vista (FF6114: flag do PLAYER_CAR, 0 com o carro escondido; aqui o registro
//do tick anterior, como no original, que roda antes do $2984) ou no cockpit (C048 = 0), nada
//aparece. Abaixo de $14 de velocidade, nem grama nem terra.
void CarEffects::UpdateFrames(Car& e, RaceState& race)
{
    race.Effects.Smoke = -1;
    race.Effects.Exhaust = -1;
    race.Effects.Sparks = -1;
    if (race.Scene.Hidden || race.Camera.RequestedView == 0)
    {
        race.Effects.GrassLeft = -1;
        race.Effects.GrassRight = -1;
        race.Effects.DirtLeft = -1;
        race.Effects.DirtRight = -1;
        return;
    }
    //fumaça: 8 quadros enquanto f80 (freada/derrapagem) ou f82 (patinada) está acima de 7
    int16_t d1 = e.SkidTimer;
    if (d1 > 7 || (d1 = e.WheelspinTimer) > 7)
        race.Effects.Smoke = (int16_t)(15 - d1);
    //escapamento: 10 quadros pela redução (f84 = 10..1)
    int16_t d0 = e.DownshiftTimer;
    if (d0 != 0 && d0 <= 10)
        race.Effects.Exhaust = (int16_t)(10 - d0);
    //grama e terra: o quadro gira 0..3 por tick; devagar (até $78), os quadros 4..7
    if (e.Speed > 0x14)
    {
        race.Effects.GrassLeft = Spray(race.Effects.GrassLeft, e.GrassLeftTimer, e.Speed);
        race.Effects.GrassRight = Spray(race.Effects.GrassRight, e.GrassRightTimer, e.Speed);
        race.Effects.DirtLeft = Spray(race.Effects.DirtLeft, e.DirtLeftTimer, e.Speed);
        race.Effects.DirtRight = Spray(race.Effects.DirtRight, e.DirtRightTimer, e.Speed);
    }
    else
    {
        race.Effects.GrassLeft = -1;
        race.Effects.GrassRight = -1;
        race.Effects.DirtLeft = -1;
        race.Effects.DirtRight = -1;
    }
    //faíscas: f86 = 15 no quique ($A434); fBE = 1 quando ele foi rápido
    if (e.FastBounce == 0)
    {
        if (e.SparksTimer > 7)
            race.Effects.Sparks = SparksSlow[15 - e.SparksTimer];
    }
    else if (e.FastBounce == 1)
    {
        if (e.SparksTimer > 0)
            race.Effects.Sparks = SparksFast[15 - e.SparksTimer];
    }
}

//addq #1 / andi #3 sobre o quadro anterior (o -1 vira 0), +4 devagar; temporizador zerado desliga.
int16_t CarEffects::Spray(int16_t frame, int16_t timer, int16_t speed)
{
    if (timer == 0)
        return -1;
    frame = (int16_t)((frame + 1) & 3);
    if (speed <= 0x78)
        frame = (int16_t)(frame + 4);
    return frame;
}

} //namespace vrsim
