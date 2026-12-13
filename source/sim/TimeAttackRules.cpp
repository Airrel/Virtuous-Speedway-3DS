//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

bool TimeAttackRules::IsActive(RaceState& race)
{
    return (race.ModeFlags & TimeAttackMode) != 0;
}

//A parte da preparação $885100 que difere da corrida ($4AFA), antes de InitHud: o modo (C80E bit 5),
//a variante da batida ($CC74 com d0 = 16), as voltas (C310 = C81A, $D44C[FEA8]), o câmbio do Time
//Attack (FEAA) e as melhores voltas (FDAA). O jogador fica sozinho na lista dos carros, com os vizinhos
//e a caixa da batida de $CC88/$CCFA (na corrida, InitOpponents).
void TimeAttackRules::Init(Car& e, RaceState& race, PhysicsTables& t, int laps, std::vector<uint8_t>& best)
{
    race.ModeFlags |= TimeAttackMode;
    race.Pipeline.Crash = TimeAttackCrash;
    race.Rules.TotalLaps = (uint8_t)laps;
    race.TimeAttack.ManualGearbox = race.Player.ManualGearbox;
    race.TimeAttack.Best = best;
    race.Cars.Resize(1);
    race.Cars.Set(0, e);
    e.CarAhead = 15;
    e.CarBehind = 1;
    std::vector<int>& box = t.cars[race.Player.CarType].hitBox;
    for (int i = 0; i < 8; i++)
        race.Collision.HitBox[i] = (int16_t)box[i];
}

//Depois de InitHud (que já copiou a lista $899300): $D0CC, o FASTEST LAP do FDAA no registro 14;
//$D450, o "/N" das voltas no registro 2 (o painel LAPS); $CAA0, a altura do ponteiro.
void TimeAttackRules::InitHud(RaceState& race, PhysicsTables& t, int lapChoice)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    HudList::BoardTime(hud, HudFastest, BestTime(race, 0));
    if (!cs::IsNull(t.hudLapsSprites) && lapChoice >= 0 && lapChoice < len(t.hudLapsSprites))
        HudList::SetHudLong(hud, 2, 8, t.hudLapsSprites[lapChoice]);
    race.Hud.NeedleY = race.Player.CarType == 0 ? NeedleYFormula : NeedleYOthers;
}

//A passada da preparação ($523E chama o $6840 uma vez, com a variante da largada e C8AA = 0): só o
//cenário ($37B6) muda algo que o primeiro tick não refaz (como o FirstPass da corrida, sem a
//classificação, que o Time Attack não tem).
void TimeAttackRules::FirstPass(Car& e, RaceState& race, PhysicsTables& t)
{
    SceneryAnimation::Tick(e, race, t);
}

//O tick ($53xx, a fase 2 do laço $885308): o HUD ($B11A, $B504, $B5A4; $B02C e $B632 da fase 0),
//C8AA, o jogador ($6840) e os fades.
void TimeAttackRules::Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    HudFrame(e, race, t);
    RaceRules::CountTick(race);
    PlayerTick(e, race, t, track);
    HudList::HudSync(race);
    DemoDirector::FadeOut(race);
}

//$B11A: o relógio da volta sempre no registro 13 (sem olhar C30E); $B504: a velocidade; $B5A4: a volta
//atual (f2C + 1, registro 9) até as voltas acabarem; $B02C, $B632: o ponteiro e a marcha.
void TimeAttackRules::HudFrame(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    HudList::ClockToRow(race, t, hud, HudList::HudLapRow);
    int speed = HudList::Bcd(e.Speed);
    hud[12 * HudList::HudRecordBytes + 8] = 0;
    hud[12 * HudList::HudRecordBytes + 9] = (uint8_t)(speed >> 8);
    HudList::HudDigits(hud, 12 * HudList::HudRecordBytes + 10, speed);
    if ((race.Rules.Flags & 0x20) == 0)
        HudList::HudDigits(hud, 9 * HudList::HudRecordBytes + 10, HudList::Bcd(e.Laps + 1) & 0xFF);
    race.Hud.Needle = HudList::NeedleAngle(e.SmoothedGearSpeed);
    if (race.Player.ManualGearbox != 0)
        hud[18 * HudList::HudRecordBytes + 11] = (uint8_t)(e.Gear + 1);
}

