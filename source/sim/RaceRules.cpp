//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//Início da corrida, como a inicialização de $4AFA: relógio e tempo ($D054 -> $D00C), número de
//voltas ($4B4C), voltas do carro: $CDD2 põe -1 nos 16 carros (d1 = -1 em Big Forest), mas
//logo depois zera as do jogador ($CDF8: move.l #0,$902C): em Big Forest o jogador larga no box
//depois da linha e a volta do box já é a volta 1 (cronometrada desde o GO, com o Time Extend 1
//nos checkpoints, como no vídeo de referência; 5 passagens). fAC = 3 e Position = 1 ($CD04),
//variante da largada ($CC98). A RAM e a entidade começam zeradas ($CD92), como os objetos novos
//(RaceState e Car).
void RaceRules::InitRace(Car& e, RaceState& race)
{
    race.Clock.Minutes = 0;
    race.Clock.Seconds = 0xC4;
    race.Clock.Frames = 0xC4;
    race.Clock.TimeLeft = InitialTime[race.Difficulty];
    race.Rules.TotalLaps = 5;
    race.Rules.Flags = 0;
    race.Rules.PhaseTicks = 0;
    race.Rules.Countdown = 0;
    race.Pit.CrewTimer = 0;            //$CDC6
    race.Pit.CrewFrame = -1;           //$CDCA
    race.Rules.Position = 0;             //$5858
    race.Rules.DisplayPosition = 0;
    e.Laps = 0;
    e.LineCrossings = 0;
    e.LapProgress = 0;
    e.PitStopsLeft = 3;
    e.Position = 1;
    race.Pipeline.Current = race.Pipeline.Start;
    SoundMailbox::InitSound(race);                   //$4C42 / $21EE
}

//A passada do 68000 antes do primeiro tick (trace do BizHawk, quadro 1554): o $37B6
//(C8E2 += 3, C008 += 1) e também a classificação ($9CCE) com o $5B64 (C304 e C30C passam a 1 nesse
//quadro; o HUD do tick 1 já mostra "1ST").
void RaceRules::FirstPass(Car& e, RaceState& race, PhysicsTables& t)
{
    RaceRanking::Update(race);
    race.Rules.DisplayPosition = race.Rules.Position;
    SceneryAnimation::Tick(e, race, t);
}

//Começo de cada tick, na fase de quadro que roda o jogo ($4D36, antes das entidades): o
//contador de ticks que a contagem, a largada e as mensagens usam.
void RaceRules::CountTick(RaceState& race)
{
    race.Rules.PhaseTicks++;
}

//$00B09E, chamado a cada quadro (60 por segundo) nas fases do laço da corrida ($4CE2, $4D04,
//$4D22, $4D82), não por tick. C806/C807/C808 = minutos, segundos e quadros DA VOLTA (o $3272
//zera a cada passagem pela linha); segundos e quadros
//contam de $C4 até estourar (60 passos). Cada segundo inteiro tira 1 de C050, fora se o tempo
//acabou, a corrida terminou (C30E bits 0, 1, 5) ou C30D != 0. Só corre com C30E bit 4 (o GO).
void RaceRules::ClockFrame(RaceState& race)
{
    uint8_t d0 = race.Rules.Flags;
    if ((d0 & 0x10) == 0 || race.Clock.Minutes >= 0x3C)
        return;
    race.Clock.Frames++;
    if (race.Clock.Frames != 0)
        return;
    race.Clock.Frames = 0xC4;
    if ((d0 & 0x23) == 0 && race.Clock.Stopped == 0)
        race.Clock.TimeLeft--;
    race.Clock.Seconds++;
    if (race.Clock.Seconds != 0)
        return;
    race.Clock.Seconds = 0xC4;
    race.Clock.Minutes++;
}

