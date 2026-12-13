//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//Montagem da demo (o tipo, as marchas e o limite de velocidade já vêm de DemoScene.cpp), na
//ordem de $548E..$5584: o jogador no carro 0 do grid da demo ($CDD2 com d0 = d1 = 0: voltas em 0,
//os 16 carros em fila), $BA5E (variante $20, vista 1, o registro 1 do roteiro já na câmera), o
//fade de entrada (C80E bit 6, $5524) e a música $9B mandada direto ao driver ($2080).
void DemoDirector::Init(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    int g = race.Player.CarType * 320 + race.Track * 64;
    e.X = (int16_t)t.demoGrid[g];
    e.Height = (int16_t)t.demoGrid[g + 1];
    e.Z = (int16_t)t.demoGrid[g + 2];
    e.Heading = (int16_t)t.demoGrid[g + 3];
    e.Laps = 0;
    e.LineCrossings = 0;
    RaceTick::PrepareStart(e, race, track);
    CameraDirector::InitCamera(race, t);
    OpponentDriver::InitOpponents(e, race, t, track, t.demoGrid, 0);
    e.PitStopsLeft = 3;                   //$CD04
    //$BA5E
    race.Pipeline.Current = DemoStartOffset;
    race.Demo.ScriptEnd = 0;
    race.Demo.Record = 0;
    race.Camera.RequestedView = 1;
    race.Camera.ViewX4 = 4;
    race.Demo.Blink = 0;
    DemoOverlay::Init(race, t);          //$548E ($CA10) e os contadores de $BA5E
    race.Demo.Curtain = 0;
    race.Demo.ExitFrames = 0;
    e.Position = 1;
    e.TurnFactor = 0x100;
    e.Grip = 0x100;
    race.Player.ManualGearbox = 0;
    race.Demo.CurtainLine = 0x10;
    race.Demo.ScriptStart = t.demoScriptStart[race.Track];
    race.Player.DemoProfile = true;           //$A050, chamada pelo roteiro a cada tick
    ScriptSet(race, t, race.Demo.ScriptStart + 1); //$BCDA com o registro 1
    //$5524
    race.Screen.FadeRate = 1;
    race.Screen.FadeWait = 2;
    race.ModeFlags |= 0x40;
    race.Sound.Direct = 0x9B;           //música da demo ("01. Demonstration")
    race.Screen.Fade = 8;               //a tela começa preta (o fade de saída do título)
    race.Demo.Exit = 0;
    race.Demo.Finished = 0;
    WriteCamera(e, race);               //registros do primeiro quadro
    //No trace do BizHawk o original passa uma vez por $37B6 antes do primeiro tick
    //(quadro 422: C8E2 = 3 com C07A = $20, sem C8AA++ nem o roteiro); a origem exata não foi
    //achada (o núcleo não dá trace da CPU). O carro está parado e longe do cenário, então só o
    //C8E2 muda: a roda-gigante e o barco ficam um passo à frente, como no original.
    SceneryAnimation::Tick(e, race, t);
}

//Um tick da demo. O despacho do jogador ($596A) é o da corrida; na demo só passam as duas
//variantes dela, que montam a câmera ($3126) e o céu ($90A4) por conta própria. start: START
//apertado desde o tick anterior (C86F/C86D bit 7, lido por $BAD4).
void DemoDirector::Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, bool start)
{
    e.OnPitLine = (e.SurfaceFlags & 6) != 0;
    RaceRules::CountTick(race);           //C8AA++ ($55D8)
    OpponentDriver::Tick(race, t, track); //$58C8/$5908/$593C
    if (race.Pipeline.Current == DemoOffset)
        GuidedVariant(e, race, t, track);       //$006394
    else
        StartVariant(e, race, t, track); //$00633A
    SceneryAnimation::Tick(e, race, t);   //$0037B6 ($632E / $6406, com os desenhos das duas variantes)
    RunScript(race, t);                  //$00BC40
    UpdateExit(race, start);             //$00BAD4
    FadeOut(race);                       //$00B6DA
    FadeIn(race);                        //$00B684
}

//Comandos que a demo manda ao driver, um por quadro: a caixa C822 ($21CA, todas as fases) e o
//que foi escrito direto em $850A (a música no começo, $9D no START).
uint8_t DemoDirector::SoundFrame(RaceState& race)
{
    uint8_t sent = race.Sound.PriorityMailbox;
    if (sent != 0)
    {
        race.Sound.PriorityMailbox = 0;
        return sent;
    }
    sent = race.Sound.Direct;
    race.Sound.Direct = 0;
    return sent;
}

