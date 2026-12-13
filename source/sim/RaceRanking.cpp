//Traduzido da reimplementação anterior em C# (ROM: a classificação, $9CCE); mantido à mão.
#include "sim.h"

namespace vrsim
{

//$009CCE: a classificação. Ordena os 16 carros, de maior para menor, pela posição na linha (+$24)
//(vizinhos: +$A4 = o anterior na lista, o da frente; +$A6 = o seguinte; a lista dá a volta) e
//por voltas x 256 + posição (o jogador conta as passagens, f2E; os oponentes, f2C): a colocação
//+$2A (1..16), a do jogador em C304. No fim, o som de passagem ($9D84).
void RaceRanking::Update(RaceState& race)
{
    cs::RefArray<Car>& cars = race.Cars;
    if (len(cars) <= 1)
        return;
    int16_t oldAhead = cars[0].CarAhead, oldBehind = cars[0].CarBehind;
    int n = len(cars);
    std::vector<int>byLine = std::vector<int>(n);
    std::vector<int>byRace = std::vector<int>(n);
    std::vector<int16_t> lineKey = std::vector<int16_t>(n);
    std::vector<int16_t> raceKey = std::vector<int16_t>(n);
    for (int i = 0; i < n; i++)
    {
        byLine[i] = i;
        byRace[i] = i;
        lineKey[i] = cars[i].LineW();
        int laps = i == 0 ? cars[i].LineCrossings : cars[i].Laps;
        raceKey[i] = (int16_t)((laps << 8) + cars[i].LineW());
    }
    OpponentDriver::Sort(byLine, lineKey, cars);
    OpponentDriver::Sort(byRace, raceKey, cars);
    for (int i = 0; i < n; i++)
    {
        Car& c = cars[byLine[i]];
        c.CarAhead = (int16_t)byLine[(i + n - 1) % n];
        c.CarBehind = (int16_t)byLine[(i + 1) % n];
    }
    for (int i = 0; i < n; i++)
        cars[byRace[i]].Position = (int16_t)(i + 1);
    race.Rules.Position = (uint8_t)cars[0].Position;
    PassingSound(race, oldAhead, oldBehind);
}

void RaceRanking::PassingSound(RaceState& race, int16_t oldAhead, int16_t oldBehind)
{
    Car& p = race.Cars[0];
    int16_t other;
    if (oldAhead == p.CarBehind)
        other = oldAhead;
    else if (oldBehind == p.CarAhead)
        other = oldBehind;
    else
        return;
    Car& o = race.Cars[other & 15];
    if (OpponentDriver::Abs16(p.Speed - o.Speed) <= 0x14)
        return;
    if (race.Track == 4 && ((o.SurfaceFlags ^ p.SurfaceFlags) & 6) != 0)
        return;
    race.Sound.Request = PassingSounds[((uint16_t)o.SpeedProfile >> 4) + race.Player.CarType4];
}

} //namespace vrsim
