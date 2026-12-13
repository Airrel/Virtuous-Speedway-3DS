//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

void ReplayTape::Clear()
{
    Count = 0;
    Read = 0;
}

//$4D3A: um byte por tick da corrida, até $EF00. O C971 e o C973 do pad, antes das variantes (a do
//fim e a da volta à pista os trocam dentro do tick).
void InstantReplay::RecordInput(RaceState& race, ReplayTape& tape)
{
    if (tape.Count >= ReplayTape::Capacity)
        return;
    tape.Analog[tape.Count] = race.Input.Analog;
    tape.Pad[tape.Count++] = (uint8_t)((race.Input.Pad & 0x5C) | (race.Input.Shift & 3));
}

//No fim da corrida: os tempos que o $D0F6 copia de volta ($EEE0 -> C200, $EEFC -> C254).
void InstantReplay::SaveReplayLaps(RaceState& race, ReplayTape& tape)
{
    for (int i = 0; i < len(tape.LapTimes) && i < len(race.Laps.Times); i++)
        tape.LapTimes[i] = race.Laps.Times[i];
    tape.Best = race.Laps.Best;
}

//$00D0F6, no fim da preparação da corrida ($4BB0, antes da primeira passada dos oponentes): os
//tempos gravados nas 5 linhas do HUD ($B43C), a melhor volta em vermelho (fonte 1; C960 guarda a
//linha), as câmeras de TV ($6C46), uma passada do diretor e os valores das câmeras livre e de
//perseguição.
void InstantReplay::Init(Car& e, RaceState& race, PhysicsTables& t, ReplayTape& tape)
{
    race.Screen.FadeWait = 3;
    for (int i = 0; i < len(tape.LapTimes) && i < len(race.Laps.Times); i++)
        race.Laps.Times[i] = tape.LapTimes[i];
    race.Laps.Best = tape.Best;
    race.Camera.Height = 0xC0;
    race.Camera.Distance = 0x540;
    for (int i = 0; i < 5; i++)
        HudList::LapRowDigits(race, i);
    int row = 0;
    while (row < 4 && race.Laps.Times[row] != race.Laps.Best)
        row++;
    race.Hud.BestRowHighlight = HudList::HudLapRow + row;
    race.Hud.Sprites[race.Hud.BestRowHighlight * HudList::HudRecordBytes + 1] = 1;
    tape.Read = 0;
    DirectCamera(e, race, t);
    race.Camera.Pitch = 0xC0;
    race.Replay.FreePitch = 0x7D0;
    race.Replay.FreeHeight = 0x600;
    race.Replay.FreeDistance = 0x3000;
    race.Replay.ChasePitch = 0;
    race.Replay.ChaseHeight = 0xC0;
    race.Replay.ChaseDistance = 0x540;
}

//$0016A2: o contador de quadros (C964, long) que o pisca do replay lê no byte de baixo.
void InstantReplay::CountFrame(RaceState& race)
{
    race.Hud.Blink++;
}

//Um tick do laço do replay ($885618, as 3 fases): o diretor ($88BE, fase 0); o ponteiro e a marcha
//($B02C, $B632, fase 1); a velocidade e a colocação ($B504, $B522), C8AA, o byte gravado
//(C970 = $FFFF0000 e depois C971/C973), o HUD do replay ($B5CA), as entidades ($593C) e os fades.
//O START (pause) e a saída pelo pause ficam em RaceScene.cpp.
void InstantReplay::Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, ReplayTape& tape)
{
    DirectCamera(e, race, t);     //$0088BE
    HudList::HudFrame(e, race, t); //$B02C, $B632, $B504, $B522 (sem os relógios no replay)
    e.OnPitLine = (e.SurfaceFlags & 6) != 0;
    RaceRules::CountTick(race);                   //$5692: C8AA
    uint8_t pad = tape.Read < tape.Count ? tape.Pad[tape.Read] : (uint8_t)0;
    race.Input.Analog = tape.Read < tape.Count ? tape.Analog[tape.Read] : (int8_t)0;
    tape.Read++;
    race.Input.Pad = (uint8_t)(pad & 0x5C);
    race.Input.Buttons = 0;
    race.Input.Shift = (uint8_t)(pad & 3);
    UpdateHud(e, race);                  //$00B5CA
    OpponentDriver::Tick(race, t, track); //$58C8/$5908/$593C
    int16_t v = race.Pipeline.Current;
    if (v == race.Pipeline.Start)
        StartVariant(e, race, t, track);         //$00617A
    else if (v == race.Pipeline.Held)
        HeldVariant(e, race, t, track);          //$0060D4
    else if (v == race.Pipeline.TimeOver)
    {
        //$005DE0, a mesma da corrida (não acontece no replay: o relógio não corre)
        RaceRules::TimeOverVariant(e, race, t, track);
        CameraDirector::WriteCameraRecords(e, race);
        CameraDirector::ScrollSky(e, race);
        SceneryAnimation::Tick(e, race, t);
        CameraDirector::EndOrbit(race);
    }
    else if (v == race.Pipeline.End)
        FinishVariant(e, race, t, track);        //$006292
    else if (v == race.Pipeline.PitStop)
        PitVariant(e, race, t, track);           //$005F9A
    else if (v == race.Pipeline.StoppedReturn)
    {
        e.DisplaySpeed = 0;                        //$006008
        e.GearSpeed = 0;
        ReturnVariant(e, race, t, track);
    }
    else if (v == race.Pipeline.Crash)
        ReturnVariant(e, race, t, track);        //$006014
    else
        NormalVariant(e, race, t, track);        //$005EEA
    HudList::HudSync(race);
    DemoDirector::FadeOut(race); //$00B6DA
    DemoDirector::FadeIn(race);  //$00B684
}