//Variante $00633A (C07A = $20): só o primeiro tick, antes de o roteiro passar à $6394. O carro
//assenta, sem acelerador; os oponentes ficam parados neste tick (C26C, OpponentDriver.Tick).
void DemoDirector::StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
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
    CarEffects::UpdateFrames(e, race);             //$009B54
    OpponentsDetail(race);                        //$00877A
    ScrollSky(e, race);                           //$0090A4
    WriteCamera(e, race);                         //$003126
    //$75FE, $71A6, $36DE, $37B6: desenho
}

//Variante $006394 (C07A = $1C): o jogo guia. Pad falso com B (acelera, $C970 = $00100010) e a
//linha de corrida conduzindo (f92 = 2) a cada tick, como a variante do fim ($5E38), com menos
//rotinas: sem direção, drift, batida ($7CD8), fora da pista, voltas nem a troca de vista ($B77C).
//O bit 4 de C30E (o GO) é zerado a cada tick.
void DemoDirector::GuidedVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    race.Input.Pad = 0x10;
    race.Input.Analog = 0;
    race.Input.Buttons = 0;
    race.Input.Shift = 0x10;
    e.GuidedTicks = 2;
    race.Rules.Flags &= ((uint8_t)~0x10);
    PlayerSpeed::SpinFrontWheels(e);         //$00859A
    CarEffects::TickTimers(e);               //$008548
    PlayerSpeed::IntegrateForce(e, race, t); //$009312
    PlayerSpeed::ClampSpeed(e);              //$009B12
    Gearbox::ShiftGears(e, race, t);         //$009182
    PlayerSpeed::ThrottleAndBrake(e, race);  //$00961E
    GroundFollow::Move(e, race, t, track);   //$006F98
    CarContact::CurbBounce(e, race);         //$00A434
    CarDrift::UpdateTilt(e, t);              //$0070AA
    CarEffects::ArmSprayTimers(e, race);     //$007C4E
    track.UpdateReference(e);               //$00714A
    CrashRecovery::UpdateSegmentOffset(e);   //$00764E
    RaceRanking::Update(race);               //$009CCE
    CarEffects::UpdateFrames(e, race);       //$009B54
    OpponentsDetail(race);                  //$00877A
    ScrollSky(e, race);                     //$0090A4
    WriteCamera(e, race);                   //$003126
    //$75FE, $71A6, $36DE, $37B6, $3F86: desenho
}

//$00877A: o detalhe do desenho dos oponentes na demo, como o $86FE sem o degrau de $1C0: mais de
//$1000 escondido; até $1000 longe (3); até $2C0 médio (2); até $140 perto ($8001).
void DemoDirector::OpponentsDetail(RaceState& race)
{
    if (len(race.Cars) <= 1)
        return;
    Car& p = race.Cars[0];
    for (int i = 1; i < len(race.Cars); i++)
    {
        Car& c = race.Cars[i];
        c.DrawDetail = 0;
        int dx = (int16_t)(c.X - p.X); if (dx < 0) dx = -dx;
        if (dx > 0x1000) continue;
        int dz = (int16_t)(c.Z - p.Z); if (dz < 0) dz = -dz;
        if (dz > 0x1000) continue;
        c.DrawDetail = 3;
        if (dx > 0x2C0 || dz > 0x2C0) continue;
        c.DrawDetail = 2;
        if (dx > 0x140 || dz > 0x140) continue;
        c.DrawDetail = ((int16_t)0x8001);
    }
}

//$0090A4: a rolagem do céu na demo, a do $9040 com o ângulo do roteiro (C0B0 x 8, de unidades do
//SH2 para as do 68000).
void DemoDirector::ScrollSky(Car& e, RaceState& race)
{
    int16_t d0 = (int16_t)(race.Demo.CameraHeading << 3);
    d0 = (int16_t)(d0 + e.Heading + e.DriftHeading);
    if (race.Camera.CockpitMounted != 0)
        d0 = (int16_t)(d0 - e.BodyYaw);
    race.Screen.SkyScroll = (int16_t)(d0 >> 6);
}

//$003126: a câmera da demo. Os registros de $2996 (sem o teste do cockpit), com o deslocamento
//lateral C086 em +$02 e os ângulos do roteiro somados aos da câmera; nos carros 1 e 2, a câmera
//fica $E0 mais longe.
void DemoDirector::WriteCamera(Car& e, RaceState& race)
{
    SceneRecord& c = race.Scene;
    c.CameraX = race.Demo.CameraX;
    CameraDirector::WriteOutsideRecords(e, race);
    c.CameraAX = (int16_t)(c.CameraAX + race.Demo.CameraPitch);
    c.CameraAY = (int16_t)(c.CameraAY + race.Demo.CameraHeading);
    c.CameraAZ = (int16_t)(c.CameraAZ + race.Demo.CameraRoll);
    if (race.Player.CarType != 0)
        c.CameraZ = (int16_t)(c.CameraZ + 0xE0);
}

