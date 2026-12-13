//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//Variantes $005BE0 (parado = true: zera f06/f74 e cai na seguinte) e $005BEC, lidas na ROM.
//Sem acelerador, drift nem posição: o carro anda pelos passos de $7084 até C02C acabar, e então
//C07A volta ao pipeline normal. As duas terminam pulando para $005B10 (Cauda).
void CrashRecovery::TrackReturnVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, bool stopped)
{
    if (stopped)
    {
        e.DisplaySpeed = 0;
        e.GearSpeed = 0;
    }
    CameraDirector::SelectView(race, t);      //$00B77C
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    NeutralizeInput(race);                //$0049EE
    PlayerSpeed::SpinFrontWheels(e);       //$00859A
    GrassSpin(e, t);                      //$00A350
    TickRicochet(e, race);                //$008170
    TickHardCrash(e, race, t);            //$0080CC
    CarEffects::TickTimers(e);             //$008548
    PlayerSteering::ReadSteering(e, race); //$0094FA
    if (race.Pipeline.ReturnMode != 4)
        PlayerSpeed::IntegrateForce(e, race, t);        //$009312
    PlayerSpeed::ClampSpeed(e);                         //$009B12
    Gearbox::ShiftGears(e, race, t);                    //$009182
    CarDrift::ApplyLateralDrift(e, race);               //$009802
    StepTowardSegment(e);                              //$007084
    CarDrift::UpdateTilt(e, t);                         //$0070AA
    GroundFollow::CollideWithoutSearch(e, race, track); //$007816
    race.Pipeline.VariantTicks--;
    if (race.Pipeline.VariantTicks <= 0)
    {
        race.Pipeline.VariantTicks = 0;
        e.GearSpeed = 0;
        race.Pipeline.Current = race.Pipeline.Normal;
    }
    RaceTick::Tail(e, race, t, track);             //JMP $005B10
}

//$0049EE: anula o controle durante a volta à pista. $C970 recebe $FFFF0000 (C971 = $FF:
//esquerda e direita juntas = direção neutra; C972/C973 = 0: sem câmera nem troca). As máscaras de
//$C86C/$C86E e a cópia em $C974 não são lidas pela física portada.
void CrashRecovery::NeutralizeInput(RaceState& race)
{
    race.Input.Pad = 0xFF;
    race.Input.Analog = 0;
    race.Input.Buttons = 0;
    race.Input.Shift = 0;
}

//effect_timer_mgmt ($00A350): rodada na grama. Os bits $2000/$1000 de f02 (pedidos em $7CF0)
//armam 30 ticks de f6A, com arrasto (f14) e acelerador cortado; durante eles f6E segue a
//tabela $88A2D8 (usada no desenho, $70AA).
void CrashRecovery::GrassSpin(Car& e, PhysicsTables& t)
{
    if (e.SpinTicks > 0)
    {
        e.SpinHeading = (int16_t)t.spinHeading[e.SpinIndex];
        e.SpinTicks--;
        e.SpinIndex++;
        return;
    }
    if ((e.Flags & 0x2000) != 0)
    {
        e.Flags = (int16_t)(e.Flags & 0xDFFF);
        e.SpinIndex = 30;
        e.SpinTicks = 30;
        e.DragTicks = 30;
        e.Throttle = 0;
        return;
    }
    if ((e.Flags & 0x1000) != 0)
    {
        e.Flags = (int16_t)(e.Flags & 0xEFFF);
        e.Throttle = 0;
        e.SpinIndex = 0;
        e.SpinTicks = 30;
        e.DragTicks = 30;
    }
}

//Exceção da pista 1 em $8170 e $80CC: com o polígono do box (bits 1-2 de fE5), nos índices da
//linha 'de'..'ate', o fim do ricochete/batida não devolve o carro à linha de corrida.
bool CrashRecovery::Track1PitException(Car& e, RaceState& race, int until)
{
    if (race.Track != 1 || (e.SurfaceFlags & 6) == 0)
        return false;
    int16_t d0 = e.LineW();
    return d0 >= 0x69 && d0 <= until;
}