//Variante $005D08 (C094): o primeiro segundo, antes da contagem. Sem câmera nem acelerador;
//o carro assenta na pista. Com C8AA = 20, passa ao carro preso (C092) e a contagem começa.
void RaceRules::StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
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
    LapCheck(e, race);                            //$007F50
    RaceRanking::Update(race);                     //$009CCE
    PitStop::PitEntry(e, race);                    //$00AC3E
    OpponentDriver::UpdateDrawDetail(race);        //$0086FE
    CarEffects::UpdateFrames(e, race);             //$009B54; $9040 em Tick
    CheckpointTime(e, race);                      //$0081D8
    //$75FE, $71A6 (desenho); $2984 em Tick
    LapHud(e, race, t);                   //$0031A6
    //$36DE, $37B6, $3F86 (objetos)
    race.Rules.DisplayPosition = race.Rules.Position; //$5D78
    //$5D7E: rotina da tabela $5DC8 por C8A0: em Big Forest a equipe do box ($3C7E); nas outras
    //pistas, as luzes ($3D5A)
    if (race.Track == 0)
        PitStop::CreateCrew(race);
    else
        StartLights(race);
    if (race.Rules.PhaseTicks == 0x14)
    {
        race.Rules.Starting = 0;
        race.Pipeline.Current = race.Pipeline.Held;
        race.Rules.Countdown = 4;
        if (race.Track != 0)
            race.Rules.Countdown = 0x20; //a sequência das luzes ($3D9A)
    }
}

//$003D5A: a cada tick do primeiro segundo das pistas sem box, o painel READY com as
//luzes apagadas (FF6980) e o poste (FF6990), com as posições e os sprites daqui, e a luz (FF69C0,
//tipo 9; o sprite da lista é a luz verde, trocado no $3DA6).
void RaceRules::StartLights(RaceState& race)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    hud[HudList::HudCountdown * HudList::HudRecordBytes] = 9;
    HudList::SetHudLong(hud, HudList::HudCountdown, 4, LightsBoardAt);
    HudList::SetHudLong(hud, HudList::HudCountdown, 8, LightsBoardSprite);
    hud[HudStartLight * HudList::HudRecordBytes] = 9;
    hud[HudList::HudPitStart * HudList::HudRecordBytes] = 9;
    HudList::SetHudLong(hud, HudList::HudPitStart, 4, LightsPostAt);
    HudList::SetHudLong(hud, HudList::HudPitStart, 8, LightsPostSprite);
}

//Variante $005C5A (C092): o carro preso durante a contagem. Sem direção, força nem drift: só o
//acelerador e o freio ($961E, o motor "acelera" parado) e a contagem. No GO (C30E bit 4), o
//pipeline normal assume.
void RaceRules::HeldVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CameraDirector::SelectView(race, t);      //$00B77C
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
    LapCheck(e, race);                     //$007F50
    RaceRanking::Update(race);              //$009CCE
    PitStop::PitEntry(e, race);             //$00AC3E
    OpponentDriver::UpdateDrawDetail(race); //$0086FE
    //$9040: não portada
    CheckpointTime(e, race);               //$0081D8
    Countdown(e, race);                    //$009EC0
    PlayerSpeed::ThrottleAndBrake(e, race); //$00961E
    PitStop::EngineWhileStopped(e, race);   //$00A8F8: o motor sobe com o acelerador, parado
    if ((race.Rules.Flags & 0x10) != 0)
        race.Pipeline.Current = race.Pipeline.Normal;
    LapHud(e, race, t);                   //$0031A6 (depois de $2984, que fica em Tick)
    //$36DE, $37B6: objetos
    if (race.Track == 0)
        PitStop::CrewAnimate(race);             //$003CC4: a equipe do box (só Big Forest)
    race.Rules.DisplayPosition = race.Rules.Position; //$5D00
}

//Variante $005DE0 (C096): o tempo acabou. O carro para onde está (sem força nem posição) e a
//sequência do fim ($4084) segue; depois do cenário, a câmera do fim ($30C6, em PlayerTick).
void RaceRules::TimeOverVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    CrashRecovery::NeutralizeInput(race); //$0049AA (com $C974, que a física não lê)
    CameraDirector::SelectView(race, t);  //$00B77C
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    CarDrift::UpdateTilt(e, t);             //$0070AA
    track.UpdateReference(e);              //$00714A
    CrashRecovery::UpdateSegmentOffset(e);  //$00764E
    LapCheck(e, race);                     //$007F50
    RaceRanking::Update(race);              //$009CCE
    OpponentDriver::UpdateDrawDetail(race); //$0086FE
    //$9040: não portada
    CheckpointTime(e, race); //$0081D8
    EndSequence(e, race, t); //$004084
    LapHud(e, race, t);      //$0031A6
}

