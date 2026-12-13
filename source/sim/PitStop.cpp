//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//$003C7E: cria a equipe (4 objetos em $FF66DC) na posição do box da pista, com o quadro 0.
void PitStop::CreateCrew(RaceState& race)
{
    int b = (race.Track * 6) / 2; //C8A0 + C89E = pista x 6 bytes
    int o = race.Player.CarType * 8;
    for (int i = 0; i < 4; i++)
    {
        race.Pit.CrewActive[i] = true;
        race.Pit.CrewX[i] = (int16_t)(CrewBase[b] + CrewOffset[o + i * 2]);
        race.Pit.CrewY[i] = CrewBase[b + 1];
        race.Pit.CrewZ[i] = (int16_t)(CrewBase[b + 2] - CrewOffset[o + i * 2 + 1]);
    }
}

void PitStop::RemoveCrew(RaceState& race)
{
    for (int i = 0; i < 4; i++)
        race.Pit.CrewActive[i] = false;
    race.Pit.CrewFrame = -1;
}

//$00A034: na contagem, o quadro dos mecânicos anda com o contador fB0 (x 0,2333, até 27).
void PitStop::CrewProgress(Car& e, RaceState& race)
{
    int d0 = (uint16_t)e.PitTicks;
    e.PitTicks++;
    d0 = (int)(((uint32_t)(d0 & 0xFFFF) * 0x3BBB) >> 16);
    if (d0 > 0x1B)
        d0 = 0x1B;
    race.Pit.CrewFrame = (int16_t)d0;
}

//$003CC4: com a equipe animando (C026 >= 0), as rodas do carro somem enquanto os pneus são
//trocados (quadros 7..18) e o barulho do box ($BA, PITWORK) sai nos quadros 4 e 22. No cockpit
//(C04C) só as duas da frente são mexidas; no Formula, as 4. (Os ponteiros dos quadros de cada
//mecânico, $895B7E + C026 x 16, ficam para a apresentação.)
void PitStop::CrewAnimate(RaceState& race)
{
    int d1 = race.Pit.CrewFrame;
    if (d1 < 0)
        return;
    if (d1 >= 7 && d1 < 0x13)
    {
        race.Pit.Wheels &= 0x0C;
        if (race.Camera.CockpitMounted == 0)
        {
            race.Pit.Wheels &= 0x0B;
            if (race.Player.CarType == 0)
                race.Pit.Wheels &= 0x07;
        }
        return;
    }
    if (d1 == 4)
        race.Sound.Request = 0xBA;
    if (d1 == 0x16)
        race.Sound.Request = 0xBA;
    race.Pit.Wheels |= 0x03;
    if (race.Camera.CockpitMounted == 0)
        race.Pit.Wheels |= 0x0C;
}

//$00A8F8: o motor com o carro parado. Andando, f74 sai da velocidade e da marcha, como no
//pipeline normal; parado, f74 segue o acelerador (f0E x 64, +$400 / -$300 por tick, até $3E80),
//o que faz o motor subir na contagem e no box.
void PitStop::EngineWhileStopped(Car& e, RaceState& race)
{
    int d0;
    if (e.Speed != 0)
    {
        d0 = (int16_t)(e.DisplaySpeed * race.Player.Gears[e.Gear]);
        d0 = (uint16_t)(d0 * 0x254) >> 12;
        if ((int16_t)d0 > 0x4268)
            d0 = 0x4268;
        if ((int16_t)d0 < 0)
            d0 = 0;
        e.GearSpeed = (int16_t)d0;
        return;
    }
    d0 = (int16_t)((int16_t)(e.Throttle << 6) - e.GearSpeed);
    if (d0 > 0x400)
        d0 = 0x400;
    if (d0 < -0x300)
        d0 = -0x300;
    d0 += e.GearSpeed;
    if (d0 > 0x3E80)
        d0 = 0x3E80;
    if (d0 < 0)
        d0 = 0;
    e.SmoothedGearSpeed = (int16_t)d0;
    e.GearSpeed = (int16_t)d0;
}