//$00BC40: o roteiro da câmera. Cada registro dura duração + 1 ticks; C8AA conta os ticks dele.
void DemoDirector::RunScript(RaceState& race, PhysicsTables& t)
{
    race.Screen.ViewTop = 0x10;
    race.Screen.ViewBottom = 0xCF;
    race.Demo.BigLogo = 0;
    DemoOverlay::Frame(race);                 //$BE68
    //$A050: os parâmetros do carro 0 a cada tick
    //($898824), iguais aos do Formula, o carro da primeira demo, e C280 = a tabela de perfis da
    //demo (RaceState.Player.DemoProfile, ligado em Init).
    CloseCurtain(race);                 //$BDD6
    std::vector<int>& s = t.demoScript;
    int record = race.Demo.ScriptStart + race.Demo.Record;
    int r = record * ScriptInts;
    switch (s[r])
    {
        case 0:                       //$BCCA: o jogo passa a guiar
            race.Rules.PhaseTicks = 0;
            race.Demo.Ticks = 0;
            race.Pipeline.Current = DemoOffset;
            break;
        case 4:
        case 8:
            ScriptInterpolate(race, s, record); //$BD2A
            break;
        case 0xC:
            ScriptSet(race, t, ScriptPrevious(s, record)); //$BD00: segura o anterior
            break;
        case ScriptEnd:               //$BD9E: sai de $BC40 sem o resto
            race.Demo.ScriptEnd = 1;
            return;
    }
    race.Demo.Blink++;
    race.Demo.PressStart = (uint8_t)((race.Demo.Blink & 8) != 0 ? 1 : 0);
    switch (s[r + 8])                 //o extra, tabela $BC30
    {
        case 1:                       //$BDA8: o "V.R." grande no lugar do 3D, 2 ticks sim, 2 não
            if (race.Demo.Curtain == 0 && (race.Rules.PhaseTicks & 2) != 0)
            {
                race.Screen.ViewTop = -1;
                race.Demo.BigLogo = 9;
            }
            break;
        case 2:                       //$BDC8: as faixas começam a fechar
            if (race.Demo.Curtain == 0)
                race.Demo.Curtain = 1;
            break;
    }
    race.Demo.Ticks--;
    if (race.Demo.Ticks >= 0)
        return;
    race.Demo.Record++;
    race.Rules.PhaseTicks = 0;
    race.Demo.Ticks = (int16_t)s[r + ScriptInts + 1];
}

//O registro anterior que não é um "segura" ($C): de onde parte a interpolação.
int DemoDirector::ScriptPrevious(std::vector<int>& s, int record)
{
    int p = record - 1;
    while (s[p * ScriptInts] == 0xC)
        p--;
    return p;
}

//$BCDA / $BD00: os 6 valores de um registro direto na câmera.
void DemoDirector::ScriptSet(RaceState& race, PhysicsTables& t, int record)
{
    int r = record * ScriptInts + 2;
    std::vector<int>& s = t.demoScript;
    race.Demo.CameraX = (int16_t)s[r];
    race.Camera.Height = (int16_t)s[r + 1];
    race.Camera.Distance = (int16_t)s[r + 2];
    race.Demo.CameraPitch = (int16_t)s[r + 3];
    race.Demo.CameraHeading = (int16_t)s[r + 4];
    race.Demo.CameraRoll = (int16_t)s[r + 5];
}

//$BD2A: anterior + (alvo - anterior) x C8AA / (duração + 1), em words (muls.w / divs.w).
void DemoDirector::ScriptInterpolate(RaceState& race, std::vector<int>& s, int record)
{
    int r = record * ScriptInts;
    int p = ScriptPrevious(s, record) * ScriptInts;
    int d2 = s[r + 1] + 1;
    int d0 = race.Rules.PhaseTicks;
    race.Demo.CameraX = Interpolate(s[p + 2], s[r + 2], d0, d2);
    race.Camera.Height = Interpolate(s[p + 3], s[r + 3], d0, d2);
    race.Camera.Distance = Interpolate(s[p + 4], s[r + 4], d0, d2);
    race.Demo.CameraPitch = Interpolate(s[p + 5], s[r + 5], d0, d2);
    race.Demo.CameraHeading = Interpolate(s[p + 6], s[r + 6], d0, d2);
    race.Demo.CameraRoll = Interpolate(s[p + 7], s[r + 7], d0, d2);
}

