//Traduzido da reimplementação anterior em C# (ROM: o resultado nos recordes, $88FBD8); mantido à mão.
#include "sim.h"

namespace vrsim
{

//$88FBD8: põe o tempo no ranking e a melhor volta na tabela dela (A014 diz quais; com A014 == 0
//o original vai direto ao RESULT, $8909AE). Fora do modo normal (C80E bits 4 e 5; FDA8 bit 7, o
//modo de 2 jogadores, não portado) nada é gravado. Tempo estourado: só a melhor volta.
void RaceResult::RecordResult(RaceState& race, RecordBook& book)
{
    book.HasRace = true;
    book.Type = race.Player.CarType;
    book.Track = race.Track;
    book.RaceBest = race.Laps.Best;
    for (int i = 0; i < len(book.Laps); i++)
        book.Laps[i] = i < len(race.Laps.Times) ? race.Laps.Times[i] : 0;
    book.NewRecordFlags = 0;
    book.NewRankingIndex = -1;
    book.NewBestLapIndex = -1;
    book.TimeAttackLaps = (race.ModeFlags & TimeAttackRules::TimeAttackMode) != 0 ? race.Rules.TotalLaps : 0;
    if ((race.ModeFlags & 0x30) != 0)
    {
        book.ResultTotal = SumLaps(race); //$88FD64
        return;
    }
    int type = race.Player.CarType, track = race.Track;
    int total = race.Laps.Total;
    if (total < RecordBook::NoTime)
        InsertRanking(race, book, RecordBook::RankingOffset(type, track), total);

    //$88FCDE: a menor volta (as zeradas não contam), comparada com a melhor; o empate também grava.
    int best = RecordBook::NoTime;
    for (int i = 0; i < LapSlots && i < len(race.Laps.Times); i++)
    {
        int lap = race.Laps.Times[i];
        if (lap != 0 && best > lap)
            best = lap;
    }
    int p = RecordBook::BestLapOffset(type, track);
    if ((uint32_t)best <= (uint32_t)RecordBook::ReadLong(book.BestLaps, p + 4))
    {
        book.NewRecordFlags += 2;
        book.NewBestLapIndex = p; //o nome e a vista ficam; a NAME ENTRY troca o nome
        RecordBook::WriteLong(book.BestLaps, p + 4, best);
    }

    book.ResultTotal = total; //$88FD4C
    if (total >= RecordBook::NoTime)
        book.ResultTotal = SumLaps(race);
}

//$88FC0A..$88FCDA: a vista mais usada (C0A2..C0A8, o empate fica com a de número maior) e a
//inserção: o tempo entra antes do primeiro recorde maior e os de baixo descem; o último sai.
void RaceResult::InsertRanking(RaceState& race, RecordBook& book, int b, int total)
{
    uint8_t view = 0;
    int most = race.Camera.ViewTicks[0];
    for (int v = 1; v < 4; v++)
    {
        if (race.Camera.ViewTicks[v] >= most)
        {
            view = (uint8_t)v;
            most = race.Camera.ViewTicks[v];
        }
    }
    book.MostUsedView = view;

    std::vector<uint8_t>& r = book.Ranking;
    uint32_t time = (uint32_t)total;
    if (time > (uint32_t)RecordBook::ReadLong(r, b + (RecordBook::Records - 1) * RecordBook::RecordBytes + 4))
        return;
    for (int i = 0; i < RecordBook::Records; i++)
    {
        int p = b + i * RecordBook::RecordBytes;
        if (time >= (uint32_t)RecordBook::ReadLong(r, p + 4))
            continue;
        book.NewRecordFlags = 1;
        book.NewRank = (int16_t)i;
        book.NewRankingIndex = p;
        //Desce os de baixo; o long do nome leva só a vista (o resto, a NAME ENTRY troca por espaços).
        int head = view, tail = total;
        for (; i < RecordBook::Records; i++, p += RecordBook::RecordBytes)
        {
            int oldHead = RecordBook::ReadLong(r, p), oldTail = RecordBook::ReadLong(r, p + 4);
            RecordBook::WriteLong(r, p, head);
            RecordBook::WriteLong(r, p + 4, tail);
            head = oldHead;
            tail = oldTail;
        }
        return;
    }
}

//$88FD78: a soma em BCD de todas as voltas de C200 (o TOTAL do RESULT quando o tempo estourou).
int RaceResult::SumLaps(RaceState& race)
{
    return SumLaps(race.Laps.Times);
}

int RaceResult::SumLaps(std::vector<int>& laps)
{
    int sum = 0;
    for (int i = 0; i < LapSlots && i < len(laps); i++)
        sum = AddTime(sum, laps[i]);
    return sum;
}

//Uma volta somada byte a byte (ABCD): milésimos; a centena, cujo vai-um vai aos segundos;
//segundos com vai-um de 60; minutos.
int RaceResult::AddTime(int sum, int lap)
{
    int carry;
    int b3 = Abcd(sum & 0xFF, lap & 0xFF, 0, carry);
    int b2 = Abcd(sum >> 8 & 0xFF, lap >> 8 & 0xFF, carry, carry);
    int tens = b2 >> 4;
    b2 &= 0x0F;
    int b1 = Abcd(sum >> 16 & 0xFF, tens, 0, carry);
    b1 = Abcd(b1, lap >> 16 & 0xFF, carry, carry);
    int minute = 0;
    if (carry != 0)
    {
        b1 = Abcd(b1, 0x40, 0, carry); //100 + x - 60
        minute = 1;
    }
    else if (b1 >= 0x60)
    {
        b1 = Sbcd(b1, 0x60);
        minute = 1;
    }
    int b0 = Abcd(sum >> 24 & 0xFF, minute, 0, carry);
    b0 = Abcd(b0, lap >> 24 & 0xFF, carry, carry);
    return b0 << 24 | b1 << 16 | b2 << 8 | b3;
}

int RaceResult::Abcd(int a, int b, int x, int& carry)
{
    int r = (a & 0x0F) + (b & 0x0F) + x;
    if (r > 9)
        r += 6;
    r += (a & 0xF0) + (b & 0xF0);
    carry = r > 0x99 ? 1 : 0;
    if (carry != 0)
        r += 0x60;
    return r & 0xFF;
}

int RaceResult::Sbcd(int a, int b)
{
    int r = (a & 0x0F) - (b & 0x0F);
    if (r < 0)
        r -= 6;
    r += (a & 0xF0) - (b & 0xF0);
    if (r < 0)
        r -= 0x60;
    return r & 0xFF;
}

} //namespace vrsim
