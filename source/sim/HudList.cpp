//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//$C9B6 (a cópia da lista) e o resto da preparação da corrida ($4B20..$4B46): a marcha só no câmbio
//manual ($CA4C), o nome da pista ($D054) e a escala do conta-giros do tipo de carro ($CAD0).
void HudList::InitHud(RaceState& race, PhysicsTables& t)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    std::vector<int>* recordsp = race.Replay.Active && !cs::IsNull(t.hudReplayRecords) ? &t.hudReplayRecords : &t.hudRecords; //$C9BC
    if (TimeAttackRules::IsActive(race) && !cs::IsNull(t.hudTimeAttackRecords))
        recordsp = &t.hudTimeAttackRecords;                                                         //$CA00
    std::vector<int>& records = *recordsp;
    if (!cs::IsNull(records))
        for (int i = 0; i < len(hud) && i < len(records); i++)
            hud[i] = (uint8_t)records[i];
    if (race.Player.ManualGearbox != 0)
    {
        hud[18 * HudRecordBytes] = 4;
        hud[8 * HudRecordBytes] = 1;
        hud[26 * HudRecordBytes] = 1;
    }
    if (!cs::IsNull(t.hudTrackNames) && race.Track >= 0 && race.Track < len(t.hudTrackNames))
        SetHudLong(hud, 6, 8, t.hudTrackNames[race.Track]);
    int type = race.Player.CarType4 >> 2;
    if (!cs::IsNull(t.hudTachSprites) && type >= 0 && type < len(t.hudTachSprites))
        SetHudLong(hud, 5, 8, t.hudTachSprites[type]);
    race.Laps.BestRow = 0;
    race.Laps.BlinkRow = 0;
    race.Hud.Needle = 0x800;
    race.Hud.NeedleShown = 1;  //$CAD0 ($884920 copia o registro do ponteiro, +0 = 1)
    race.Hud.MapShown = 1;     //$CBCA
    race.Hud.ResultBoard = false;
}

//$CA20 (chamada pelo $41E4, estado 5 da sequência do fim) e $4202..$4272: o placar. A lista recebe
//os 8 registros de $898E80 (0 RESULT, 1 o sufixo, 2 e 3 os dígitos da colocação, 4 TOTAL TIME,
//5 BEST LAP, 6 e 7 os dois tempos; tipos 7 sprite de linhas, A sprite cru e 8 linha de tempo, os
//três com o x no +2, que o $434A desliza), os outros 24 se apagam (só o tipo) e somem o ponteiro
//(FF6740) e o mapa (FF672C). Depois: a colocação C30C em dígitos de $8997C4 (acima de 9, o "1" das
//dezenas no registro 3), o sufixo de $899780, o tempo total (C260) e a melhor volta (C254, se houver).
void HudList::ShowResultBoard(RaceState& race, PhysicsTables& t)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    if (!cs::IsNull(t.hudBoardRecords))
        for (int i = 0; i < len(t.hudBoardRecords) && i < len(hud); i++)
            hud[i] = (uint8_t)t.hudBoardRecords[i];
    for (int i = HudBoardRecords; i < HudRecords; i++)
        hud[i * HudRecordBytes] = 0;
    race.Hud.NeedleShown = 0;
    race.Hud.MapShown = 0;
    race.Hud.ResultBoard = true;
    int position = race.Rules.DisplayPosition, digit = position;
    if (digit > 9)
    {
        hud[3 * HudRecordBytes] = 7;
        SetHudLong(hud, 3, 8, BoardTensSprite);
        digit -= 10;
    }
    hud[2 * HudRecordBytes] = 7;
    if (!cs::IsNull(t.hudBoardDigits) && digit >= 0 && digit < len(t.hudBoardDigits))
        SetHudLong(hud, 2, 8, t.hudBoardDigits[digit]);
    if (!cs::IsNull(t.hudBoardSuffixes) && position < len(t.hudBoardSuffixes))
        SetHudLong(hud, 1, 8, t.hudBoardSuffixes[position]);
    BoardTime(hud, 6, race.Laps.Total);
    if (race.Laps.Best != 0x61000000)
        BoardTime(hud, 7, race.Laps.Best);
}