//$006840: fAC = 2 a cada tick (o box sempre liberado), o câmbio do Time Attack de volta (a variante
//das voltas cumpridas o zera), C26C pela variante ($6BBE), a linha do box (+$18) e a variante; depois
//o que todas fazem.
void TimeAttackRules::PlayerTick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.PitStopsLeft = 2;
    race.Player.ManualGearbox = race.TimeAttack.ManualGearbox;
    race.Pipeline.ReturnMode = (int16_t)(1 << (race.Pipeline.Current >> 2));
    e.OnPitLine = (e.SurfaceFlags & 6) != 0;
    int16_t v = race.Pipeline.Current;
    if (v == race.Pipeline.Normal)
        NormalVariant(e, race, t, track);          //$0068C8
    else if (v == race.Pipeline.PitStop)
        PitVariant(e, race, t, track);             //$006ACC
    else if (v == race.Pipeline.StoppedReturn)
    {
        e.DisplaySpeed = 0;                        //$00693E
        e.GearSpeed = 0;
        ReturnVariant(e, race, t, track);
    }
    else if (v == race.Pipeline.Crash)
        ReturnVariant(e, race, t, track);          //$00694A
    else if (v == race.Pipeline.Held)
        HeldVariant(e, race, t, track);            //$0069D0
    else if (v == race.Pipeline.Start)
        StartVariant(e, race, t, track);           //$006A3A
    else if (v == race.Pipeline.End)
        FinishVariant(e, race, t, track);          //$006B04
    //$7F04: não portada
    CameraDirector::ScrollSky(e, race); //$009040
    Splits(e, race, t);                //$00825C
    RaceRules::Countdown(e, race);      //$009EC0
    //$75FE, $71A6: desenho
    CameraDirector::WriteCameraRecords(e, race); //$002984
    LapHud(e, race, t);                         //$0034E8
    SceneryAnimation::Tick(e, race, t);          //$0037B6
    //$3F86: os efeitos
    PitStop::CrewAnimate(race);       //$003CC4
    PitStop::RaceEndNoTimeOver(race); //JMP $006BEA
}

//$0068C8: o pipeline normal, sem a classificação, os oponentes, a batida entre carros, o tempo extra
//e o HUD da volta da corrida (que vão para o fim do $6840 nas versões do Time Attack).
void TimeAttackRules::NormalVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);      //$00B770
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
    CarContact::Slipstream(e, race);               //$009E6E
    CarEffects::ArmSprayTimers(e, race);           //$007C4E
    track.UpdateReference(e);                     //$00714A
    CrashRecovery::UpdateSegmentOffset(e);         //$00764E
    RaceRules::LapCheck(e, race);                  //$007F50
    PitStop::PitEntry(e, race);                    //$00AC3E
    CarEffects::UpdateFrames(e, race);             //$009B54
}

//$006ACC: o pit stop, sem a direção do jogador.
void TimeAttackRules::PitVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);                //$00B770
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
}

//$00694A: a volta à pista depois da batida forte (e, pelo $693E, com o carro parado): o controle
//anulado ($4A0C), a força só fora da volta parada (C26C != 4) e, acabados os ticks (C02C), o
//pipeline normal.
void TimeAttackRules::ReturnVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);      //$00B770
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    CrashRecovery::NeutralizeInput(race);     //$004A0C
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
    CarContact::Slipstream(e, race);       //$009E6E
    CarEffects::ArmSprayTimers(e, race);   //$007C4E
    track.UpdateReference(e);             //$00714A
    CrashRecovery::UpdateSegmentOffset(e); //$00764E
    RaceRules::LapCheck(e, race);          //$007F50
    PitStop::PitEntry(e, race);            //$00AC3E
    CarEffects::UpdateFrames(e, race);     //$009B54
}