//$005EEA: o pipeline normal ($5AB6) no replay.
void InstantReplay::NormalVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    SoundMailbox::TireSqueal(e, race);             //$0085C4
    PlayerSpeed::SpinFrontWheels(e);               //$00859A
    CrashRecovery::GrassSpin(e, t);                //$00A350
    CrashRecovery::TickRicochet(e, race);          //$008170
    CrashRecovery::TickHardCrash(e, race, t);      //$0080CC
    CarEffects::TickTimers(e);                     //$008548
    PlayerSteering::ReadSteering(e, race);         //$0094FA
    PlayerSpeed::IntegrateForce(e, race, t);       //$009312
    PlayerSpeed::ClampSpeed(e);                    //$009B12
    Gearbox::ShiftGears(e, race, t);               //$009182
    PlayerSpeed::ThrottleAndBrake(e, race);        //$00961E
    PlayerSteering::TurnCar(e, race);              //$009688
    CarDrift::ApplyLateralDrift(e, race);          //$009802
    CrashRecovery::CheckOffTrack(e, race, track);  //$007E7A
    GroundFollow::Move(e, race, t, track);         //$006F98
    CrashRecovery::ReactToWall(e, race, t, track); //$007CD8
    CarContact::CurbBounce(e, race);               //$00A434
    CarDrift::UpdateTilt(e, t);                    //$0070AA
    Tail(e, race, t, track);                      //$005F40..
}

//$005F40 (normal) e $00607A (volta à pista): a cauda, a da corrida ($5B10) sem o tempo extra
//($81D8) e o HUD das voltas, com os desenhos do replay e JMP $6C08.
void InstantReplay::Tail(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    //$7F04: não portada
    CarContact::Slipstream(e, race);             //$009E6E
    CarEffects::ArmSprayTimers(e, race);         //$007C4E
    track.UpdateReference(e);                   //$00714A
    CrashRecovery::UpdateSegmentOffset(e);       //$00764E
    RaceRules::LapCheck(e, race);                //$007F50
    RaceRanking::Update(race);                   //$009CCE
    PitStop::PitEntry(e, race);                  //$00AC3E
    CarEffects::UpdateFrames(e, race);           //$009B54
    OpponentsDetail(race);                      //$0086C8
    CarContact::ResolveContacts(e, race, track); //$00ACD4
    RaceRules::Countdown(e, race);               //$009EC0
    Draw(e, race, t);                           //$3126, $3160, $7624, $734E, $36DE, $37B6, $3F86, $9064
    race.Rules.DisplayPosition = race.Rules.Position;
    RaceRules::RaceEnd(race);                     //JMP $006C08
}

//$006008 (parado: f06/f74 zerados no despacho) e $006014: a volta à pista ($5BEC) no replay.
void InstantReplay::ReturnVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    CrashRecovery::NeutralizeInput(race);     //$0049EE
    PlayerSpeed::SpinFrontWheels(e);          //$00859A
    CrashRecovery::GrassSpin(e, t);           //$00A350
    CrashRecovery::TickRicochet(e, race);     //$008170
    CrashRecovery::TickHardCrash(e, race, t); //$0080CC
    CarEffects::TickTimers(e);                //$008548
    PlayerSteering::ReadSteering(e, race);    //$0094FA
    if (race.Pipeline.ReturnMode != 4)
        PlayerSpeed::IntegrateForce(e, race, t);        //$009312
    PlayerSpeed::ClampSpeed(e);                         //$009B12
    Gearbox::ShiftGears(e, race, t);                    //$009182
    CarDrift::ApplyLateralDrift(e, race);               //$009802
    CrashRecovery::StepTowardSegment(e);                //$007084
    CarDrift::UpdateTilt(e, t);                         //$0070AA
    GroundFollow::CollideWithoutSearch(e, race, track); //$007816
    race.Pipeline.VariantTicks--;
    if (race.Pipeline.VariantTicks <= 0)
    {
        race.Pipeline.VariantTicks = 0;
        e.GearSpeed = 0;
        race.Pipeline.Current = race.Pipeline.Normal;
    }
    Tail(e, race, t, track);
}

