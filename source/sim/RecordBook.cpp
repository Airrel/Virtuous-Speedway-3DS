//Traduzido da reimplementação anterior em C# (ROM: os recordes, $EF08 / $FA48 / FDAA); mantido à mão.
#include "sim.h"

namespace vrsim
{

RecordBook::RecordBook(PhysicsTables& t)
{
    for (int i = 0; i < RankingBytes && i < len(t.rankingDefaults); i++)
        Ranking[i] = (uint8_t)t.rankingDefaults[i];
    for (int i = 0; i < BestLapBytes && i < len(t.bestLapDefaults); i++)
        BestLaps[i] = (uint8_t)t.bestLapDefaults[i];
    for (int i = 0; !cs::IsNull(t.timeAttackDefaults) && i < TimeAttackBytes && i < len(t.timeAttackDefaults); i++)
        TimeAttack[i] = (uint8_t)t.timeAttackDefaults[i];
}

//$D0CC / $8334 / $366A: a entrada do Time Attack (C89C << 5 + C8A0 + C8C8 << 3 + C8CC).
int RecordBook::TimeAttackOffset(int type, int track)
{
    return track * TimeAttackTrackBytes + type * TimeAttackEntryBytes;
}

int RecordBook::RankingOffset(int type, int track)
{
    return type * TypeBytes + track * TrackBytes;
}

int RecordBook::BestLapOffset(int type, int track)
{
    return type * BestTypeBytes + track * RecordBytes;
}

int RecordBook::ReadLong(std::vector<uint8_t>& data, int offset)
{
    return data[offset] << 24 | data[offset + 1] << 16 | data[offset + 2] << 8 | data[offset + 3];
}

void RecordBook::WriteLong(std::vector<uint8_t>& data, int offset, int value)
{
    data[offset] = (uint8_t)(value >> 24);
    data[offset + 1] = (uint8_t)(value >> 16);
    data[offset + 2] = (uint8_t)(value >> 8);
    data[offset + 3] = (uint8_t)value;
}

//Os longs, na ordem da RAM, para o save.
std::vector<int> RecordBook::ToLongs(std::vector<uint8_t>& data)
{
    std::vector<int>longs = std::vector<int>(len(data) / 4);
    for (int i = 0; i < len(longs); i++)
        longs[i] = ReadLong(data, i * 4);
    return longs;
}

//O inverso; um save de tamanho diferente é ignorado (fica o que já estava).
void RecordBook::FromLongs(std::vector<int>& longs, std::vector<uint8_t>& data)
{
    if (cs::IsNull(longs) || len(longs) * 4 != len(data))
        return;
    for (int i = 0; i < len(longs); i++)
        WriteLong(data, i * 4, longs[i]);
}

//$88FFDE: na instalação da NAME ENTRY, os nomes dos recordes novos viram 3 espaços.
void RecordBook::ClearNames()
{
    if ((NewRecordFlags & 1) != 0)
        SetName(Ranking, NewRankingIndex, 0x20, 0x20, 0x20);
    if ((NewRecordFlags & 2) != 0)
        SetName(BestLaps, NewBestLapIndex, 0x20, 0x20, 0x20);
}

void RecordBook::SetName(std::vector<uint8_t>& data, int offset, uint8_t a, uint8_t b, uint8_t c)
{
    if (offset < 0)
        return;
    data[offset] = a;
    data[offset + 1] = b;
    data[offset + 2] = c;
}

} //namespace vrsim