//$434A: um passo da entrada do placar, 30 pixels para a esquerda nos 8 registros.
void HudList::SlideBoard(RaceState& race)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    for (int i = 0; i < HudBoardRecords; i++)
    {
        int a = i * HudRecordBytes + 2;
        int x = (int16_t)(hud[a] << 8 | hud[a + 1]) - BoardSlide;
        hud[a] = (uint8_t)(x >> 8);
        hud[a + 1] = (uint8_t)x;
    }
}

//$4280: um tempo BCD (minutos, segundos, word dos milésimos) nos bytes 9..15 do registro, um dígito
//por byte (os bytes 10..15 com AND $0F, como o $42AA/$42B0).
void HudList::BoardTime(std::vector<uint8_t>& hud, int record, int time)
{
    int a = record * HudRecordBytes;
    int minutes = (time >> 24) & 0xFF, seconds = (time >> 16) & 0xFF, ms = time & 0xFFFF;
    hud[a + 10] = (uint8_t)(minutes & 0x0F);
    hud[a + 9] = (uint8_t)(minutes >> 4);
    hud[a + 12] = (uint8_t)(seconds & 0x0F);
    hud[a + 11] = (uint8_t)((seconds >> 4) & 0x0F);
    hud[a + 15] = (uint8_t)(ms & 0x0F);
    hud[a + 14] = (uint8_t)((ms >> 4) & 0x0F);
    hud[a + 13] = (uint8_t)((ms >> 8) & 0x0F);
}

//$B260 (d3 = 3, pelo $B21E; 18 no Time Attack, $B25E): o tempo total em C260, a soma em BCD das
//d3 + 2 primeiras linhas do buffer C200 (5 ou 20).
//Milésimos: centena num byte e dezena/unidade no outro, "vai um" em 1000 ($B28A, ORI #$10,CCR).
//Segundos: passando de 99 o "vai um" vai aos minutos e somam-se $40 (100 + s - 60, $B2A0); de 60
//para cima, -60 e um minuto a mais ($B2AA). Minutos acima de 99 ou o total de 60 minutos ou mais
//viram 60'00"000 ($B2C2).
void HudList::TotalTime(RaceState& race, int count)
{
    std::vector<int>& laps = race.Laps.Times;
    int first = laps[0];
    int minutes = (first >> 24) & 0xFF, seconds = (first >> 16) & 0xFF;
    int hundreds = (first >> 8) & 0xFF, units = first & 0xFF;
    bool overflow = false;
    for (int i = 1; i < count && i < len(laps) && !overflow; i++)
    {
        int lap = laps[i], carry, borrow;
        units = AddBcd(units, lap & 0xFF, 0, carry);
        hundreds = AddBcd(hundreds, (lap >> 8) & 0xFF, carry, carry);
        if (hundreds >= 0x10)
        {
            hundreds -= 0x10;
            carry = 1;
        }
        seconds = AddBcd(seconds, (lap >> 16) & 0xFF, carry, carry);
        bool secondsCarry = carry != 0;
        minutes = AddBcd(minutes, (lap >> 24) & 0xFF, carry, carry);
        if (carry != 0)
        {
            overflow = true;
            break;
        }
        if (secondsCarry)
            seconds += 0x40;
        if (seconds >= 0x60)
        {
            seconds = SubBcd(seconds, 0x60, 0, borrow);
            minutes = AddBcd(minutes, 1, 0, carry);
            overflow = carry != 0;
        }
    }
    race.Laps.Total = overflow || minutes >= 0x60 ? 0x60000000
        : (minutes << 24) | (seconds << 16) | (hundreds << 8) | units;
}