//$005F9A: o pit stop ($5B6E) no replay, terminando em $6C08 (a corrida usa $6BEA).
void InstantReplay::PitVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CrashRecovery::GrassSpin(e, t);                     //$00A350
    CrashRecovery::TickRicochet(e, race);               //$008170
    CrashRecovery::TickHardCrash(e, race, t);           //$0080CC
    CarEffects::TickTimers(e);                          //$008548
    PlayerSpeed::ThrottleAndBrake(e, race);             //$00961E
    GroundFollow::CollideWithoutSearch(e, race, track); //$007816
    CrashRecovery::UpdateSegmentOffset(e);              //$00764E
    CarDrift::UpdateTilt(e, t);                         //$0070AA
    PitStop::UpdateBox(e, race, t);                     //$00A8E0
    CarEffects::UpdateFrames(e, race);                  //$009B54
    Gearbox::ShiftGears(e, race, t);                    //$009182
    CarDrift::ApplyLateralDrift(e, race);               //$009802
    track.UpdateReference(e);                          //$00714A
    RaceRanking::Update(race);                          //$009CCE
    OpponentsDetail(race);                             //$0086C8
    CarContact::ResolveContacts(e, race, track);        //$00ACD4
    Draw(e, race, t, true);                            //desenhos, $3CC4 (a equipe) e $9064
    race.Rules.DisplayPosition = race.Rules.Position;
    RaceRules::RaceEnd(race);                     //JMP $006C08
}

//$0060D4: o carro preso na contagem ($5C5A) no replay.
void InstantReplay::HeldVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    PlayerSpeed::SpinFrontWheels(e);               //$00859A
    CrashRecovery::GrassSpin(e, t);                //$00A350
    CrashRecovery::TickRicochet(e, race);          //$008170
    CrashRecovery::TickHardCrash(e, race, t);      //$0080CC
    CarEffects::TickTimers(e);                     //$008548
    CarDrift::ApplyLateralDrift(e, race);          //$009802
    CrashRecovery::CheckOffTrack(e, race, track);  //$007E7A
    GroundFollow::Move(e, race, t, track);         //$006F98
    CrashRecovery::ReactToWall(e, race, t, track); //$007CD8
    CarContact::CurbBounce(e, race);               //$00A434
    CarDrift::UpdateTilt(e, t);                    //$0070AA
    //$7F04: não portada
    CarContact::Slipstream(e, race);        //$009E6E
    CarEffects::ArmSprayTimers(e, race);    //$007C4E
    track.UpdateReference(e);              //$00714A
    CrashRecovery::UpdateSegmentOffset(e);  //$00764E
    RaceRules::LapCheck(e, race);           //$007F50
    RaceRanking::Update(race);              //$009CCE
    PitStop::PitEntry(e, race);             //$00AC3E
    OpponentsDetail(race);                 //$0086C8
    RaceRules::Countdown(e, race);          //$009EC0
    PlayerSpeed::ThrottleAndBrake(e, race); //$00961E
    PitStop::EngineWhileStopped(e, race);   //$00A8F8
    if ((race.Rules.Flags & 0x10) != 0)
        race.Pipeline.Current = race.Pipeline.Normal;
    Draw(e, race, t, race.Track == 0); //desenhos, $3CC4 só em Big Forest e $9064
    race.Rules.DisplayPosition = race.Rules.Position;
}

//$00617A: o primeiro segundo ($5D08) no replay (o caminho de 2 jogadores, C80E bit 0, não é portado).
void InstantReplay::StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    race.Rules.Starting = 1;
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    CrashRecovery::TickHardCrash(e, race, t);      //$0080CC
    CarEffects::TickTimers(e);                     //$008548
    CarDrift::ApplyLateralDrift(e, race);          //$009802
    CrashRecovery::CheckOffTrack(e, race, track);  //$007E7A
    GroundFollow::Move(e, race, t, track);         //$006F98
    CrashRecovery::ReactToWall(e, race, t, track); //$007CD8
    CarDrift::UpdateTilt(e, t);                    //$0070AA
    track.UpdateReference(e);                     //$00714A
    CrashRecovery::UpdateSegmentOffset(e);         //$00764E
    RaceRules::LapCheck(e, race);                  //$007F50
    RaceRanking::Update(race);                     //$009CCE
    PitStop::PitEntry(e, race);                    //$00AC3E
    CarEffects::UpdateFrames(e, race);             //$009B54
    OpponentsDetail(race);                        //$0086C8
    Draw(e, race, t);                             //desenhos e $9064
    race.Rules.DisplayPosition = race.Rules.Position;
    if (race.Track == 0)
        PitStop::CreateCrew(race);              //$6240[C8A0]: a equipe do box ($3C7E)
    else
        RaceRules::StartLights(race);             //as luzes ($3D5A)
    if (race.Rules.PhaseTicks == 0x14)
    {
        race.Rules.Starting = 0;
        race.Pipeline.Current = race.Pipeline.Held;
        race.Rules.Countdown = 4;
        if (race.Track != 0)
            race.Rules.Countdown = 0x20;
    }
}