//$00AC3E, nas variantes da largada, do carro preso e normal: o tempo de vida da equipe depois do
//pit stop (C8AE) e a entrada no box: polígono tipo $0D, corrida não acabada, vaga livre, pit
//stops sobrando (fAC, 3 na largada) e sem contramão. Gasta um pit stop, ocupa a vaga, cala o
//próximo jingle de checkpoint (f02 bit 9), passa à variante do box e toca "Pit In" ($90).
void PitStop::PitEntry(Car& e, RaceState& race)
{
    if (race.Pit.CrewTimer != 0)
    {
        race.Pit.CrewTimer--;
        if (race.Pit.CrewTimer == 0)
            RemoveCrew(race);
    }
    if ((race.Player.CenterSurface & 0x3F) != 0x0D)
        return;
    if ((race.Rules.Flags & 0x21) != 0)
        return;
    int box = e.PitSlot;
    if (race.Pit.Slots[box] != 0 || e.PitStopsLeft <= 0 || race.Pipeline.ReverseReturn != 0)
        return;
    race.Rules.PhaseTicks = 0;
    e.PitStopsLeft--;
    race.Pit.Slots[box] = 1;
    e.Flags |= 0x0200;
    race.Pipeline.Current = race.Pipeline.PitStop;
    race.Sound.Mailbox = 0x90;
    race.Rules.Flags |= 0x02;
}

//Variante $005B6E (C08E): o pit stop. A máquina do box ($A8E0) controla o carro; o resto é o
//pipeline sem direção do jogador, sem voltas, sem tempo extra e sem o fim do tempo ($6BEA: o
//relógio para com C30E bit 1).
void PitStop::PitVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);                //$00B77C
    CrashRecovery::GrassSpin(e, t);                     //$00A350
    CrashRecovery::TickRicochet(e, race);               //$008170
    CrashRecovery::TickHardCrash(e, race, t);           //$0080CC
    CarEffects::TickTimers(e);                          //$008548
    PlayerSpeed::ThrottleAndBrake(e, race);             //$00961E
    GroundFollow::CollideWithoutSearch(e, race, track); //$007816
    CrashRecovery::UpdateSegmentOffset(e);              //$00764E
    CarDrift::UpdateTilt(e, t);                         //$0070AA
    UpdateBox(e, race, t);                             //$00A8E0
    CarEffects::UpdateFrames(e, race);                  //$009B54
    Gearbox::ShiftGears(e, race, t);                    //$009182
    CarDrift::ApplyLateralDrift(e, race);               //$009802
    track.UpdateReference(e);                          //$00714A
    RaceRanking::Update(race);                          //$009CCE
    OpponentDriver::UpdateDrawDetail(race);             //$0086FE
    CameraDirector::ScrollSky(e, race);                 //$009040
    CarContact::ResolveContacts(e, race, track);        //$00ACD4
    CameraDirector::WriteCameraRecords(e, race);        //$002984
    RaceRules::LapHud(e, race, t);                      //$0031A6
    CrewAnimate(race);                                 //$003CC4
    race.Rules.DisplayPosition = race.Rules.Position; //$5BD6
    RaceEndNoTimeOver(race);           //JMP $006BEA
}

//$006BEA: o fim de $6C08 sem a checagem do tempo esgotado.
void PitStop::RaceEndNoTimeOver(RaceState& race)
{
    uint8_t d0 = (uint8_t)(race.Rules.Flags & 0x21);
    if (d0 == 0)
        return;
    race.Rules.Flags = (uint8_t)(race.Rules.Flags & ~0x10);
    if ((d0 & 0x20) != 0)
        race.Pipeline.Current = race.Pipeline.End;
}