//$0069D0: o carro preso na contagem; no GO (C30E bit 4), o pipeline normal.
void TimeAttackRules::HeldVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);      //$00B770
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
    CarContact::Slipstream(e, race);               //$009E6E
    CarEffects::ArmSprayTimers(e, race);           //$007C4E
    track.UpdateReference(e);                     //$00714A
    CrashRecovery::UpdateSegmentOffset(e);         //$00764E
    RaceRules::LapCheck(e, race);                  //$007F50
    PlayerSpeed::ThrottleAndBrake(e, race);        //$00961E
    PitStop::EngineWhileStopped(e, race);          //$00A8F8
    if ((race.Rules.Flags & 0x10) != 0)
        race.Pipeline.Current = race.Pipeline.Normal;
}

//$006A3A: o primeiro segundo, como $5D08: a equipe do box (Big Forest) ou as luzes, e com C8AA = 20
//o carro preso e a contagem.
void TimeAttackRules::StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);      //$00B770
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
    PitStop::PitEntry(e, race);                    //$00AC3E
    CarEffects::UpdateFrames(e, race);             //$009B54
    if (race.Track == 0)           //a tabela $6AB4 por C8A0
        PitStop::CreateCrew(race);
    else
        RaceRules::StartLights(race);
    if (race.Rules.PhaseTicks == 0x14)
    {
        race.Pipeline.Current = race.Pipeline.Held;
        race.Rules.Starting = 0;
        race.Rules.Countdown = 4;
        if (race.Track != 0)
            race.Rules.Countdown = 0x20;
    }
}

//$006B04: as voltas cumpridas. O jogo acelera (C970 = $00100010) no câmbio automático e a linha de
//corrida conduz (f92 = 2); a sequência do fim ($476A) e $3116 (C0B0 += $40, que a câmera da corrida
//não lê).
void TimeAttackRules::FinishVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    race.Input.Pad = 0x10;
    race.Input.Analog = 0;
    race.Input.Buttons = 0;
    race.Input.Shift = 0x10;
    race.Player.ManualGearbox = 0;
    CameraDirector::SelectView(race, t);      //$00B770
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
    CarEffects::ArmSprayTimers(e, race);           //$007C4E
    track.UpdateReference(e);                     //$00714A
    CrashRecovery::UpdateSegmentOffset(e);         //$00764E
    RaceRules::LapCheck(e, race);                  //$007F50
    CarEffects::UpdateFrames(e, race);             //$009B54
    EndSequence(race);                            //$00476A
    if ((race.Rules.Flags & 0x20) != 0)  //$003116
        race.Demo.CameraHeading += 0x40;
}

//$00476A: a sequência do fim do Time Attack (C07C), com a câmera perto (C048 = 1):
//  0: o total das 20 linhas ($B25E, C260);
//  1: 40 ticks depois, o fade de saída (um passo por tick);
//  2: no fim do fade, silêncio ($F3);
//  3: sem as voltas cumpridas, o total estourado; a TA RESULT ($88FB98; aqui, TimeAttackDone).
void TimeAttackRules::EndSequence(RaceState& race)
{
    race.Camera.RequestedView = 1;
    switch (race.Rules.EndSequence >> 2)
    {
        case 0: //$478A
            race.Rules.Starting = 1;
            race.Rules.PhaseTicks = 0;
            race.Rules.EndSequence += 4;
            HudList::TotalTime(race, TimeAttackLaps);
            break;
        case 1: //$479E
            if (race.Rules.PhaseTicks != 0x28)
                break;
            race.Rules.PhaseTicks = 0;
            race.Rules.EndSequence += 4;
            race.Screen.FadeRate = 1;
            race.Screen.FadeWait = 1;
            race.ModeFlags |= 0x80;
            break;
        case 2: //$47CA
            if ((race.ModeFlags & 0x80) != 0)
                break;
            race.Sound.PriorityMailbox = 0xF3;
            race.Rules.EndSequence += 4;
            break;
        case 3: //$47E4
            if ((race.Rules.Flags & 0x20) == 0)
                race.Laps.Total = RecordBook::NoTime;
            race.ModeFlags &= 0x7F;
            race.Rules.Starting = 0;
            race.TimeAttack.Done = true;
            break;
    }
}