//Variante $005E38 (C098): as voltas acabaram. O jogo guia o carro sozinho: pad com B (acelera,
//$C970 = $00100010) e a linha de corrida conduzindo (f92 = 2) a cada tick; depois, o pipeline
//normal sem o tempo extra, a contagem nem o fim ($6C08).
void RaceRules::FinishVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    e.CrashDrawPitch = 0;
    e.BodyYaw = 0;
    e.DrawRoll = 0;
    race.Input.Pad = 0x10;
    race.Input.Analog = 0;
    race.Input.Buttons = 0;
    race.Input.Shift = 0x10;
    CameraDirector::SelectView(race, t);      //$00B77C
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
    //$7F04: não portada
    CarEffects::ArmSprayTimers(e, race);         //$007C4E
    CarDrift::UpdateTilt(e, t);                  //$0070AA
    track.UpdateReference(e);                   //$00714A
    CrashRecovery::UpdateSegmentOffset(e);       //$00764E
    LapCheck(e, race);                          //$007F50
    RaceRanking::Update(race);                   //$009CCE
    OpponentDriver::UpdateDrawDetail(race);      //$0086FE
    CarEffects::UpdateFrames(e, race);           //$009B54; $9040 em Tick
    CarContact::ResolveContacts(e, race, track); //$00ACD4
    EndSequence(e, race, t);                    //$004084
    LapHud(e, race, t);                         //$0031A6
}

//$007F50: voltas e checkpoints pelo índice da linha de corrida (UnusedLineHigh, de 0 a 162 em Big Forest;
//o box usa índices perto da largada). Um salto de mais de 100 entre dois ticks é a linha de
//chegada: para trás tira uma passagem (f2E); para a frente soma, e se as passagens alcançam a
//volta seguinte, a volta fecha. Fora da linha, f28 guarda o maior índice da volta; quando ele
//avança sobre um polígono com o bit 7 de +$18 (C319: os checkpoints, trechos 55 e 110 em Big
//Forest), há tempo extra.
void RaceRules::LapCheck(Car& e, RaceState& race)
{
    int16_t d0 = (int16_t)(e.LineW() - e.PreviousLineW());
    if (d0 > 0x64)
    {
        e.LineCrossings--;
        return;
    }
    if (d0 >= -0x64)
    {
        //$008004
        if (e.Laps != e.LineCrossings || e.LineW() <= e.LapProgress)
            return;
        e.LapProgress = e.LineW();
        if ((race.Player.CenterSurface & 0x80) != 0)
        {
            e.Flags |= 0x4000;
            race.Rules.ExtraTimeMessage = 0x50;
        }
        return;
    }
    e.LineCrossings++;
    e.TargetSpeed = 0x497;
    if ((int16_t)(e.Laps + 1) != e.LineCrossings)
        return;
    race.Rules.LapHud = 4;
    e.Laps++;
    e.LapProgress = 0;
    if (e.PitStopsLeft <= 0 || e.SegmentW() <= 3)
    {
        e.Flags |= 0x4000;
        race.Rules.ExtraTimeMessage = 0x50;
        race.Rules.PhaseTicks = 0;
    }
    int8_t last = (int8_t)(race.Rules.TotalLaps - 1);
    int8_t laps = (int8_t)e.Laps;
    if (last >= laps)
    {
        //$007FEE: a última volta começa
        if (last == laps && (uint16_t)e.SegmentW() < 0x64)
            race.Sound.Request = 0xBE;
        return;
    }
    race.Rules.Flags |= 0x20;
    if ((race.ModeFlags & 0x20) != 0)
    {
        e.Flags |= 0x4000;
        race.Rules.ExtraTimeMessage = 0x50;
        race.Rules.PhaseTicks = 0;
        return;
    }
    //$007FDA
    e.Flags = (int16_t)(e.Flags & ~0x4000);
    race.Rules.ExtraTimeMessage = 0;
    race.Rules.LapHud = 0;
}