//$006292: as voltas acabaram ($5E38) no replay: o fim é $442E, sem a câmera do fim.
void InstantReplay::FinishVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    race.Input.Pad = 0x10;
    race.Input.Analog = 0;
    race.Input.Buttons = 0;
    race.Input.Shift = 0x10;
    e.GuidedTicks = 2;
    PlayerSpeed::SpinFrontWheels(e);               //$00859A
    CrashRecovery::GrassSpin(e, t);                //$00A350
    CrashRecovery::TickRicochet(e, race);          //$008170
    CrashRecovery::TickHardCrash(e, race, t);      //$0080CC
    CarEffects::TickTimers(e);                     //$008548
    PlayerSteering::ReadSteering(e, race);         //$0094FA
    PlayerSpeed::IntegrateForce(e, race, t);       //$009312
    PlayerSpeed::ClampSpeed(e);                    //$009B12
    Gearbox::ShiftGears(e, race, t);               //$009182
    PlayerSpeed::ThrottleAndBrake(e, race);        //$00961E
    PlayerSteering::TurnCar(e, race);              //$009688
    CarDrift::ApplyLateralDrift(e, race);          //$009802
    CrashRecovery::CheckOffTrack(e, race, track);  //$007E7A
    GroundFollow::Move(e, race, t, track);         //$006F98
    CrashRecovery::ReactToWall(e, race, t, track); //$007CD8
    CarContact::CurbBounce(e, race);               //$00A434
    CarDrift::UpdateTilt(e, t);                    //$0070AA
    //$7F04: não portada
    CarEffects::ArmSprayTimers(e, race);         //$007C4E
    track.UpdateReference(e);                   //$00714A
    CrashRecovery::UpdateSegmentOffset(e);       //$00764E
    RaceRules::LapCheck(e, race);                //$007F50
    RaceRanking::Update(race);                   //$009CCE
    CarEffects::UpdateFrames(e, race);           //$009B54
    OpponentsDetail(race);                      //$0086C8
    CarContact::ResolveContacts(e, race, track); //$00ACD4
    EndSequence(race);                          //$00442E
    Draw(e, race, t);                           //desenhos e JMP $9064
}

//Os desenhos das variantes do replay: a câmera da demo ($3126) com a de TV por cima ($3160), o
//cenário ($37B6), a equipe do box ($3CC4, no pit e na contagem) e o céu ($7624 e $9064).
//$7624/$734E/$36DE/$3F86: desenho.
void InstantReplay::Draw(Car& e, RaceState& race, PhysicsTables& t, bool crew)
{
    if (race.Replay.View == ReplayRace)
    {
        race.Scene.CameraX = 0;
        CameraDirector::WriteCameraRecords(e, race);      //$002984, as vistas da corrida (DirectCamera)
    }
    else
        DemoDirector::WriteCamera(e, race); //$003126
    WriteTvCamera(race);                   //$003160
    SceneryAnimation::Tick(e, race, t);     //$0037B6
    if (crew)
        PitStop::CrewAnimate(race); //$003CC4
    ScrollSky(e, race);            //$007624 e $009064
}

//$003160: o registro CAMERA ($FF6100). Flag 1 = presa ao carro (a de $3126); com C0BA != 0, flag
//2 = posição absoluta (C0BA, C0BC, C0BE) e os ângulos C0C0..C0C4 >> 3 (hle.c: x e z << 12, y << 8,
//os ângulos direto na matriz de vista). FF60CE = 112 + C0C6.
void InstantReplay::WriteTvCamera(RaceState& race)
{
    SceneRecord& c = race.Scene;
    c.Focus = race.Screen.Focus;
    race.Screen.Horizon = (int16_t)(112 + race.Replay.Zoom);
    c.Fixed = race.Replay.FixedX != 0;
    if (!c.Fixed)
        return;
    c.FixedX = race.Replay.FixedX;
    c.FixedY = race.Replay.FixedY;
    c.FixedZ = race.Replay.FixedZ;
    c.CameraAX = (int16_t)(race.Replay.FixedPitch >> 3);
    c.CameraAY = (int16_t)(race.Replay.FixedHeading >> 3);
    c.CameraAZ = (int16_t)(race.Replay.FixedRoll >> 3);
}