int16_t DemoDirector::Interpolate(int previous, int target, int ticks, int duration)
{
    int d1 = (int16_t)(target - previous) * (int16_t)ticks / duration;
    return (int16_t)(d1 + previous);
}

//$00BDD6: as faixas fechando. A cada tick a linha do 3D desce ($BE50) e as duas metades do logo
//(sprites $B e $C, de 320 x 96) aparecem nas faixas, a de cima pela base e a de baixo pelo
//topo; no passo 12 o logo está inteiro e o 3D some.
void DemoDirector::CloseCurtain(RaceState& race)
{
    int step = race.Demo.Curtain;
    if (step == 0)
        return;
    race.Demo.CurtainDrawn = 1;
    if (step >= 12)
    {
        race.Screen.ViewTop = -1;
        return;
    }
    int16_t d0 = (int16_t)(CurtainSteps[step] + 0x10);
    race.Demo.CurtainLine = d0;
    race.Screen.ViewTop = d0;
    race.Screen.ViewBottom = (int16_t)(0xE0 - d0);
    race.Demo.Curtain++;
}

//$00BAD4: a saída. Fim do roteiro (C308): fade de saída e, terminado, o título com a próxima
//pista e carro (DemoFinished = 1). START: as faixas fecham com o logo, o som $9D, 75 ticks
//até o fade de saída e o menu (DemoFinished = 2).
void DemoDirector::UpdateExit(RaceState& race, bool start)
{
    if ((race.ModeFlags & 0x40) != 0)
        return;
    if (race.Demo.Exit == 0)
    {
        if (start)
        {
            race.Screen.FadeRate = 1;
            race.Screen.FadeWait = 0x4B;
            race.ModeFlags |= 0x80;
            race.Demo.Exit = 2;
            race.Overlay.State = DemoOverlay::OverlayOff; //as sobreposições se apagam ($C028)
            if (race.Demo.Curtain == 0)
            {
                race.Demo.Curtain = 1;
                race.Sound.Direct = 0x9D;
                race.Sound.PriorityMailbox = 0xF0;
            }
            if (race.Demo.ExitFrames == 0)
                race.Demo.ExitFrames = 0x3C;
        }
        else if (race.Demo.ScriptEnd != 0)
        {
            race.Sound.PriorityMailbox = 0xF0;
            race.Screen.FadeRate = 1;
            race.Screen.FadeWait = 2;
            race.ModeFlags |= 0x80;
            race.Demo.Exit = 1;
        }
        else
            return;
    }
    if (race.Demo.ExitFrames != 0)
    {
        race.Demo.ExitFrames--;
        if (race.Demo.ExitFrames > 0)
            return;
    }
    if ((race.ModeFlags & 0x80) != 0)
        return;
    //$BBA0: o menu ($8926D2) no START; no fim do roteiro, o título ($894262) e $BBF4 gira a
    //pista (FEB6, 0..4) e, depois das 5, o carro (FEB5, 0..2)
    race.Demo.Finished = (uint8_t)(race.Demo.Exit == 2 ? 2 : 1);
}

//$00B6DA: fade de saída, um passo a cada C809 ticks.
void DemoDirector::FadeOut(RaceState& race)
{
    if ((race.ModeFlags & 0x80) == 0 || --race.Screen.FadeWait != 0)
        return;
    race.Screen.FadeWait = race.Screen.FadeRate;
    race.Screen.Fade = FadeOutSteps[race.Screen.FadeStep];
    if (++race.Screen.FadeStep != 10)
        return;
    race.Screen.FadeStep = 0;           //($4846: a paleta do Mega Drive apagada)
    race.ModeFlags &= ((uint8_t)~0x80);
}

//$00B684: fade de entrada (no primeiro passo, $48EA carrega a paleta do Mega Drive).
void DemoDirector::FadeIn(RaceState& race)
{
    if ((race.ModeFlags & 0x40) == 0 || --race.Screen.FadeWait != 0)
        return;
    race.Screen.FadeWait = race.Screen.FadeRate;
    race.Screen.Fade = FadeInSteps[race.Screen.FadeStep];
    if (++race.Screen.FadeStep != 10)
        return;
    race.Screen.FadeStep = 0;
    race.ModeFlags &= ((uint8_t)~0x40);
}

} //namespace vrsim