//$0081D8: com o pedido do $7F50 (f02 bit 14), soma o tempo extra da tabela $81C0 e pede o som do
//checkpoint ($BF, se não for o da última volta). Depois conta a mensagem (C04E, 80 ticks):
//FF6960 = 1 a cada 4 ticks (C8AB bit 2) faz o texto piscar; no tick 60, o locutor da volta.
void RaceRules::CheckpointTime(Car& e, RaceState& race)
{
    if ((e.Flags & 0x4000) != 0)
    {
        e.Flags = (int16_t)(e.Flags & ~0x4000);
        race.Clock.TimeLeft += ExtraTime[race.Player.CarType4 * 2 + race.Track];
        race.Rules.PhaseTicks = 0;
        if (race.Sound.Request != 0xBE)
            race.Sound.Request = 0xBF;
    }
    if (race.Rules.ExtraTimeMessage == 0)
        return;
    uint8_t visible = 0;
    race.Rules.ExtraTimeMessage--;
    if (race.Rules.ExtraTimeMessage != 0 && (race.Rules.PhaseTicks & 0x04) == 0)
        visible = 1;
    race.Hud.ExtraTimeMessage = visible;
    if (race.Rules.LapHud != 0 || race.Rules.ExtraTimeMessage != 0x3C)
        return;
    if ((e.Flags & 0x0200) != 0)
    {
        e.Flags = (int16_t)(e.Flags & ~0x0200);
        return;
    }
    //com f2C = -1 (só depois de passar a linha de ré) o original lê o byte antes da tabela, $75,
    //que o driver ignora (comandos abaixo de $81)
    race.Sound.Mailbox = e.Laps < 0 ? (uint8_t)0x75 : LapSound[e.Laps > 5 ? 5 : e.Laps];
}