//ABCD: a + b + vai um, em BCD (um byte), com o vai um de saída.
int HudList::AddBcd(int a, int b, int carryIn, int& carryOut)
{
    int lo = (a & 0x0F) + (b & 0x0F) + carryIn;
    int hi = (a >> 4) + (b >> 4);
    if (lo > 9)
    {
        lo -= 10;
        hi++;
    }
    carryOut = 0;
    if (hi > 9)
    {
        hi -= 10;
        carryOut = 1;
    }
    return (hi << 4) | lo;
}

//O que a fase de quadro do tick ($4D1A) e a anterior ($4CDA) escrevem antes das entidades: o
//relógio da volta na linha atual ($B144), a velocidade ($B504), o tempo ($B4DC), a colocação
//($B522), o ponteiro ($B02C) e a marcha ($B632). Usam o estado do tick anterior. O laço do replay
//($885618) não chama os dois relógios ($B144, $B4DC).
void HudList::HudFrame(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    if (!race.Replay.Active)
        LapClockRow(e, race, t, hud); //$00B144
    int speed = Bcd(e.Speed);         //$00B504
    hud[12 * HudRecordBytes + 8] = 0;
    hud[12 * HudRecordBytes + 9] = (uint8_t)(speed >> 8);
    HudDigits(hud, 12 * HudRecordBytes + 10, speed);
    if (!race.Replay.Active)
        HudDigits(hud, 11 * HudRecordBytes + 10, Bcd(race.Clock.TimeLeft < 0 ? 0 : race.Clock.TimeLeft)); //$00B4DC
    int position = race.Rules.DisplayPosition;                         //$00B522
    if (!cs::IsNull(t.hudSuffixes) && position < len(t.hudSuffixes))
        SetHudLong(hud, 10, 8, t.hudSuffixes[position]);
    HudDigits(hud, 9 * HudRecordBytes + 10, Bcd(position));
    race.Hud.Needle = NeedleAngle(e.SmoothedGearSpeed);              //$00B02C
    if (race.Player.ManualGearbox != 0)                                 //$00B632
        hud[18 * HudRecordBytes + 11] = (uint8_t)(e.Gear + 1);
}

//Os registros que a lógica do tick liga e apaga (o pisca do tempo extra, do PIT START e do pit
//stop, a contagem): a lógica guarda o estado em campos próprios (RaceRules.cpp, PitStop.cpp)
//e aqui ele vai para a lista, como os MOVE.B do original para FF6960/FF6970/FF6980/FF6990.
void HudList::HudSync(RaceState& race)
{
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    hud[HudExtend * HudRecordBytes] = race.Hud.ExtraTimeMessage;
    hud[HudPitWork * HudRecordBytes] = race.Hud.PitSign;
    //Nas pistas sem box os registros 24 e 25 são das luzes, escritos direto ($3D5A..$3E08)
    if (race.Track != 0)
        return;
    hud[HudPitStart * HudRecordBytes] = race.Hud.PitStart;
    int sign = race.Hud.CountdownSign;
    if (sign > 0 && sign < len(CountdownSprites))
        SetHudLong(hud, HudCountdown, 8, CountdownSprites[sign]);
    hud[HudCountdown * HudRecordBytes] = (uint8_t)(sign != 0 && race.Hud.CountdownBlink != 0 ? 9 : 0);
}

//$00B144: com o relógio correndo (sem o fim do tempo nem as voltas cumpridas), acende a linha f2C
//e escreve nela minutos, segundos (BCD de $899884) e os milésimos da tabela $89980C.
void HudList::LapClockRow(Car& e, RaceState& race, PhysicsTables& t, std::vector<uint8_t>& hud)
{
    if ((race.Rules.Flags & 0x21) != 0)
        return;
    ClockToRow(race, t, hud, HudLapRow + e.Laps);
}