//$007624 (o rumo do céu em +$CC: na câmera de TV, -C0C2; senão o da demo, (C0CA + C0B0) x 8 + rumo)
//e $009064: com C313 bit 3 (câmera livre ou de TV marcada) o céu some (FF8000 = 0); senão a rolagem
//é +$CC >> 6 e C882 (a linha do céu, da arfagem do registro CAMERA) é guardado. A linha do céu
//não é desenhada (RaceView.cpp só rola o céu na horizontal).
void InstantReplay::ScrollSky(Car& e, RaceState& race)
{
    int16_t heading;
    if (race.Replay.FixedX != 0)
        heading = (int16_t)-race.Replay.FixedHeading;
    else
        heading = (int16_t)((int16_t)((race.Camera.Heading + race.Demo.CameraHeading) << 3) + e.Heading + e.DriftHeading);
    if ((race.Replay.Director & 8) != 0)
    {
        race.Screen.Sky = 0;
        return;
    }
    race.Screen.SkyScroll = (int16_t)(heading >> 6);
    int d0 = race.Scene.CameraAX >> 8;
    if (d0 < -8) d0 = -8;
    if (d0 > 16) d0 = 16;
    race.Screen.SkyLine = (int16_t)(d0 - 8);
    race.Screen.Sky = ((int16_t)0xFEC0);
}

//$0086C8: o detalhe dos oponentes ($86FE) medido da câmera de TV (C0BA, C0BE) quando há uma; os
//limites do escondido e do longe são $FA0 e $800 (câmera livre, C313 bit 0: $800 e $400).
void InstantReplay::OpponentsDetail(RaceState& race)
{
    if (len(race.Cars) <= 1)
        return;
    Car& p = race.Cars[0];
    int16_t x = p.X, z = p.Z;
    if (race.Replay.FixedX != 0)
    {
        x = race.Replay.FixedX;
        z = race.Replay.FixedZ;
    }
    int hidden = 0xFA0, far = 0x800;
    if ((race.Replay.Director & 1) != 0)
    {
        hidden = 0x800;
        far = 0x400;
    }
    for (int i = 1; i < len(race.Cars); i++)
    {
        Car& c = race.Cars[i];
        c.DrawDetail = 0;
        int dx = (int16_t)(c.X - x); if (dx < 0) dx = -dx;
        if (dx > hidden) continue;
        int dz = (int16_t)(c.Z - z); if (dz < 0) dz = -dz;
        if (dz > hidden) continue;
        c.DrawDetail = 3;
        if (dx > far || dz > far) continue;
        c.DrawDetail = 2;
        if (dx > 0x1C0 || dz > 0x1C0) continue;
        c.DrawDetail = ((int16_t)0x8002);
        if (dx > 0x140 || dz > 0x140) continue;
        c.DrawDetail = ((int16_t)0x8001);
    }
}

//$00B5CA: o HUD do replay. Volta fechada (C305): a linha anterior acesa ($200; a da melhor volta,
//C960, fica vermelha, $201) e C305 zerado. Senão a linha da volta atual (f2C, até 4) pisca com o
//bit 4 de C967, e o "REPLAY" (registro 11, tipo 9) com o bit 5.
void InstantReplay::UpdateHud(Car& e, RaceState& race)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    int lap = e.Laps > 4 ? 4 : e.Laps;
    if (race.Rules.LapHud != 0)
    {
        int done = HudList::HudLapRow + lap - 1;
        if (done >= 0 && done < HudList::HudRecords)
        {
            hud[done * HudList::HudRecordBytes] = 2;
            hud[done * HudList::HudRecordBytes + 1] = (uint8_t)(done == race.Hud.BestRowHighlight ? 1 : 0);
        }
        race.Rules.LapHud = 0;
        return;
    }
    int row = HudList::HudLapRow + lap;
    if (row >= 0 && row < HudList::HudRecords)
        hud[row * HudList::HudRecordBytes] = (uint8_t)((race.Hud.Blink & 0x10) != 0 ? 0 : 2);
    hud[HudReplaySign * HudList::HudRecordBytes] = (uint8_t)((race.Hud.Blink & 0x20) != 0 ? 9 : 0);
}