//$00825C: as parciais. Com o pedido do $7F50 (f02 bit 14; no Time Attack em cada checkpoint e em cada
//volta), pelo tipo do polígono (C319 bits 6-7): o 1º checkpoint ($82FA) e o 2º ($8318) medem o
//relógio da volta (C270, C274, com o ajuste fino da pista, $B386) e comparam com a parcial do recorde
//($8334): a fonte (+1) e o sinal (+8) do registro 15 e os dígitos da diferença (+9..+15, $839A). Na
//linha (bits 6-7 = 0 ou 1) só os dígitos são reescritos, com a fonte = o índice e o sinal de antes.
//Depois, enquanto C04E conta (80 ticks), o registro 15 pisca (3 com C8AB bit 2 apagado) se o HUD da
//volta (C305) está parado; no fim, apaga.
void TimeAttackRules::Splits(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    if ((e.Flags & 0x4000) != 0)
    {
        e.Flags = (int16_t)(e.Flags & ~0x4000);
        if ((e.Flags & 0x0200) != 0)
        {
            race.Rules.ExtraTimeMessage = 0;
            e.Flags = (int16_t)(e.Flags & ~0x0200);
            return;
        }
        race.Rules.PhaseTicks = 0;
        int index = (race.Player.CenterSurface & 0xC0) >> 4;
        int font = index, sign = 0;   //na linha, o sinal é o d1 que sobrou (0 no trace do BizHawk)
        if (index == 8)
        {
            race.TimeAttack.Split1 = HudList::AdjustTime(e, HudList::LapClockBcd(race, t), SplitBase(race, 0));
            CompareSplit(e, race, race.TimeAttack.Split1, 4, font, sign);
        }
        else if (index == 0x0C)
        {
            race.TimeAttack.Split2 = HudList::AdjustTime(e, HudList::LapClockBcd(race, t), SplitBase(race, 1));
            CompareSplit(e, race, race.TimeAttack.Split2, 8, font, sign);
        }
        hud[HudSplit * HudList::HudRecordBytes + 1] = (uint8_t)font;
        hud[HudSplit * HudList::HudRecordBytes + 8] = (uint8_t)sign;
        HudList::RowDigits(hud, HudSplit, race.TimeAttack.SplitShown);
    }
    int16_t d0 = race.Rules.ExtraTimeMessage;
    if (d0 == 0)
        return;
    uint8_t d7 = 0;
    race.Rules.ExtraTimeMessage--;
    if (race.Rules.ExtraTimeMessage != 0)
    {
        if ((race.Rules.PhaseTicks & 0x04) == 0)
            d7 = 3;
        if (race.Rules.LapHud != 0 || d0 < 0)
            return;
        if ((e.Flags & 0x0200) != 0)
        {
            e.Flags = (int16_t)(e.Flags & ~0x0200);
            race.Rules.ExtraTimeMessage = 0;
            return;
        }
    }
    hud[HudSplit * HudList::HudRecordBytes] = d7;
}

//$B386: a base do ajuste fino da parcial (0 ou 1) da pista.
int TimeAttackRules::SplitBase(RaceState& race, int split)
{
    int k = race.Track * 2 + split;
    return k >= 0 && k < len(SplitAdjust) ? SplitAdjust[k] : 0;
}

