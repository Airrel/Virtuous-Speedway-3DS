//Traduzido da reimplementação anterior em C# (ROM: o quadro do RESULT, $890D42 / $890DEE); mantido à mão.
#include "sim.h"

namespace vrsim
{

ResultSheet::ResultSheet(RecordBook& book)
{
    TimeAttack = book.TimeAttackLaps > 0;
    if (TimeAttack)
        ScrollLimit = cs::Max(0, book.TimeAttackLaps - ShownRows) * 16;
    Total = RaceResult::SumLaps(book.Laps);
    if (Total == 0)
        Total = Blank;
    bool blank = false;
    for (int i = 0; i < len(Rows); i++)
    {
        int lap = i < len(book.Laps) ? book.Laps[i] : 0;
        blank |= lap == 0;
        Rows[i] = blank ? Blank : lap;
    }
    NoFifthLap = Rows[4] == Blank;
    if (book.RaceBest == RecordBook::NoBest)
        return;

    //$890D42: a menor (com sinal), a primeira em caso de empate; A01E começa na linha 0.
    int least = RecordBook::NoTime;
    BestLapRow = 0;
    for (int i = 0; i < len(Rows); i++)
    {
        if (Rows[i] != 0 && Rows[i] != Blank && least > Rows[i])
        {
            least = Rows[i];
            BestLapRow = i;
        }
    }
    //$890DEE: o mesmo, sem sinal; sem nenhuma volta, nada fica vermelho.
    uint32_t red = RecordBook::NoTime;
    for (int i = 0; i < len(Rows); i++)
    {
        if (Rows[i] != Blank && (uint32_t)Rows[i] < red)
        {
            red = (uint32_t)Rows[i];
            RedRow = i;
        }
    }
}

} //namespace vrsim