//$00A8E0: o estado da vaga (C05C[fAE], tabela $A8D0): 1 entrando, 2 parado, 3 saindo.
void PitStop::UpdateBox(Car& e, RaceState& race, PhysicsTables& t)
{
    switch (race.Pit.Slots[e.PitSlot])
    {
        case 1: BoxApproach(e, race, t); break;
        case 2: BoxStop(e, race, t); break;
        case 3: BoxRelease(e, race); break;
    }
}

//$00ACC0: o letreiro do pit stop pisca (C8AB bit 2 apagado = aceso).
void PitStop::PitSignBlink(RaceState& race)
{
    race.Hud.PitSign = (uint8_t)((race.Rules.PhaseTicks & 0x04) != 0 ? 0 : 1);
}

//$00A972: entrando no box. O carro vai sozinho até a vaga ($A868), pela distância em z: perto, o
//alvo é a vaga e a velocidade 32; mais longe, o alvo recua e se afasta para o lado ($A8C8) e a
//velocidade cresce com a distância (até 200). Direção para o alvo por $A7A0 (até $140 por
//tick), velocidade aproximada em até +$2F/-$50 por tick. Na vaga (menos de 2 em z), o carro
//para, alinhado, e a vaga passa a "parado" com 120 ticks.
void PitStop::BoxApproach(Car& e, RaceState& race, PhysicsTables& t)
{
    PitSignBlink(race);
    if (race.Rules.ExtraTimeMessage == 0)
        race.Rules.ExtraTimeMessage--;
    race.Pit.CrewFrame = 0;
    CreateCrew(race);
    int box = e.PitSlot;
    int16_t d5 = BoxSideOffset[race.Track];
    int slot = (race.Track * 4 + box) * 2;
    int16_t d1 = BoxSlot[slot];
    int16_t d2 = BoxSlot[slot + 1];
    int d4 = (int16_t)(d2 - e.Z);
    if (d4 < 2)
    {
        e.X = d1;
        e.Z = d2;
        e.Heading = 0;
        e.MoveHeading = 0;
        e.Steering = 0;
        e.SteerAngle = 0;
        e.DisplaySpeed = 0;
        e.Speed = 0;
        e.Gear = 0;
        e.GuidedTicks = 0;
        e.DragTicks = 0;
        e.CrashTicks = 0;
        //+$B8: não usado aqui
        race.Pipeline.VariantTicks = 0;
        race.Pit.Slots[box] = 2;
        e.PitTicks = 0x78;
        race.Rules.ExtraTimeMessage = 0;
        PlayerSpeed::IntegrateForce(e, race, t); //JMP $009312
        return;
    }
    int16_t targetX, targetZ, speed;
    if (d4 <= 0x80)
    {
        targetX = d1;
        targetZ = d2;
        speed = 0x20;
    }
    else if (d4 <= 0x180)
    {
        targetX = d1;
        targetZ = (int16_t)(d2 - 0x40);
        int s = d4 >> 4;
        speed = (int16_t)(s * 3 + 8);
    }
    else if (d4 <= 0x400)
    {
        targetX = (int16_t)(d1 + d5);
        targetZ = (int16_t)(d2 - 0x80);
        speed = (int16_t)((d4 >> 4) * 2 + 0x20);
    }
    else
    {
        targetX = (int16_t)(d1 + d5);
        targetZ = (int16_t)(d2 - 0x80);
        int s = (d4 >> 4) + 0x64;
        speed = (int16_t)(s > 0xC8 ? 0xC8 : s);
    }
    int16_t angle = CrashRecovery::AngleBetween(e.Z, (int16_t)(-e.X), targetZ, (int16_t)(-targetX), t);
    int d0 = (int16_t)(angle - e.Heading);
    if (d0 > 0x140) d0 = 0x140;
    if (d0 < -0x140) d0 = -0x140;
    e.Heading = (int16_t)(e.Heading + d0);
    int h = e.Heading < 0 ? -e.Heading : e.Heading;
    if (h < 0x100)
        e.Heading = 0;
    e.Steering = (int16_t)d0;
    e.SteerAngle = (int16_t)d0;
    e.BodyYaw = (int16_t)(-(d0 * 2));
    e.MoveHeading = (int16_t)(e.MoveHeading + ((int16_t)(angle - e.MoveHeading) >> 2));
    //km/h -> unidades de f06: x 1000 x 256 / 3600 / 20
    int v = (int)(int16_t)speed * 0x3E8 << 8;
    int16_t q = (int16_t)(v / 0xE10);
    int16_t target = (int16_t)(q / 0x14);
    d0 = (int16_t)(target - e.DisplaySpeed);
    if (d0 > 0x2F) d0 = 0x2F;
    if (d0 < -0x50) d0 = -0x50;
    e.DisplaySpeed = (int16_t)(e.DisplaySpeed + d0);
    PlayerSpeed::ClampSpeed(e);                    //$009B12
    d0 = e.Speed << 5;
    if ((int16_t)d0 > 0x11F8) d0 = 0x11F8;
    if ((int16_t)d0 < 0) d0 = 0;
    e.WheelRotation = (int16_t)(e.WheelRotation - d0);
    int16_t dir = (int16_t)(-e.MoveHeading);
    int16_t sp = e.DisplaySpeed;
    e.X = (int16_t)(e.X + (int16_t)(Fx::Muls(Trig::Sine(dir), sp) >> 12)); //$006FDE
    e.Z = (int16_t)(e.Z + (int16_t)(Fx::Muls(Trig::Cosine(dir), sp) >> 12));
    PlayerSpeed::IntegrateForce(e, race, t);      //JMP $009312
}