//$00B15E: acende o registro (tipo 2) e escreve nele o relógio da volta.
void HudList::ClockToRow(RaceState& race, PhysicsTables& t, std::vector<uint8_t>& hud, int record)
{
    if (record < 0 || record >= HudRecords)
        return;
    int a = record * HudRecordBytes;
    hud[a] = 2;
    HudDigits(hud, a + 9, Bcd(race.Clock.Minutes));
    HudDigits(hud, a + 11, Bcd((uint8_t)(race.Clock.Seconds - 0xC4)));
    int ms = FrameMilliseconds(t, (uint8_t)(race.Clock.Frames - 0xC4));
    hud[a + 13] = (uint8_t)(ms >> 8);
    HudDigits(hud, a + 14, ms);
}

//$00B06A: rotação do motor (f7E) -> ângulo do ponteiro, de $800 (6000) a $1000 ($2000 por volta).
int16_t HudList::NeedleAngle(int rpm)
{
    int d0 = rpm - 0x1770;
    if (d0 < 0)
        d0 = 0;
    if (d0 > 0x2AF8)
        d0 = 0x2AF8;
    d0 >>= 3;
    d0 += d0 >> 1;
    if (d0 > 0x800)
        d0 = 0x800;
    return (int16_t)(d0 + 0x800);
}

//$00B2E4 / $00B2EC: o ajuste fino do tempo da volta pela posição dentro do tick: subtrai, em BCD,
//min(50, ($B2D8[pista] + fE2) x 800 / f06) dos milésimos do registro index do buffer $C200, com o
//empréstimo passando aos segundos (60 -> 59) e aos minutos (no máximo 59). Nada com 60 minutos
//ou mais, avanço negativo ou f06 zerada.
void HudList::AdjustLapTime(Car& e, RaceState& race, PhysicsTables& t, int index)
{
    if (index < 0 || index >= len(race.Laps.Times))
        return;
    int track = race.Track;
    int base0 = !cs::IsNull(t.lapAdjust) && track >= 0 && track < len(t.lapAdjust) ? t.lapAdjust[track] : 0;
    race.Laps.Times[index] = AdjustTime(e, race.Laps.Times[index], base0);
}

//$00B304: o núcleo do ajuste, com a base da pista; também o das parciais do Time Attack ($B386).
int HudList::AdjustTime(Car& e, int time, int base0)
{
    if (((time >> 24) & 0xFF) >= 0x60)
        return time;
    int d0 = base0 + e.LongitudinalOffset;
    if ((int16_t)d0 < 0 || e.DisplaySpeed == 0)
        return time;
    d0 = (int16_t)d0 * 0x320 / e.DisplaySpeed;
    if (d0 >= 0x32)
        d0 = 0x32;
    return SubTime(time, Bcd(d0) & 0xFF);
}

//Um tempo BCD menos outro, como $B304 e $B478: os milésimos em BCD (a centena com AND $0F), o
//empréstimo dos segundos tira $40 (100 - 60) e os minutos ficam em no máximo 59 (comparação com sinal).
int HudList::SubTime(int a, int b)
{
    int borrow, units;
    int b3 = SubBcd(a & 0xFF, b & 0xFF, 0, borrow);
    int b2 = SubBcd((a >> 8) & 0xFF, (b >> 8) & 0xFF, borrow, borrow) & 0x0F;
    int b1 = SubBcd((a >> 16) & 0xFF, (b >> 16) & 0xFF, borrow, units);
    if (units != 0)
        b1 -= 0x40;
    int b0 = SubBcd((a >> 24) & 0xFF, (b >> 24) & 0xFF, units, borrow);
    if ((int8_t)b0 > 0x59)
        b0 = 0x59;
    return (b0 << 24) | ((b1 & 0xFF) << 16) | (b2 << 8) | b3;
}

