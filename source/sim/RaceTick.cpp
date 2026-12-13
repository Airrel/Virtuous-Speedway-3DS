//Traduzido da reimplementação anterior em C# (ROM: o despacho do jogador, $5986); mantido à mão.
#include "sim.h"

namespace vrsim
{

//Despacho do jogador ($5986, lido na ROM): C07A é o offset da variante na tabela $599C. Antes
//dele, $5970 escolhe a linha de corrida (+$18): a do box se o polígono sob o centro tem os
//bits 1-2. O bit 3 de $C80E troca de tabela (outro modo de jogo, não portado).
void RaceTick::Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    HudList::HudFrame(e, race, t);      //$4CDA/$4D1A: os dígitos do HUD, antes das entidades
    PlayerTick(e, race, t, track);
    HudList::HudSync(race);
    DemoDirector::FadeOut(race);             //$00B6DA: o fade de saída do fim da corrida ($4390), como na demo
}

void RaceTick::PlayerTick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.OnPitLine = (e.SurfaceFlags & 6) != 0;
    RaceRules::CountTick(race);           //$4D36: C8AA, antes das entidades
    OpponentDriver::Tick(race, t, track); //$58C8/$5908/$593C: os 15 oponentes, antes do jogador
    int16_t v = race.Pipeline.Current;
    if (v == race.Pipeline.Start)
        RaceRules::StartVariant(e, race, t, track);              //$005D08
    else if (v == race.Pipeline.Held)
        RaceRules::HeldVariant(e, race, t, track);               //$005C5A
    else if (v == race.Pipeline.TimeOver)
        RaceRules::TimeOverVariant(e, race, t, track);           //$005DE0
    else if (v == race.Pipeline.End)
        RaceRules::FinishVariant(e, race, t, track);             //$005E38
    else if (v == race.Pipeline.PitStop)
    {
        PitStop::PitVariant(e, race, t, track); //$005B6E
        SceneryAnimation::Tick(e, race, t);     //$0037B6, todas as variantes
        return;
    }
    else
    {
        if (v == race.Pipeline.StoppedReturn)
            CrashRecovery::TrackReturnVariant(e, race, t, track, true);  //$005BE0
        else if (v == race.Pipeline.Crash)
            CrashRecovery::TrackReturnVariant(e, race, t, track, false); //$005BEC
        else
            NormalVariant(e, race, t, track);       //$005AB6
        CameraDirector::WriteCameraRecords(e, race); //$002984 (cauda de $5AB6, $5B50)
        CameraDirector::ScrollSky(e, race);          //$009040 (na cauda, $5B38)
        SceneryAnimation::Tick(e, race, t);          //$0037B6 ($5B5C, com os desenhos)
        RaceRules::RaceEnd(race);                    //JMP $006C08 no fim da cauda ($5B6A)
        return;
    }
    CameraDirector::WriteCameraRecords(e, race); //$002984: as outras variantes também o chamam
    CameraDirector::ScrollSky(e, race);          //$009040: todas as variantes o chamam
    SceneryAnimation::Tick(e, race, t);          //$0037B6: todas as variantes o chamam
    if (v == race.Pipeline.TimeOver || v == race.Pipeline.End)
        CameraDirector::EndOrbit(race);           //$0030C6: a câmera do fim gira e se aproxima ($5E32, $5EE4)
}

void RaceTick::PrepareStart(Car& e, RaceState& race, TrackCollision& track)
{
    e.TurnFactor = 0x100;
    e.Grip = 0x100;
    race.Steering.ThrottleLimit = 0x1E;
    race.Pipeline.Current = race.Pipeline.Normal;
    e.MoveHeading = (int16_t)(e.Heading + e.DriftHeading);
    e.PreviousX = e.X;
    e.PreviousZ = e.Z;
    e.PreviousHeading = e.MoveHeading;
    e.PreviousBodyYaw = e.BodyYaw;
    for (int i = 0; i < StartSettlePasses; i++)
        GroundFollow::Collide(e, race, track);
    track.UpdateReference(e);
    CrashRecovery::UpdateSegmentOffset(e);
}

//Pipeline normal do jogador ($005AB6), conferido na ROM chamada a chamada. As que faltam ficam
//nos comentários, no lugar em que rodam.
void RaceTick::NormalVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);      //$00B77C
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    SoundMailbox::TireSqueal(e, race);             //$0085C4
    PlayerSpeed::SpinFrontWheels(e);               //$00859A
    CrashRecovery::GrassSpin(e, t);                //$00A350
    CrashRecovery::TickRicochet(e, race);          //$008170 (f62 acaba aqui)
    CrashRecovery::TickHardCrash(e, race, t);      //$0080CC (f8C acaba aqui)
    CarEffects::TickTimers(e);                     //$008548
    PlayerSteering::ReadSteering(e, race);         //$0094FA
    PlayerSpeed::IntegrateForce(e, race, t);       //$009312
    PlayerSpeed::ClampSpeed(e);                    //$009B12
    Gearbox::ShiftGears(e, race, t);               //$009182
    PlayerSpeed::ThrottleAndBrake(e, race);        //$00961E
    PlayerSteering::TurnCar(e, race);              //$009688
    CarDrift::ApplyLateralDrift(e, race);          //$009802 (drift lateral, por tipo de carro)
    CrashRecovery::CheckOffTrack(e, race, track);  //$007E7A
    GroundFollow::Move(e, race, t, track);         //$006F98 -> colisão $7700 / $7816
    CrashRecovery::ReactToWall(e, race, t, track); //$007CD8 -> reação à batida
    CarContact::CurbBounce(e, race);               //$00A434
    CarDrift::UpdateTilt(e, t);                    //$0070AA
    Tail(e, race, t, track);                      //$005B10..
}

//A parte final dos pipelines ($005B10, para onde as variantes de volta à pista também pulam).
void RaceTick::Tail(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    //$7F04 object_heading_deviation_check: não portada
    CarContact::Slipstream(e, race);             //$009E6E
    CarEffects::ArmSprayTimers(e, race);         //$007C4E
    track.UpdateReference(e);                   //$00714A
    CrashRecovery::UpdateSegmentOffset(e);       //$00764E
    RaceRules::LapCheck(e, race);                //$007F50
    RaceRanking::Update(race);                   //$009CCE
    PitStop::PitEntry(e, race);                  //$00AC3E
    OpponentDriver::UpdateDrawDetail(race);      //$0086FE
    CarEffects::UpdateFrames(e, race);           //$009B54; $9040 em Tick
    CarContact::ResolveContacts(e, race, track); //$00ACD4
    RaceRules::CheckpointTime(e, race);          //$0081D8
    RaceRules::Countdown(e, race);               //$009EC0 (termina o "GO" depois do carro solto)
    //$75FE, $71A6, $2984 (em Tick): desenho
    RaceRules::LapHud(e, race, t);                   //$0031A6 (aqui antes de $2984; os dois são independentes)
    //$36DE, $37B6, $3F86: objetos
    race.Rules.DisplayPosition = race.Rules.Position; //$5B64
}

} //namespace vrsim