//$008334: a parcial contra a do recorde (FDAA + 4 ou + 8): estourada, os traços (fonte 1); mais
//rápida, a diferença com "-" (fonte 2); igual, zero com "±" (fonte 0); mais lenta, com "+" (fonte 1).
//A000 é o mostrado, A004 o outro ($B478 faz A000 - A004).
void TimeAttackRules::CompareSplit(Car& e, RaceState& race, int split, int offset, int& font, int& sign)
{
    int stored = BestTime(race, offset);
    if (split >= 0x60000000)
    {
        race.TimeAttack.SplitShown = NoSplit;
        font = 1;
        sign = 0;
        return;
    }
    if (split < stored)
    {
        race.TimeAttack.SplitShown = stored;
        race.TimeAttack.SplitOther = split;
        font = 2;
        sign = FasterGlyph;
    }
    else if (split > stored)
    {
        race.TimeAttack.SplitShown = split;
        race.TimeAttack.SplitOther = stored;
        font = 1;
        sign = SlowerGlyph;
    }
    else
    {
        race.TimeAttack.SplitShown = 0;
        font = 0;
        sign = EqualGlyph;
        return;
    }
    race.TimeAttack.SplitShown = HudList::SubTime(race.TimeAttack.SplitShown, race.TimeAttack.SplitOther);
}

//Um long do FDAA da pista e do carro (0 a melhor volta, 4 e 8 as parciais).
int TimeAttackRules::BestTime(RaceState& race, int offset)
{
    if (cs::IsNull(race.TimeAttack.Best))
        return RecordBook::NoTime;
    return RecordBook::ReadLong(race.TimeAttack.Best.get(), RecordBook::TimeAttackOffset(race.Player.CarType, race.Track) + offset);
}