//$00B422: o tempo do registro index do buffer vai à linha index (dígitos em +9..+15) e
//a linha inteira (+8..+15) ao tempo do centro (registro 21).
void HudList::LapTimeToRow(RaceState& race, int index)
{
    if (!LapRowDigits(race, index))
        return;
    std::vector<uint8_t>& hud = race.Hud.Sprites;
    int a = (HudLapRow + index) * HudRecordBytes;
    for (int i = 8; i < HudRecordBytes; i++)
        hud[HudLapTime * HudRecordBytes + i] = hud[a + i];
}

//$00B43C: só os dígitos da linha (o $D0F6 do replay escreve as 5 assim).
bool HudList::LapRowDigits(RaceState& race, int index)
{
    if (index < 0 || index >= len(race.Laps.Times))
        return false;
    int record = HudLapRow + index;
    if (record >= HudRecords)
        return false;
    RowDigits(race.Hud.Sprites, record, race.Laps.Times[index]);
    return true;
}

//$00B43C: um tempo nos dígitos +9..+15 do registro.
void HudList::RowDigits(std::vector<uint8_t>& hud, int record, int time)
{
    int a = record * HudRecordBytes;
    int ms = time & 0xFFFF, minSec = (time >> 16) & 0xFFFF;
    hud[a + 15] = (uint8_t)(ms & 0x0F);
    hud[a + 14] = (uint8_t)((ms >> 4) & 0x0F);
    hud[a + 13] = (uint8_t)((ms >> 8) & 0x0F);
    hud[a + 12] = (uint8_t)(minSec & 0x0F);
    hud[a + 11] = (uint8_t)((minSec >> 4) & 0x0F);
    hud[a + 10] = (uint8_t)((minSec >> 8) & 0x0F);
    hud[a + 9] = (uint8_t)(minSec >> 12);
}

//O tempo da volta que fechou ($3272 e $B1B8): minutos e segundos em BCD e a word dos milésimos.
int HudList::LapClockBcd(RaceState& race, PhysicsTables& t)
{
    return (Bcd(race.Clock.Minutes) << 24) | (Bcd((uint8_t)(race.Clock.Seconds - 0xC4)) << 16)
        | FrameMilliseconds(t, (uint8_t)(race.Clock.Frames - 0xC4));
}

//$89980C: os milésimos de cada quadro do segundo, em BCD (o último dígito não é uniforme).
int HudList::FrameMilliseconds(PhysicsTables& t, int frames)
{
    if (!cs::IsNull(t.frameMilliseconds) && frames >= 0 && frames < len(t.frameMilliseconds))
        return t.frameMilliseconds[frames];
    return Bcd(frames * 50 / 3);
}

//Os dois dígitos de um byte BCD em dois bytes ($B54C).
void HudList::HudDigits(std::vector<uint8_t>& hud, int a, int bcd)
{
    hud[a] = (uint8_t)((bcd >> 4) & 0x0F);
    hud[a + 1] = (uint8_t)(bcd & 0x0F);
}

void HudList::SetHudLong(std::vector<uint8_t>& hud, int record, int offset, int value)
{
    int a = record * HudRecordBytes + offset;
    hud[a] = (uint8_t)(value >> 24);
    hud[a + 1] = (uint8_t)(value >> 16);
    hud[a + 2] = (uint8_t)(value >> 8);
    hud[a + 3] = (uint8_t)value;
}

//Como a tabela $899884: o valor em BCD (0..399).
int HudList::Bcd(int v)
{
    if (v < 0)
        v = 0;
    return ((v / 100) << 8) | (((v / 10) % 10) << 4) | (v % 10);
}

//SBCD: a - b - empréstimo, em BCD, com o empréstimo de saída.
int HudList::SubBcd(int a, int b, int borrowIn, int& borrowOut)
{
    int lo = (a & 0x0F) - (b & 0x0F) - borrowIn;
    int hi = (a >> 4) - (b >> 4);
    if (lo < 0)
    {
        lo += 10;
        hi--;
    }
    borrowOut = 0;
    if (hi < 0)
    {
        hi += 10;
        borrowOut = 1;
    }
    return (hi << 4) | lo;
}

} //namespace vrsim