//$009EC0: a contagem da largada, por fases em C8AC (x 4), com o tempo de cada uma em ticks
//(C8AA). As fases caem uma na outra no mesmo tick quando o tempo acaba:
//  $04: zera C8AA; $08: 60 ticks (3 s), mostra "3" (som $C0); $0C: 20 ticks, "2" ($C1);
//  $10: 20 ticks, "1" ($C2); $14: 20 ticks, "GO" ($C3) e o relógio liga (C30E bit 4);
//  $18: "GO" pisca 60 ticks (o som $82 da largada no tick 5) e some; $1C: fim.
//FF6980/FF6988/FF6990 são os slots do HUD (o sinal e as luzes); aqui viram CountdownSign e
//CountdownBlink para a apresentação. O gerador de números para as luzes ($A034) não é portado.
void RaceRules::Countdown(Car& e, RaceState& race)
{
    switch (race.Rules.Countdown)
    {
        case 0x04:
            e.PitTicks = 0;           //o contador dos mecânicos
            race.Rules.PhaseTicks = 0;
            race.Hud.PitStart = 1;
            race.Rules.Countdown += 4;
            [[fallthrough]];
        case 0x08:
            if (race.Rules.PhaseTicks < 0x3C) { PitStartBlink(e, race); return; }
            race.Rules.Countdown += 4;
            race.Rules.PhaseTicks = 0;
            race.Hud.CountdownSign = 3;
            race.Sound.Request = 0xC0;
            [[fallthrough]];
        case 0x0C:
            if (race.Rules.PhaseTicks < 0x14) { PitStartBlink(e, race); return; }
            race.Rules.Countdown += 4;
            race.Rules.PhaseTicks = 0;
            race.Hud.CountdownSign = 2;
            race.Sound.Request = 0xC1;
            [[fallthrough]];
        case 0x10:
            if (race.Rules.PhaseTicks < 0x14) { PitStartBlink(e, race); return; }
            race.Rules.Countdown += 4;
            race.Rules.PhaseTicks = 0;
            race.Hud.CountdownSign = 1;
            race.Sound.Request = 0xC2;
            [[fallthrough]];
        case 0x14:
            if (race.Rules.PhaseTicks < 0x14) { PitStartBlink(e, race); return; }
            race.Rules.Countdown += 4;
            race.Rules.PhaseTicks = 0;
            race.Hud.PitStart = 0;
            race.Hud.CountdownSign = 4;
            race.Rules.Flags |= 0x10;
            race.Sound.Request = 0xC3;
            [[fallthrough]];
        case 0x18:
            if (race.Rules.PhaseTicks == 5)
                race.Sound.Mailbox = (uint8_t)((race.ModeFlags & 0x20) != 0 ? 0x93 : 0x82);
            race.Pit.CrewFrame = 0;       //$9FD8
            if (race.Pipeline.ReverseReturn == 0)
            {
                race.Hud.CountdownBlink = (uint8_t)((race.Rules.PhaseTicks & 0x04) != 0 ? 0 : 1);
                if (race.Rules.PhaseTicks < 0x3C)
                {
                    PitStop::CrewProgress(e, race); //BLT $A034
                    return;
                }
            }
            race.Rules.Countdown += 4;
            PitStop::RemoveCrew(race);             //$A000: a equipe some no fim do "GO"
            race.Hud.CountdownSign = 0;
            race.Hud.CountdownBlink = 0;
            return;
        //As luzes das pistas sem box ($3D9A..$3E08), uma fase por tick:
        case 0x20:                       //$3D9A
            race.Rules.PhaseTicks = 0;
            race.Rules.Countdown += 4;
            return;
        case 0x24:                       //$3DA6: a luz vermelha (som $A6)
            if (race.Rules.PhaseTicks <= 0x14) return;
            race.Hud.Sprites[HudStartLight * HudList::HudRecordBytes] = 9;
            HudList::SetHudLong(race.Hud.Sprites, HudStartLight, 8, LightRedSprite);
            race.Rules.PhaseTicks = 0;
            race.Sound.Request = 0xA6;
            race.Rules.Countdown += 4;
            return;
        case 0x28:                       //$3DD4: a verde (som $A7) e o relógio liga
            if (race.Rules.PhaseTicks <= 0x14) return;
            HudList::SetHudLong(race.Hud.Sprites, HudStartLight, 8, LightGreenSprite);
            HudList::SetHudLong(race.Hud.Sprites, HudList::HudPitStart, 8, PostGreenSprite);
            race.Rules.PhaseTicks = 0;
            race.Sound.Request = 0xA7;
            race.Rules.Flags |= 0x10;
            race.Rules.Countdown += 4;
            return;
        case 0x2C:                       //$3E08: a música da pista e, depois de $28 ticks, as luzes somem
            if (race.Rules.PhaseTicks == 0x0A)
            {
                int track = race.Track;
                race.Sound.Mailbox = track >= 0 && track < len(TrackMusic) ? TrackMusic[track] : (uint8_t)0;
                if ((race.ModeFlags & 0x20) != 0)
                    race.Sound.Mailbox = 0x93;
            }
            if (race.Rules.PhaseTicks <= 0x28) return;
            race.Rules.PhaseTicks = 0;
            race.Rules.Countdown = 0;
            race.Hud.Sprites[HudList::HudCountdown * HudList::HudRecordBytes] = 0;
            race.Hud.Sprites[HudList::HudPitStart * HudList::HudRecordBytes] = 0;
            race.Hud.Sprites[HudStartLight * HudList::HudRecordBytes] = 0;
            return;
    }
}

//$00A022: nas fases de espera, o letreiro "PIT START" pisca (FF6990 = C8AB bit 2) e os mecânicos
//andam ($A034).
void RaceRules::PitStartBlink(Car& e, RaceState& race)
{
    race.Hud.PitStart = (uint8_t)((race.Rules.PhaseTicks & 0x04) != 0 ? 1 : 0);
    race.Hud.CountdownBlink = 1;
    PitStop::CrewProgress(e, race);
}