//object_timer_expire ($008170): é aqui que f62 (o ricochete) é decrementado. Ao zerar, f92 = 40
//ticks de condução pela linha de corrida, com o acelerador limitado (C0AC, ver tilt_adjust).
void CrashRecovery::TickRicochet(Car& e, RaceState& race)
{
    if (e.RicochetTicks <= 0)
        return;
    e.RicochetTicks--;
    if (e.RicochetTicks != 0 || Track1PitException(e, race, 0x6F))
        return;
    race.Steering.ThrottleLimit = 0x0F;
    if (race.Player.CarType == 2)
        race.Steering.ThrottleLimit = 4;
    e.GuidedTicks = 0x28;
    e.MoveHeading = e.Heading;
}

//field_check_guard ($0080CC): batida forte. Enquanto f8C conta, os deslocamentos de desenho
//CrashJump..CrashRoll seguem a tabela $939EEC (4 words por tick); no fim, o carro volta com f06 >= $11C e
//f92 = 40 ticks de condução pela linha de corrida.
void CrashRecovery::TickHardCrash(Car& e, RaceState& race, PhysicsTables& t)
{
    int d2 = (uint16_t)e.CrashTicks;
    if (d2 == 0)
        return;
    if (race.Camera.CockpitMounted != 0)
    {
        race.Camera.ReturnToCockpit = 1;
        race.Camera.RequestedView = 1;
    }
    int i = ((d2 << 3) & 0xFFFF) >> 1; //LSL.W #3: bytes -> índice de word
    e.CrashJump = (int16_t)t.crashOffsets[i];
    e.CrashPitch = (int16_t)t.crashOffsets[i + 1];
    e.CrashYaw = (int16_t)t.crashOffsets[i + 2];
    e.CrashRoll = (int16_t)t.crashOffsets[i + 3];
    e.CrashTicks--;
    if (e.CrashTicks > 0)
        return;
    if (race.Camera.ReturnToCockpit != 0)
    {
        race.Camera.RequestedView = 0;
        race.Camera.ReturnToCockpit = 0;
    }
    e.CrashTicks = 0;
    e.CrashPitch = 0;
    e.CrashYaw = 0;
    e.CrashRoll = 0;
    e.CrashJump = 0;
    if (e.DisplaySpeed < 0x11C)
        e.DisplaySpeed = 0x11C;
    if (Track1PitException(e, race, 0x71))
        return;
    race.Steering.ThrottleLimit = 0x27;
    e.GuidedTicks = 0x28;
    e.MoveHeading = e.Heading;
}

//object_anim_timer_speed_clear+6 ($007E7A): 80 ticks seguidos sem nenhum canto em pista (bit 1
//de f55, do tick anterior) param o carro e o levam de volta ao trecho ($7EA4).
void CrashRecovery::CheckOffTrack(Car& e, RaceState& race, TrackCollision& track)
{
    if ((e.CollisionFlags & 0x02) != 0)
    {
        race.Pipeline.OffTrackTicks = 0;
        return;
    }
    race.Pipeline.OffTrackTicks++;
    if (race.Pipeline.OffTrackTicks <= 0x50)
        return;
    race.Pipeline.OffTrackTicks = 0;
    e.DisplaySpeed = 0;
    ReturnStopped(e, race, track, e.SegmentW());
}

//camera_position_smooth ($007008): a posição durante o ricochete (f62 != 0). Se o carro continua
//do mesmo lado da pista em que bateu (sinal de f72 = f68), o rumo gira f66/8 por tick e o rumo
//final fica f66 adiante; se cruzou para o outro lado, os três rumos vão pela metade até a
//direção da pista. Em seguida anda $1AB na direção de f64 (para longe da parede).
void CrashRecovery::RicochetMove(Car& e)
{
    int16_t d0 = 1;
    if (e.LateralOffset <= 0)
        d0 = (int16_t)(e.LateralOffset < 0 ? -1 : 0);
    if (d0 == e.RicochetSide)
    {
        d0 = e.RicochetSpin;
        int16_t d1 = d0;
        d0 = (int16_t)(d0 >> 3);
        e.Heading = (int16_t)(e.Heading - d0);
        e.MoveHeading = (int16_t)(e.Heading - d1);
    }
    else
    {
        d0 = e.TrackHeading;
        int16_t d1 = (int16_t)((int16_t)(d0 - e.Heading) >> 1);
        e.Heading = (int16_t)(e.Heading + d1);
        d1 = (int16_t)((int16_t)(d0 - e.MoveHeading) >> 1);
        e.MoveHeading = (int16_t)(e.MoveHeading + d1);
        d0 = (int16_t)((int16_t)(d0 - e.RicochetHeading) >> 1);
        e.RicochetHeading = (int16_t)(e.RicochetHeading + d0);
    }
    int16_t angle = (int16_t)(-e.RicochetHeading);
    e.X = (int16_t)(e.X + (int16_t)(Fx::Muls(Trig::Sine(angle), 0x1AB) >> 12));
    e.Z = (int16_t)(e.Z + (int16_t)(Fx::Muls(Trig::Cosine(angle), 0x1AB) >> 12));
}