//$00442E: o fim do replay (C048 = 1 a cada tick; estados em C07C). 0: C800 = 1. 1: no tick 1 a
//música sai ($2066), no $3C o fade de saída começa. 2: o fim do fade. 3 ($44A6): volta ao RESULT
//($8909AE), sem a NAME ENTRY.
void InstantReplay::EndSequence(RaceState& race)
{
    race.Camera.RequestedView = 1;
    switch (race.Rules.EndSequence)
    {
        case 0:
            race.Rules.Starting = 1;
            race.Rules.EndSequence += 4;
            race.Rules.PhaseTicks = 0;
            break;
        case 4:
            if (race.Rules.PhaseTicks == 1)
                race.Replay.MusicFade = true;
            if (race.Rules.PhaseTicks == 0x3C)
            {
                race.Rules.EndSequence += 4;
                race.Rules.PhaseTicks = 0;
                race.Screen.FadeRate = 1;
                race.Screen.FadeWait = 1;
                race.ModeFlags |= 0x80;
            }
            break;
        case 8:
            if ((race.ModeFlags & 0x80) == 0)
                race.Rules.EndSequence += 4;
            break;
        default:
            race.Replay.Done = true;
            break;
    }
}

void InstantReplay::DirectCamera(Car& e, RaceState& race, PhysicsTables& t)
{
    uint8_t pressed = race.Replay.PadPressed;
    bool cycle = race.Replay.NextView && race.Replay.View == ReplayRace;
    if ((pressed & 0x40) != 0)
        SetReplayView(race, t, ReplayTv);
    else if ((pressed & 0x20) != 0)
        SetReplayView(race, t, ReplayTop);
    else if ((pressed & 0x10) != 0 || race.Replay.NextView)
        SetReplayView(race, t, ReplayRace);
    if (race.Replay.View == ReplayTop)
        FreeCamera(race);
    else if (race.Replay.View == ReplayRace)
        RaceViewCamera(race, t, cycle);
    else
        TvCamera(e, race, t);
}

void InstantReplay::SetReplayView(RaceState& race, PhysicsTables& t, uint8_t view)
{
    if (view == race.Replay.View)
        return;
    if (race.Replay.View == ReplayRace)
        CameraDirector::LeaveReplayView(race);
    race.Replay.View = view;
    if (view == ReplayRace)
        CameraDirector::EnterReplayView(race, t);
    if (view == ReplayTop)
        race.Replay.Director |= 1;
    else
        race.Replay.Director &= ((uint8_t)~1);
}

//As vistas da corrida: os ângulos e a projeção dela, com céu, e a altura e a distância das
//transições ($B77C); o registro sai do $2984 (CameraDirector.WriteCameraRecords, com o cockpit), não do $3126.
void InstantReplay::RaceViewCamera(RaceState& race, PhysicsTables& t, bool cycle)
{
    race.Replay.Director &= ((uint8_t)~8);
    race.Camera.Pitch = 0xC0;
    race.Screen.Focus = 0x100;
    race.Demo.CameraPitch = 0;
    race.Demo.CameraHeading = 0;
    race.Demo.CameraRoll = 0;
    race.Replay.Zoom = 0;
    race.Replay.FixedX = 0;
    CameraDirector::ReplayViewStep(race, t, cycle);
}

//$0088DC: a câmera livre, atrás do carro, sem céu e sem a arfagem C0C8. Cima/baixo seguros afastam
//ou aproximam (C8D8, $500..$7800), num passo que dobra a cada tick até $400 (C8E0).
void InstantReplay::FreeCamera(RaceState& race)
{
    race.Replay.Director |= 8;
    race.Camera.Pitch = 0;
    if ((race.Replay.PadHeld & 1) != 0)
    {
        int16_t step = FreeStep(race);
        int d = step + race.Replay.FreeDistance;
        race.Replay.FreeDistance = (int16_t)(d > 0x7800 ? 0x7800 : d);
    }
    else if ((race.Replay.PadHeld & 2) != 0)
    {
        int16_t step = FreeStep(race);
        int d = race.Replay.FreeDistance - step;
        race.Replay.FreeDistance = (int16_t)(d < 0x500 ? 0x500 : d);
    }
    else
        race.Replay.FreeStep = 0x10;

    //$008900: até $3000 a projeção dobra (FF60CC = $200) e a altura acompanha a distância; acima,
    //a arfagem cai com a distância.
    int16_t distance = race.Replay.FreeDistance;
    if (distance > 0x3000)
    {
        race.Replay.FreeHeight = 0x600;
        race.Replay.FreePitch = (int16_t)(0x7D0 - ((uint16_t)distance >> 9));
        race.Screen.Focus = 0x100;
    }
    else if (distance == 0x3000)
        race.Screen.Focus = 0x100;
    else
    {
        race.Replay.FreePitch = 0x7D0;
        race.Screen.Focus = 0x200;
        race.Replay.FreeHeight = (int16_t)(((uint16_t)distance >> 3) - 0xA0);
    }
    race.Demo.CameraPitch = race.Replay.FreePitch;
    race.Demo.CameraHeading = 0;
    race.Demo.CameraRoll = 0;
    race.Camera.Height = race.Replay.FreeHeight;
    race.Camera.Distance = race.Replay.FreeDistance;
    race.Replay.Zoom = 0;
    race.Replay.FixedX = 0;
}