//$0031A6 (1 jogador; $337A é o de 2): a linha do tempo de volta, por estados em C305 (x 4).
//  $04 ($3272): grava a volta no buffer $C200 (C806 = minutos, C807/C808 - $C4 = segundos e
//       quadros) e zera o relógio; acende a linha f2C - 1 (C258) e o tempo do centro (FF6950 = 3);
//       ajusta ($B2E4) e escreve ($B422) o tempo do registro f2C - 1 do buffer na linha e no centro;
//       confere a melhor volta com o long recém-gravado: "BEST LAP" e a fonte de destaque na
//       linha (C307), senão "LAP TIME" (FF6948); acende FF6940; vai a $0C..$18 (C8AB & 3)
//  $08..$14 ($31DE): acende e avança; $18..$20 ($322A): apaga e avança (o pisca, enquanto C04E)
//  $24 ($3204): no 2º ciclo (C308), a voz da volta; volta ao pisca
//  sem C04E ($3250): a linha fica acesa, a mensagem do centro apaga e C305 = 0
//A linha f2C - 1 é o endereço FF68D0 + (f2C - 1) x 16, escrito mesmo fora das 5 linhas (como na ROM).
void RaceRules::LapHud(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    switch (race.Rules.LapHud)
    {
        case 0x04:
        {
            race.Laps.VoiceCycles = 2;
            race.Laps.BlinkRow = e.Laps - 1;
            SetRow(race, 2);
            hud[HudList::HudLapTime * HudList::HudRecordBytes] = 3;
            int n = race.Laps.Count < len(race.Laps.Times) ? race.Laps.Count : len(race.Laps.Times) - 1;
            race.Laps.Times[n] = HudList::LapClockBcd(race, t);
            race.Laps.Count = n + 1;
            race.Clock.Minutes = 0;
            race.Clock.Seconds = 0xC4;
            race.Clock.Frames = 0xC4;
            HudList::AdjustLapTime(e, race, t, e.Laps - 1); //JSR $88B2E4
            HudList::LapTimeToRow(race, e.Laps - 1);        //JSR $88B422
            int time = race.Laps.Times[n];
            HudList::SetHudLong(hud, HudList::HudLapMessage, 8, HudList::LapTimeSprite);
            race.Laps.NewBest = 0;
            if (time < race.Laps.Best)
            {
                race.Laps.Best = time;
                hud[HudList::HudLapRow * HudList::HudRecordBytes + 1 + race.Laps.BestRow] = 0;
                race.Laps.BestRow = (uint8_t)((e.Laps - 1) << 4);
                hud[HudList::HudLapRow * HudList::HudRecordBytes + 1 + race.Laps.BestRow] = 1;
                HudList::SetHudLong(hud, HudList::HudLapMessage, 8, HudList::BestLapSprite);
                race.Laps.NewBest = 1;
            }
            hud[HudList::HudLapMessage * HudList::HudRecordBytes] = 1;
            race.Rules.LapHud = (uint8_t)(0x0C + (race.Rules.PhaseTicks & 3) * 4);
            return;
        }
        case 0x08: case 0x0C: case 0x10: case 0x14:
            if (race.Rules.ExtraTimeMessage == 0) { LapHudEnd(race); return; }
            SetRow(race, 2);
            hud[HudList::HudLapTime * HudList::HudRecordBytes] = 3;
            hud[HudList::HudLapMessage * HudList::HudRecordBytes] = 1;
            race.Rules.LapHud += 4;
            return;
        case 0x24:
            race.Laps.VoiceCycles--;
            if (race.Laps.VoiceCycles == 0 && race.Pipeline.PitStop != race.Pipeline.Current)
                race.Sound.Mailbox = LapVoice[e.Laps < 0 ? 0 : (e.Laps > 7 ? 7 : e.Laps)];
            race.Rules.LapHud = 4;
            [[fallthrough]];
        case 0x18: case 0x1C: case 0x20:
            if (race.Rules.ExtraTimeMessage == 0) { LapHudEnd(race); return; }
            SetRow(race, 0);
            hud[HudList::HudLapMessage * HudList::HudRecordBytes] = 0;
            hud[HudList::HudLapTime * HudList::HudRecordBytes] = 0;
            race.Rules.LapHud += 4;
            return;
        case 0x28:
            LapHudEnd(race);
            return;
    }
}