//$0034E8: o HUD da volta do Time Attack, por estados em C305 (x 4):
//  $04 ($35B4): a volta fecha: o tempo no buffer C200 (C076) e o relógio zera; o ajuste fino ($B2E4);
//       os dígitos no registro 13 e no centro (21, aceso); LAP TIME, ou BEST LAP se é a melhor da
//       corrida (C254, C307), ou FASTEST LAP se é também a melhor do FDAA (que recebe a volta e as
//       parciais; o registro 14 a copia); a mensagem (20) acende; vai a $0C..$18 (C8AB & 3) ou, nas
//       voltas cumpridas, a $2C (tudo aceso até o fim). C308 = 2 só na penúltima volta.
//  $08..$14 ($3524): acende e avança; $18..$20 ($3580): apaga e avança (o pisca, enquanto C04E)
//  $24 ($3540): no 1º ciclo (no 2º na penúltima volta), a voz da volta ($8989EE[f2C]; $97, "fastest
//       lap", com o FASTEST LAP); volta ao pisca
//  sem C04E ($359C): a mensagem e o tempo do centro apagam e C305 = 0
void TimeAttackRules::LapHud(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    switch (race.Rules.LapHud)
    {
        case 0x04:
        {
            race.Laps.VoiceCycles = 1;
            if ((uint8_t)(e.Laps + 1) == race.Rules.TotalLaps)
                race.Laps.VoiceCycles = 2;
            hud[HudList::HudLapTime * HudList::HudRecordBytes] = 3;
            int n = race.Laps.Count < len(race.Laps.Times) ? race.Laps.Count : len(race.Laps.Times) - 1;
            race.Laps.Times[n] = HudList::LapClockBcd(race, t);
            race.Laps.Count = n + 1;
            race.Clock.Minutes = 0;
            race.Clock.Seconds = 0xC4;
            race.Clock.Frames = 0xC4;
            int slot = e.Laps - 1;
            HudList::AdjustLapTime(e, race, t, slot);                //$B2E4
            if (slot >= 0 && slot < len(race.Laps.Times)) //$B40E
            {
                HudList::RowDigits(hud, HudList::HudLapRow, race.Laps.Times[slot]);
                for (int i = 8; i < HudList::HudRecordBytes; i++)
                    hud[HudList::HudLapTime * HudList::HudRecordBytes + i] = hud[HudList::HudLapRow * HudList::HudRecordBytes + i];
            }
            int time = race.Laps.Times[n];
            HudList::SetHudLong(hud, HudList::HudLapMessage, 8, HudList::LapTimeSprite);
            if (time < race.Laps.Best)
            {
                race.Laps.Best = time;
                race.Laps.BestRow = (uint8_t)((e.Laps - 1) << 4);
                HudList::SetHudLong(hud, HudList::HudLapMessage, 8, HudList::BestLapSprite);
                int entry = RecordBook::TimeAttackOffset(race.Player.CarType, race.Track);
                if (!cs::IsNull(race.TimeAttack.Best) && time < RecordBook::ReadLong(race.TimeAttack.Best.get(), entry))
                {
                    HudList::SetHudLong(hud, HudList::HudLapMessage, 8, FastestLapSprite);
                    RecordBook::WriteLong(race.TimeAttack.Best.get(), entry, time);
                    RecordBook::WriteLong(race.TimeAttack.Best.get(), entry + 4, race.TimeAttack.Split1);
                    RecordBook::WriteLong(race.TimeAttack.Best.get(), entry + 8, race.TimeAttack.Split2);
                    for (int i = 8; i < HudList::HudRecordBytes; i++)
                        hud[HudFastest * HudList::HudRecordBytes + i] = hud[HudList::HudLapTime * HudList::HudRecordBytes + i];
                }
            }
            hud[HudList::HudLapMessage * HudList::HudRecordBytes] = 1;
            if ((race.Rules.Flags & 0x20) != 0)
                race.Rules.LapHud = 0x2C;
            else
                race.Rules.LapHud = (uint8_t)(0x0C + (race.Rules.PhaseTicks & 3) * 4);
            return;
        }
        case 0x08: case 0x0C: case 0x10: case 0x14:
            if (race.Rules.ExtraTimeMessage == 0) { LapHudEnd(race); return; }
            hud[HudList::HudLapTime * HudList::HudRecordBytes] = 3;
            hud[HudList::HudLapMessage * HudList::HudRecordBytes] = 1;
            race.Rules.LapHud += 4;
            return;
        case 0x24:
            race.Laps.VoiceCycles--;
            if (race.Laps.VoiceCycles == 0 && race.Pipeline.PitStop != race.Pipeline.Current && (race.Rules.Flags & 0x20) == 0)
            {
                race.Sound.Mailbox = RaceRules::LapVoice[e.Laps < 0 ? 0 : (e.Laps > 7 ? 7 : e.Laps)];
                if (HudLong(hud, HudList::HudLapMessage, 8) == FastestLapSprite)
                    race.Sound.Mailbox = FastestLapVoice;
            }
            race.Rules.LapHud = 4;
            [[fallthrough]];
        case 0x18: case 0x1C: case 0x20:
            if (race.Rules.ExtraTimeMessage == 0) { LapHudEnd(race); return; }
            hud[HudList::HudLapMessage * HudList::HudRecordBytes] = 0;
            hud[HudList::HudLapTime * HudList::HudRecordBytes] = 0;
            race.Rules.LapHud += 4;
            return;
        case 0x28:
            LapHudEnd(race);
            return;
        case 0x2C:                       //$36C0
            race.Rules.LapHud = 0x2C;
            return;
    }
}

//$00359C
void TimeAttackRules::LapHudEnd(RaceState& race)
{
    race.Hud.Sprites[HudList::HudLapMessage * HudList::HudRecordBytes] = 0;
    race.Hud.Sprites[HudList::HudLapTime * HudList::HudRecordBytes] = 0;
    race.Rules.LapHud = 0;
}

int TimeAttackRules::HudLong(std::vector<uint8_t>& hud, int record, int offset)
{
    int a = record * HudList::HudRecordBytes + offset;
    return hud[a] << 24 | hud[a + 1] << 16 | hud[a + 2] << 8 | hud[a + 3];
}

} //namespace vrsim