//$00AB88: parado na vaga. Os mecânicos andam com o tempo (C026 = (120 - fB0) x 0,2333); no
//quadro 20 os pneus novos entram (f8A = 0 e o limite de velocidade é refeito, $A1FC). Com fB0 em
//0, o letreiro apaga e a vaga passa a "saindo". O motor segue o acelerador ($A8F8).
void PitStop::BoxStop(Car& e, RaceState& race, PhysicsTables& t)
{
    PitSignBlink(race);
    int d0 = (uint16_t)(0x78 - e.PitTicks);
    race.Pit.CrewFrame = (int16_t)(((uint32_t)d0 * 0x3BBB) >> 16);
    if (race.Pit.CrewFrame == 0x14)
    {
        e.LimitColumn = 0;
        PlayerSpeed::UpdateSpeedLimit(e, race, t);  //$00A1FC
    }
    e.PitTicks--;
    if (e.PitTicks == 0)
    {
        race.Hud.PitSign = 0;
        race.Pit.Slots[e.PitSlot] = 3;
    }
    EngineWhileStopped(e, race);         //JMP $00A8F8
}

//$00ABCE: saindo. Espera enquanto uma vaga anterior está "entrando" (1) ou uma posterior está
//no estado 4; senão libera ($AC08): tempo extra (f02 bit 14, mensagem), vaga livre, a equipe
//some em 60 ticks, variante normal, relógio de volta e "Pit Out" ($91).
void PitStop::BoxRelease(Car& e, RaceState& race)
{
    int box = e.PitSlot;
    for (int i = 0; i < box; i++)
        if (race.Pit.Slots[i] == 1)
        {
            EngineWhileStopped(e, race);
            return;
        }
    for (int i = box + 1; i < 4; i++)
        if (race.Pit.Slots[i] == 4)
        {
            EngineWhileStopped(e, race);
            return;
        }
    e.Flags |= 0x4000;
    race.Rules.ExtraTimeMessage = 0x50;
    race.Pit.Slots[box] = 0;
    race.Pit.CrewTimer = 0x3C;
    race.Pipeline.Current = race.Pipeline.Normal;
    race.Rules.Flags = (uint8_t)(race.Rules.Flags & ~0x02);
    race.Sound.Mailbox = 0x91;
}

} //namespace vrsim