//$003250
void RaceRules::LapHudEnd(RaceState& race)
{
    SetRow(race, 2);
    race.Hud.Sprites[HudList::HudLapMessage * HudList::HudRecordBytes] = 0;
    race.Hud.Sprites[HudList::HudLapTime * HudList::HudRecordBytes] = 0;
    race.Rules.LapHud = 0;
}

//O tipo da linha C258 (2 = acesa, 0 = apagada).
void RaceRules::SetRow(RaceState& race, uint8_t value)
{
    int record = HudList::HudLapRow + race.Laps.BlinkRow;
    if (record >= 0 && record < HudList::HudRecords)
        race.Hud.Sprites[record * HudList::HudRecordBytes] = value;
}

void RaceRules::EndSequence(Car& e, RaceState& race, PhysicsTables& t)
{
    race.Camera.RequestedView = 1;
    switch (race.Rules.EndSequence >> 2)
    {
        case 0: //$40C8
            race.Rules.Starting = 1;
            if (race.Clock.TimeLeft == -1)
                race.Clock.TimeLeft = 0;
            race.Hud.ExtraTimeMessage = 0;
            race.Hud.PitSign = 0;
            race.Sound.PriorityMailbox = 0xF3;
            StartEndText(race, 1);                    //"GOAL"
            race.Rules.EndSequence += 4;
            FinalLap(e, race, t);                     //JMP $00B1B8
            break;
        case 1: //$412E
            race.Sound.Mailbox = 0x96;                 //Get Goal
            race.Rules.EndSequence += 4;
            break;
        case 2: //$413A
        case 7: //$4300
            race.Hud.EndSpriteScale += 8;
            race.Hud.EndZ = race.Hud.EndSpriteScale;
            race.Hud.EndY += 2;
            race.Hud.EndAngle += 0x1C0;
            if (race.Hud.EndSpriteScale == 0x100)
            {
                race.Rules.EndSequence += 4;
                race.Rules.PhaseTicks = 0;
            }
            break;
        case 3: //$4168
            if (race.Rules.PhaseTicks == 0x3C)
            {
                race.Rules.EndSequence += 4;
                race.Rules.PhaseTicks = 0;
            }
            break;
        case 4: //$417C
            if (race.Rules.PhaseTicks != 0x15)
                break;
            race.Pipeline.Current = race.Pipeline.TimeOver;   //o carro para
            race.Rules.EndSequence += 4;
            race.Hud.EndSprite = 0;
            break;
        case 5: //$41E4
            race.Rules.Starting = 1;
            race.Sound.PriorityMailbox = 0xF3;
            if ((race.Rules.Flags & 0x20) == 0)
                FinalLap(e, race, t);         //$00B1B8
            HudList::ShowResultBoard(race, t); //$88CA20 e $4202..$4272
            race.Hud.EndSpriteScale = 0x40;
            race.Rules.EndSequence += 4;
            break;
        case 6: //$42BA
            if (race.Rules.PhaseTicks <= 0x14)
                break;
            race.Sound.Mailbox = 0x95;                 //Game Over
            race.Rules.HudSlide = 0;
            race.Rules.EndSequence += 4;
            race.Rules.PhaseTicks = 0;
            StartEndText(race, 2);                    //"GAME OVER"
            break;
        case 8: //$432E
            if (race.Rules.PhaseTicks != 0x3C)
                break;
            race.Rules.EndSequence += 4;
            race.Rules.PhaseTicks = 0;
            race.Hud.EndSprite = 0;
            break;
        case 9: //$434A
            if (race.Rules.HudSlide <= 0x0A)
            {
                race.Rules.HudSlide++;
                HudList::SlideBoard(race);
                break;
            }
            race.Rules.EndSequence += 4;
            race.Rules.PhaseTicks = 0;
            break;
        case 10: //$4390
            if (race.Rules.PhaseTicks != 0x28)
                break;
            race.Rules.EndSequence += 4;
            race.Rules.PhaseTicks = 0;
            race.Screen.FadeRate = 1;                    //o fade de saída ($B6DA), um passo por tick
            race.Screen.FadeWait = 1;
            race.ModeFlags |= 0x80;
            break;
        case 11: //$43BC
            if ((race.ModeFlags & 0x80) != 0)
                break;
            race.Sound.PriorityMailbox = 0xF3;
            race.Rules.EndSequence += 4;
            break;
    }
}