int16_t InstantReplay::FreeStep(RaceState& race)
{
    int step = race.Replay.FreeStep * 2;
    if (step > 0x400)
        step = 0x400;
    race.Replay.FreeStep = (int16_t)step;
    return (int16_t)step;
}

//$0089C4: as câmeras de TV. No original B troca o conjunto (C313 bit 2; aqui o B é a câmera da
//corrida, DirectCamera). A base é a de perseguição (C8DA..C8DE);
//a lista da pista ($8A68; em Big Forest, C8A0 = 0) dá a primeira câmera a até $640 do carro em x
//e em z. Bay Bridge (C8A0 = 4) passa antes pela $8A26 (BridgeCamera) e Sand Park (C8A0 = 16), pela
//$8A42, o fim dela (LineCamera).
void InstantReplay::TvCamera(Car& e, RaceState& race, PhysicsTables& t)
{
    race.Camera.Pitch = 0xC0;
    race.Screen.Focus = 0x100;
    race.Demo.CameraPitch = race.Replay.ChasePitch;
    race.Demo.CameraHeading = 0;
    race.Demo.CameraRoll = 0;
    race.Camera.Height = race.Replay.ChaseHeight;
    race.Camera.Distance = race.Replay.ChaseDistance;

    const std::vector<int>* cams = &t.replayCameras;
    int record = -1;
    if (race.Track == 1)
    {
        record = BridgeCamera(e, race);
        if (record == NoCamera)
        {
            NoTvCamera(race);          //$008B7C
            return;
        }
    }
    else if (race.Track == 4)
        record = LineCamera(e, race);
    //a da ponte não passa pela $8A68
    if (record < 0 && (race.Replay.Director & 0x10) != 0)
        record = race.Replay.CameraIndex;
    else if (record < 0 && !cs::IsNull(*cams) && !cs::IsNull(t.replayCameraSets))
    {
        int set = (race.Track * 2 + ((race.Replay.Director & 4) != 0 ? 1 : 0)) * 2;
        if (set + 1 < len(t.replayCameraSets))
        {
            int first = t.replayCameraSets[set], count = t.replayCameraSets[set + 1];
            for (int i = 0; i < count; i++)
            {
                int r = (first + i) * CameraWords;
                int dx = (int16_t)((*cams)[r] - e.X); if (dx < 0) dx = (int16_t)-dx;
                if (dx > 0x640) continue;
                int dz = (int16_t)((*cams)[r + 2] - e.Z); if (dz < 0) dz = (int16_t)-dz;
                if (dz > 0x640) continue;
                record = first + i;
                break;
            }
        }
    }
    if (record < 0)
    {
        NoTvCamera(race);              //$008B7C
        return;
    }

    //$008AD2 (as câmeras da ponte ficam no código, não na lista: BridgeCameras)
    if (record >= BridgeCameraBase)
        cams = &BridgeCameras;
    int a = (record >= BridgeCameraBase ? record - BridgeCameraBase : record) * CameraWords;
    race.Replay.Director &= ((uint8_t)~8);
    if (record != race.Replay.CameraIndex)
    {
        race.Replay.CameraIndex = record;
        race.Replay.PreviousPitch = (int16_t)(*cams)[a + 3];
        race.Replay.PreviousHeading = (int16_t)(*cams)[a + 4];
        race.Replay.PreviousRoll = (int16_t)(*cams)[a + 5];
    }
    int type = (*cams)[a + 7] & 0xFFFF;
    if ((type & 0x8000) != 0)
        race.Replay.Director |= 8;
    type &= 0x7FFF;
    race.Replay.FixedX = (int16_t)(*cams)[a];
    race.Replay.FixedY = (int16_t)(*cams)[a + 1];
    race.Replay.FixedZ = (int16_t)(*cams)[a + 2];
    race.Replay.FixedPitch = (int16_t)(*cams)[a + 3];
    race.Replay.FixedHeading = (int16_t)(*cams)[a + 4];
    race.Replay.FixedRoll = (int16_t)(*cams)[a + 5];
    race.Replay.Zoom = (int16_t)(*cams)[a + 6];
    race.Screen.Focus = (int16_t)(race.Screen.Focus + race.Replay.Zoom * 2);
    switch (type)                     //a tabela $8B28 (os tipos de Big Forest e Bay Bridge; os outros não são portados)
    {
        case 0x24: FixedLookAt(e, race, t); break; //$008DC0
        case 0x2C: ChaseOffset(race); break;       //$008BF2
        case 0x30: ChaseAngles(race); break;       //$008C16 (Bay Bridge)
    }
    race.Replay.Director &= ((uint8_t)~2);
}