//$007084: um passo da volta à pista (os passos vêm de $7EB8).
void CrashRecovery::StepTowardSegment(Car& e)
{
    e.Heading = (int16_t)(e.Heading + e.ReturnStepHeading);
    e.MoveHeading = (int16_t)(e.Heading + e.DriftHeading);
    e.X = (int16_t)(e.X + e.ReturnStepX);
    e.Z = (int16_t)(e.Z + e.ReturnStepZ);
}

//rotational_offset_calc ($00764E): posição relativa ao centro do trecho, na direção da pista.
//f72 = desvio lateral (lado da pista), fE2 = avanço.
void CrashRecovery::UpdateSegmentOffset(Car& e)
{
    int16_t cos = Trig::Cosine(e.TrackHeading); //$8F4E
    int16_t dx = (int16_t)(e.SegmentCenterX - e.X);
    int d2 = Fx::Muls(dx, cos);
    int16_t sine = Trig::Sine(e.TrackHeading);    //$8F52
    int16_t dz = (int16_t)(e.SegmentCenterZ - e.Z);
    int d3 = Fx::Muls(dz, sine);
    d3 = (d3 + d2) >> 8;
    e.LateralOffset = (int16_t)(-(int16_t)d3);
    d2 = Fx::Muls(dx, sine);
    d3 = Fx::Muls(dz, cos);
    e.LongitudinalOffset = (int16_t)((d2 - d3) >> 8);
}

//multi_flag_test ($007CD8) e as rotinas em que ela cai sem RTS: collision_flag_check_054
//($7CF0) e object_drift_check_sfx_trigger ($7D56), que escolhe entre o raspão (drift_init_057,
//$7E0C) e a batida forte (race_state_read_sound_trigger, $7D82).
void CrashRecovery::ReactToWall(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    uint8_t d0 = (uint8_t)(e.CornerSurfaces[1] & e.CornerSurfaces[0] & e.CornerSurfaces[3] & e.CornerSurfaces[2]);
    if ((d0 & 0x02) != 0)
        return; //os quatro cantos na pista

    //$7CF0: os quatro na mesma grama/areia, rápido e com drift além de C8D2: pede rodada
    if ((d0 & 0x0C) != 0 && e.Speed > 100 && e.SpinTicks == 0 && e.CrashTicks == 0)
    {
        int16_t limit = race.Parameters.GrassDriftLimit;
        if (limit <= e.Drift)
        {
            e.Flags = (int16_t)(e.Flags | 0x1000);
            race.Sound.Request = 0xB2;
        }
        else if ((int16_t)(-limit) >= e.Drift)
        {
            e.Flags = (int16_t)(e.Flags | 0x2000);
            race.Sound.Request = 0xB2;
        }
    }

    if (e.RicochetTicks != 0)
    {
        //Durante o ricochete, os dois cantos da frente na parede: volta à pista parado.
        if ((e.CornerSurfaces[1] & e.CornerSurfaces[0] & 0x01) == 0)
            return;
        ReturnStopped(e, race, track, e.SegmentW());
        return;
    }
    if ((e.CollisionFlags & 0x01) == 0)
        return;

    //$7D56: bateu. Raspão se lento ou quase paralelo à pista; senão batida forte.
    race.Sound.Request = 0xB5;
    int16_t diff = (int16_t)(e.MoveHeading - e.TrackHeading);
    if (diff < 0)
        diff = (int16_t)(-diff);
    if (e.Speed <= 0x118 || diff <= 0x800)
    {
        StartRicochet(e, race, track, diff);
        return;
    }
    if (e.CrashTicks != 0)
        return;
    HardCrash(e, race, t, track);
}