//$40C8 / $42BA: o registro FF6754 do texto 3D do fim ("GOAL" = 1, "GAME OVER" = 2): longe ($40),
//abaixo (-32) e girado ($F600); C25C acompanha a distância.
void RaceRules::StartEndText(RaceState& race, uint8_t text)
{
    race.Hud.EndY = -32;
    race.Hud.EndZ = 0x40;
    race.Hud.EndAngle = ((int16_t)0xF600);
    race.Hud.EndSprite = text;
    race.Hud.EndSpriteScale = 0x40;
}

//$00B1B8, primeiro estado da sequência do fim ($4084, C07C = 0, pelo $40C8): a última volta,
//que o $7F50 não manda ao $3272 (zera C305 ao fechar a corrida). Vai ao índice f2C do buffer
//(5 vira 4), com o ajuste fino ($B2EC), à linha do mesmo índice e ao centro ($B422), e conta para
//a melhor volta (o registro 4 do buffer, C210) só com as 5 voltas: a fonte de destaque passa à
//última linha (FF6911) e C307 = $50. Antes da melhor volta, o total das 5 linhas ($B260, C260).
void RaceRules::FinalLap(Car& e, RaceState& race, PhysicsTables& t)
{
    int n = e.Laps == 5 ? 4 : e.Laps;
    if (n < 0 || n >= len(race.Laps.Times))
        return;
    race.Laps.Times[n] = HudList::LapClockBcd(race, t);
    if (race.Laps.Count < n + 1)
        race.Laps.Count = n + 1;
    HudList::AdjustLapTime(e, race, t, n);
    HudList::LapTimeToRow(race, n);
    HudList::TotalTime(race, 5);                       //$B21E: $B260 com d3 = 3 (5 voltas)
    if (e.Laps != 5)
        return;
    int time = race.Laps.Times[4];
    if (time >= race.Laps.Best)
        return;
    race.Laps.Best = time;
    race.Hud.Sprites[HudList::HudLapRow * HudList::HudRecordBytes + 1 + race.Laps.BestRow] = 0;
    race.Laps.BestRow = 0x50;
    race.Hud.Sprites[(HudList::HudLapRow + 4) * HudList::HudRecordBytes + 1] = 1;
}

//$0043D0, o estado 12 da sequência do fim, antes da NAME ENTRY ($88FB98): sem as 5 voltas (C30E
//bit 5), o total vira 60'00"000 e a volta incompleta (o registro f2C do buffer, que o $B1B8 gravou)
//é zerada, para nada entrar no ranking nem na melhor volta: um GAME OVER na 1ª volta não entra no
//ranking (no original, A014 = 0).
void RaceRules::DiscardUnfinishedRace(Car& e, RaceState& race)
{
    if ((race.Rules.Flags & 0x20) != 0)
        return;
    race.Laps.Total = RecordBook::NoTime;
    int n = e.Laps;
    if (n >= 0 && n < len(race.Laps.Times))
        race.Laps.Times[n] = 0;
}

//$006C08, no fim do pipeline normal e das voltas à pista (JMP depois de $5B64): com o tempo
//esgotado ou as voltas cumpridas (C30E bits 0 e 5), o relógio para e, nas voltas cumpridas, a
//variante passa a $5E38. Senão, $6C26: tempo negativo = fim do tempo (bit 0, variante $5DE0).
void RaceRules::RaceEnd(RaceState& race)
{
    uint8_t d0 = (uint8_t)(race.Rules.Flags & 0x21);
    if (d0 != 0)
    {
        race.Rules.Flags = (uint8_t)(race.Rules.Flags & ~0x10);
        if ((d0 & 0x20) != 0)
            race.Pipeline.Current = race.Pipeline.End;
        return;
    }
    if (race.Clock.TimeLeft >= 0)
        return;
    race.Rules.Flags |= 0x01;
    race.Pipeline.Current = race.Pipeline.TimeOver;
    race.Rules.EndSequence = 0x14;
    race.Clock.TimeLeft = 0;
}

} //namespace vrsim
