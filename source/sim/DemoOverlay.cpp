//Traduzido da reimplementação anterior em C# (ROM: as sobreposições da demo, $BE68); mantido à mão.
#include "sim.h"

namespace vrsim
{

//$548E ($CA10: a lista $899700 em FF6800, só o © SEGA ligado) e $BA5E (zera os contadores). Os
//recordes são os do RecordBook (o chamador põe em Overlay.Records); sem eles, os padrões da ROM.
void DemoOverlay::Init(RaceState& race, PhysicsTables& t)
{
    race.Overlay.Header = 0;
    race.Overlay.Ranking = 0;
    race.Overlay.TrackName = 0;
    race.Overlay.Sega = 1;
    race.Overlay.Ticks = 0;
    race.Overlay.State = 0;
    race.Overlay.FirstRecord = 0;
    if (cs::IsNull(race.Overlay.Records))
    {
        race.Overlay.Records = std::vector<uint8_t>(len(t.rankingDefaults));
        for (int i = 0; i < len(race.Overlay.Records); i++)
            race.Overlay.Records[i] = (uint8_t)t.rankingDefaults[i];
    }
}

//$00BE68
void DemoOverlay::Frame(RaceState& race)
{
    switch (OverlaySteps[race.Overlay.State >> 2])
    {
        case OverlayStep::Wait:        //$BEAE
            race.Overlay.Ticks++;
            if (race.Overlay.Ticks >= OverlayWait)
                NextOverlayStep(race);
            break;
        case OverlayStep::Show:        //$BEC4: o nome da pista sai de $BEFC por C8A0
            NextOverlayStep(race);
            race.Overlay.Header = 1;
            race.Overlay.Ranking = 1;
            race.Overlay.TrackName = 1;
            break;
        case OverlayStep::Load:        //$BF14
            LoadRankingPage(race);
            race.Overlay.State += 4;
            race.Overlay.FirstRecord += RankingRows;
            break;
        case OverlayStep::Write:       //$BF9E
        case OverlayStep::Erase:       //$BFDE
        {
            race.Overlay.Ticks++;
            int d0 = race.Overlay.Ticks * 2;
            int row = d0 / RowChars;
            if (row >= RankingRows)
            {
                NextOverlayStep(race);
                break;
            }
            int chars = d0 % RowChars + 2;
            if (OverlaySteps[race.Overlay.State >> 2] == OverlayStep::Erase)
                chars = chars == RowChars ? 0 : -chars;
            race.Overlay.Rows[row].Reveal = (int16_t)chars;
            break;
        }
        case OverlayStep::Off:         //$C028
            race.Overlay.Header = 0;
            race.Overlay.Ranking = 0;
            race.Overlay.TrackName = 0;
            for (int i = 0; i < RankingRows; i++)
                race.Overlay.Rows[i].Reveal = 0;
            break;
    }
}

void DemoOverlay::NextOverlayStep(RaceState& race)
{
    race.Overlay.State += 4;
    race.Overlay.Ticks = 0;
}

//$BF14: os 5 recordes da página, de $EF08 + (C89C + C8CA + C8CC) x 160 + A0EE x 8. Recorde: 3
//letras, o ícone, os minutos, os segundos em BCD, a centena dos milésimos e as dezenas e unidades
//em BCD.
void DemoOverlay::LoadRankingPage(RaceState& race)
{
    int group = race.Track + race.Player.CarType2 + race.Player.CarType4;
    int p = group * RankingRecords * RecordBytes + race.Overlay.FirstRecord * RecordBytes;
    std::vector<uint8_t>& r = race.Overlay.Records.get();
    for (int i = 0; i < RankingRows; i++, p += RecordBytes)
    {
        RankingRow& row = race.Overlay.Rows[i];
        row.Reveal = 0;
        row.Rank = (uint8_t)(race.Overlay.FirstRecord + 1 + i);
        row.View = r[p + 3];
        row.Name[0] = r[p];
        row.Name[1] = r[p + 1];
        row.Name[2] = r[p + 2];
        row.Minutes = r[p + 4];
        row.Seconds10 = (uint8_t)(r[p + 5] >> 4);
        row.Seconds1 = (uint8_t)(r[p + 5] & 0x0F);
        row.Millis100 = r[p + 6];
        row.Millis10 = (uint8_t)(r[p + 7] >> 4);
        row.Millis1 = (uint8_t)(r[p + 7] & 0x0F);
    }
}

//$06004084 (SH2): o texto de 28 caracteres de uma linha; 0 = nada desenhado ali.
void DemoOverlay::RankingText(RankingRow& row, PhysicsTables& t, std::vector<uint8_t>& text)
{
    for (int i = 0; i < 4; i++)
        text[i] = (uint8_t)t.rankLabels[row.Rank * 4 + i];
    text[4] = 0;
    text[5] = 0;
    text[6] = row.Name[0];
    text[7] = row.Name[1];
    text[8] = row.Name[2];
    text[9] = 0;
    text[10] = 0;
    text[11] = (uint8_t)(row.Minutes + '0');
    text[12] = (uint8_t)'\'';
    text[13] = (uint8_t)(row.Seconds10 + '0');
    text[14] = (uint8_t)(row.Seconds1 + '0');
    text[15] = (uint8_t)'"';
    text[16] = (uint8_t)(row.Millis100 + '0');
    text[17] = (uint8_t)(row.Millis10 + '0');
    text[18] = (uint8_t)(row.Millis1 + '0');
    text[19] = 0;
    text[20] = 0;
    for (int i = 0; i < 7; i++)
        text[21 + i] = (uint8_t)t.viewIconChars[row.View * 8 + i];
}

} //namespace vrsim