//drift_init_057 ($007E0C), D0 = |rumo - direção da pista|. Arma o ricochete: 4 ticks de f62, o
//lado (f68, pelo sinal de f72) e o giro (f66 = 2 x (D0 + $1000), para o lado oposto ao da
//parede). De frente na parede, ou a mais de $3000 da pista, volta à pista parado ($7EA4).
void CrashRecovery::StartRicochet(Car& e, RaceState& race, TrackCollision& track, int16_t d0)
{
    bool abort = race.Track == 1 && e.Segment == 0xB1;
    if (!abort && ((e.CornerSurfaces[1] & e.CornerSurfaces[0]) & 0x01) == 0 && d0 <= 0x3000)
    {
        if (e.GuidedTicks > 0)
            return;
        d0 = (int16_t)(d0 + 0x1000);
        d0 = (int16_t)(d0 << 1);
        e.RicochetSide = -1;
        if (e.LateralOffset > 0)
        {
            e.RicochetSide = 1;
            d0 = (int16_t)(-d0);
        }
        e.RicochetSpin = d0;
        e.RicochetHeading = (int16_t)(-(int16_t)(d0 - e.MoveHeading));
        e.RicochetTicks = 4;
        e.DragTicks = 4;
        return;
    }
    ReturnStopped(e, race, track, e.SegmentW());
}

//race_state_read_sound_trigger ($007D82): batida forte. 40 ticks de f8C e de arrasto, variante
//$5BEC, levando o carro ao centro do trecho que $C708 dá para 2 pontos adiante na linha.
void CrashRecovery::HardCrash(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    if (race.Track == 1 && (e.SurfaceFlags & 0x04) != 0)
    {
        ReturnStopped(e, race, track, e.SegmentW()); //BNE.W $7E30
        return;
    }
    if (race.Camera.CockpitMounted != 0)
    {
        race.Camera.ReturnToCockpit = 1;
        race.Camera.RequestedView = 1;
    }
    int16_t d0 = (int16_t)(e.LineW() + 2);
    if (race.Pipeline.ReverseReturn != 0)
        d0 = (int16_t)(d0 - 4);
    int n = t.targetShift[race.Track] & 63; //LSL.W Dn: contagem módulo 64
    d0 = n >= 16 ? (int16_t)0 : (int16_t)(d0 << n);
    if ((e.SurfaceFlags & 0x06) != 0)
        d0++;
    int16_t index = track.Target(d0);
    e.CrashTicks = 0x28;
    e.DragTicks = 0x28;
    race.Pipeline.Current = race.Pipeline.Crash;
    PlanReturnSteps(e, race, track, index, 0x28); //JSR $7EB8
    if (race.Player.Turbo != 0 && e.LimitColumn < 15)
    {
        e.LimitColumn++;
        PlayerSpeed::UpdateSpeedLimit(e, race, t); //JSR $A1FC: cada batida baixa o limite
    }
    race.Sound.Request = 0xB0;
}

//conditional_return_on_state_match ($007EA4) + object_movement_velocity_calc ($7EB2): volta à
//pista parado, em 20 ticks, até o centro do trecho 'indice'. Não arma na variante C098.
void CrashRecovery::ReturnStopped(Car& e, RaceState& race, TrackCollision& track, int16_t index)
{
    if (race.Pipeline.Current == race.Pipeline.End)
        return;
    race.Pipeline.Current = race.Pipeline.StoppedReturn;
    PlanReturnSteps(e, race, track, index, 0x14);
}

//$007EB8: passos por tick até o centro do trecho (DIVS, +1 nos dois eixos, como o original) e
//até a direção da pista.
void CrashRecovery::PlanReturnSteps(Car& e, RaceState& race, TrackCollision& track, int16_t index, int16_t ticks)
{
    race.Pipeline.VariantTicks = ticks;
    int16_t d2 = (int16_t)(index * 4);
    int16_t d3 = (int16_t)(track.CenterX(d2) - e.X);
    e.ReturnStepX = (int16_t)(Fx::W(Fx::Divs(d3, ticks)) + 1);
    d3 = (int16_t)(track.CenterZ(d2) - e.Z);
    e.ReturnStepZ = (int16_t)(Fx::W(Fx::Divs(d3, ticks)) + 1);
    int16_t d0 = (int16_t)(e.TrackHeading - e.Heading);
    e.ReturnStepHeading = Fx::W(Fx::Divs(d0, ticks));
}

//collision_avoidance_speed_calc ($00A470) do jogador: o ponto 2 adiante na linha de corrida (+$18:
//a principal ou a do box). A rotina inteira, a mesma dos oponentes (OpponentDriver.LineDrive): o
//alvo f08 e o desvio dos carros da frente e de trás mudam o rumo antes de physics_integration
//($A666). Sem isso o jogador da demo sai da linha do original no tick 113 (trace do BizHawk).
void CrashRecovery::DriveAlongLine(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    int16_t d1 = (int16_t)(e.LineW() * 6);
    OpponentDriver::LineDrive(e, race, t, track, track.RacingLineX(e.OnPitLine, d1), track.RacingLineZ(e.OnPitLine, d1),
        track.RacingLineFactor(e.OnPitLine, d1));
}