int InstantReplay::BridgeCamera(Car& e, RaceState& race)
{
    uint8_t flags = e.SurfaceFlags;
    if ((flags & 4) != 0)
        return NoCamera;
    if (e.SegmentW() <= 0xE0)             //cmpi.w / ble: com sinal
        return -1;
    if ((flags & 2) != 0)
        return NoCamera;
    return LineCamera(e, race);
}

//$008A42: a entrada de Sand Park cai direto aqui, com os mesmos registros da ponte.
int InstantReplay::LineCamera(Car& e, RaceState& race)
{
    int line = (uint16_t)e.LineW();
    if (line < 0x42 || line >= 0x48)
        return -1;
    return BridgeCameraBase + ((race.Replay.Director & 4) != 0 ? 1 : 0);
}

//$008C16 (tipo $30, as câmeras de Bay Bridge): como a $8BF2, presa ao carro com a altura (+6) e a
//distância (+10) do registro, mas o +8 vai à arfagem (C0AE) e o y do registro (+2, C0BC) ao rumo.
void InstantReplay::ChaseAngles(RaceState& race)
{
    race.Replay.FixedX = 0;
    race.Camera.Height = race.Replay.Height = race.Replay.FixedPitch;
    race.Demo.CameraPitch = race.Replay.FixedHeading;
    race.Demo.CameraHeading = race.Replay.FixedY;
    race.Camera.Distance = race.Replay.Distance = race.Replay.FixedRoll;
}

//$008B7C: nenhuma câmera de TV perto: fica a de perseguição (C313 bit 1).
void InstantReplay::NoTvCamera(RaceState& race)
{
    race.Replay.Zoom = 0;
    race.Replay.FixedX = 0;
    race.Replay.Director |= 2;
    race.Replay.Director &= ((uint8_t)~8);
}

//$008BF2: presa ao carro, com a altura, o rumo e a distância do registro (+6, +8, +10).
void InstantReplay::ChaseOffset(RaceState& race)
{
    race.Replay.FixedX = 0;
    race.Camera.Height = race.Replay.Height = race.Replay.FixedPitch;
    race.Demo.CameraHeading = race.Replay.FixedHeading;
    race.Camera.Distance = race.Replay.Distance = race.Replay.FixedRoll;
}

//$008DC0: parada, olhando o carro. Rumo = $4000 - ângulo da câmera ao carro ($A7A0); arfagem = -o
//ângulo da altura (f32 - C0BC, >> 4) pela distância no chão (o lado maior dividido pelo seno ou
//cosseno do rumo; $A7A4). Os dois fazem a média com o anterior (C102, C100).
void InstantReplay::FixedLookAt(Car& e, RaceState& race, PhysicsTables& t)
{
    int16_t heading = CrashRecovery::AngleBetween(race.Replay.FixedX, race.Replay.FixedZ, e.X, e.Z, t);
    heading = (int16_t)-(int16_t)(heading - 0x4000);
    heading = AverageAngle(heading, race.Replay.PreviousHeading);
    race.Replay.FixedHeading = heading;
    race.Replay.PreviousHeading = heading;

    int h = (uint16_t)heading;
    bool cosine = h < 0x1000 || h >= 0xF000 || (h < 0x9000 && h >= 0x7000);
    int16_t d0 = cosine ? Trig::Cosine(h) : Trig::Sine(h);
    int16_t dx = (int16_t)(e.X - race.Replay.FixedX), dz = (int16_t)(e.Z - race.Replay.FixedZ);
    int16_t ground = cosine ? dx : dz;
    if (d0 != 0)
    {
        int n = (cosine ? dz : dx) << 8;
        int q = n / d0;
        ground = q < INT16_MIN || q > INT16_MAX ? (int16_t)n : (int16_t)q; //DIVS estourado
    }
    int16_t rise = (int16_t)((int16_t)(e.Height - race.Replay.FixedY) >> 4);
    int16_t pitch = (int16_t)-CrashRecovery::AngleOfDelta(ground, rise, t);
    pitch = AverageAngle(pitch, race.Replay.PreviousPitch);
    race.Replay.FixedPitch = pitch;
    race.Replay.PreviousPitch = pitch;
}

//$008DDA: a média com o ângulo anterior (sem anterior, 0, fica o novo). Com sinais iguais ou o
//novo entre $4000 e $BFFF, a média sem sinal; senão a com sinal (o caminho curto perto de 0).
int16_t InstantReplay::AverageAngle(int16_t d0, int16_t previous)
{
    if (previous == 0)
        return d0;
    bool isSigned = (d0 < 0) != (previous < 0) && ((uint16_t)d0 >= 0xC000 || (uint16_t)d0 < 0x4000);
    if (isSigned)
        return (int16_t)((int16_t)(d0 + previous) >> 1);
    return (int16_t)(((uint16_t)d0 + (uint16_t)previous) >> 1);
}

} //namespace vrsim