//physics_integration ($00A666): gira o rumo em direção ao alvo, dividindo a diferença pelo
//número de ticks que faltam para chegar (no mínimo 1; 2 se estiver batendo), e anda com f06.
void CrashRecovery::TurnTowardTarget(Car& e, PhysicsTables& t, int16_t targetX, int16_t targetZ)
{
    int16_t dx = (int16_t)(targetX - e.X);
    if (dx < 0) dx = (int16_t)(-dx);
    int16_t dz = (int16_t)(targetZ - e.Z);
    if (dz < 0) dz = (int16_t)(-dz);
    int d0 = (int16_t)(dx + dz);
    d0 <<= 4;
    int16_t d1 = (int16_t)(e.DisplaySpeed + 1);
    d0 = Fx::Divs(d0, d1);
    int16_t d6 = (int16_t)((int16_t)d0 >> 1);
    if (d6 <= 0)
        d6 = 1;
    else if ((e.CollisionFlags & 0x01) != 0)
        d6 = 2;

    int16_t angle = AngleBetween(e.Z, (int16_t)(-e.X), targetZ, (int16_t)(-targetX), t);
    int delta = (int16_t)(angle - e.MoveHeading);
    delta = Fx::Divs(delta, d6);
    e.MoveHeading = (int16_t)(e.MoveHeading + Fx::W(delta));
    e.Heading = e.MoveHeading;

    int16_t a = (int16_t)(-e.MoveHeading);
    int v = Fx::Muls(Trig::Sine(a), e.DisplaySpeed) >> 8;
    e.X = (int16_t)(e.X + (int16_t)((int16_t)v >> 4));
    a = (int16_t)(-e.MoveHeading);
    v = Fx::Muls(Trig::Cosine(a), e.DisplaySpeed) >> 8;
    e.Z = (int16_t)(e.Z + (int16_t)((int16_t)v >> 4));
}

//ai_steering_calc ($00A7A0): ângulo de (d0, d1) para (d2, d3) pela tangente (d3 - d1) * 256 /
//(d2 - d0) e atan2_calc. Com DIVS estourado, +-$4000 pelo sinal.
int16_t CrashRecovery::AngleBetween(int16_t d0, int16_t d1, int16_t d2, int16_t d3, PhysicsTables& t)
{
    return AngleOfDelta((int16_t)(d2 - d0), (int16_t)(d3 - d1), t);
}

//$00A7A4: o mesmo, com as diferenças já em d2 (x) e d3 (y).
int16_t CrashRecovery::AngleOfDelta(int16_t d2, int16_t d3, PhysicsTables& t)
{
    if (d2 == 0)
    {
        if (d3 > 0) return 0x4000;
        if (d3 < 0) return ((int16_t)0xC000);
        return 0;
    }
    int n = (int)d3 << 8;
    int q = n / d2;
    if (q < INT16_MIN || q > INT16_MAX)
        return d3 < 0 ? ((int16_t)0xC000) : (int16_t)0x4000;
    int16_t r = Atan2((int16_t)q, t);
    if (d2 < 0)
        r = (int16_t)(r + ((int16_t)0x8000));
    return r;
}

//atan2_calc ($008FC8): arco-tangente da razão 8.8 em três faixas (duas tabelas e uma reta),
//resultado em ângulo de 16 bits. O teste de $A2F8 no original compara o valor já trocado por
//$FE (nunca passa), então acima de $517C o resultado é sempre $FE.
int16_t CrashRecovery::Atan2(int d0, PhysicsTables& t)
{
    int d1 = d0 < 0 ? -d0 : d0;
    int r;
    if (d1 < 0x400)
        r = t.atanRange1[((d1 & ~3) >> 1) >> 1];
    else if (d1 < 0xD8F)
        r = t.atanRange2[(((d1 - 0x400) & ~0xF) >> 3) >> 1];
    else if (d1 < 0x517C)
        r = (d1 >> 11) + 0xF4;
    else
        r = 0xFE;
    if (d0 < 0)
        r = -r;
    return (int16_t)(r << 6);
}

} //namespace vrsim
