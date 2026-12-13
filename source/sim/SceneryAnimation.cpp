//Traduzido da reimplementação anterior em C# (ROM: o cenário animado, $37B6); mantido à mão.
#include "sim.h"

namespace vrsim
{

//$0037B6: as faixas e depois o cenário da pista ($383A, por C8A0).
void SceneryAnimation::Tick(Car& e, RaceState& race, PhysicsTables& t)
{
    BannerTick(e, race, t);
    if (race.Track == 0)
        BigForestScenery(e, race, t);
    else if (race.Track == 1)
        BayBridgeScenery(e, race, t);
    else if (race.Track == 3)
        HighlandScenery(e, race, t);
}

//$0037B6..$003838: a primeira das 3 faixas da pista a até $C80 em x e z (sem teste de altura) vai
//para FF659C com a flag 1 (hle.c: posição, rumo e a largura / 256 só no x local). C008 só avança
//com uma faixa no alcance: fora dele, o pano fica parado no quadro em que estava.
void SceneryAnimation::BannerTick(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<int>& data = t.bannerTable;
    SceneryRecord& r = race.Scenery.Banner;
    int first = race.Track * BannersPerTrack * BannerInts;
    if (cs::IsNull(data) || len(data) < first + BannersPerTrack * BannerInts)
        return;
    for (int i = 0; i < BannersPerTrack; i++)
    {
        int q = first + i * BannerInts;
        if (OpponentDriver::Abs16(e.X - data[q]) > SceneryRange || OpponentDriver::Abs16(e.Z - data[q + 2]) > SceneryRange)
            continue;
        r.Flag = 1;
        r.X = (int16_t)data[q];
        r.Y = (int16_t)data[q + 1];
        r.Z = (int16_t)data[q + 2];
        r.AY = (int16_t)data[q + 3];
        r.Extra = (int16_t)data[q + 4];
        race.Scenery.BannerFrame++;
        if (race.Scenery.BannerFrame == BannerCounter)
            race.Scenery.BannerFrame = 0;
        r.Frame = data[q + 5] * BannerFrames + (race.Scenery.BannerFrame >> 1);
        return;
    }
    r.Flag = 0;
}

//$00385E. C80F (2 jogadores) desligaria tudo; aqui é sempre 0.
void SceneryAnimation::BigForestScenery(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<int>& data = t.sceneryBigForest;
    if (cs::IsNull(data) || len(data) < 2 * SceneryInts)
        return;
    std::vector<SceneryRecord>& r = race.Scenery.Pieces;
    race.Scenery.Timer = (int16_t)(race.Scenery.Timer + 3);
    r[0].Flag = 0;
    r[1].Flag = 0;
    r[1].AZ = (int16_t)(race.Scenery.Timer & 0x1FFF); //a roda-gigante gira: uma volta em ~2731 ticks
    //Fora do alcance, o ponteiro (a1) não avança: o barco é testado com as coordenadas da
    //roda-gigante e também falha. Só aparece quando a roda-gigante está no alcance.
    int a1 = 0;
    if (PlaceScenery(e, data, a1, r[0], r[1]))
        a1 += SceneryInts;
    //O barco balança: seno($8F52) de C8E2 << 8, x 4 (+-45 graus, período ~85 ticks)
    r[3].AZ = (int16_t)(Trig::Sine((int16_t)(race.Scenery.Timer << 8)) << 2);
    r[2].Flag = 0;
    //O original zera +$10 (o ponteiro do modelo da base) em vez da flag da peça (+$14): a peça do
    //barco fica com a flag 2 e o SH2 a desenha como um objeto solto na origem do mapa, ~26 unidades
    //acima do chão. Não reproduzido: a flag da peça é zerada.
    r[3].Flag = 0;
    PlaceScenery(e, data, a1, r[2], r[3]);
}

void SceneryAnimation::BayBridgeScenery(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<int>& data = t.sceneryBayBridge;
    if (cs::IsNull(data) || len(data) < WindmillAt + 2 * BarrierInts)
        return;
    std::vector<SceneryRecord>& r = race.Scenery.Pieces;
    r[0].Flag = 0;
    for (int i = 0; i < BayBridgeBarriers; i++)
    {
        int a = i * BarrierInts;
        if (OpponentDriver::Abs16(e.X - data[a]) > SceneryRange || OpponentDriver::Abs16(e.Height - data[a + 1]) > BarrierHeightRange
            || OpponentDriver::Abs16(e.Z - data[a + 2]) > SceneryRange)
            continue;
        SetSingle(r[0], data, a);
        break;
    }
    race.Scenery.Timer = (int16_t)(race.Scenery.Timer + WindmillStep);
    r[2].Flag = 0;
    r[3].Flag = 0;
    r[3].AZ = (int16_t)(race.Scenery.Timer & 0x1FFF);
    PlaceScenery(e, data, WindmillAt, r[2], r[3]);
    r[1].Flag = 0;
    if (r[2].Flag != 0)
        SetSingle(r[1], data, TowerAt);
}

void SceneryAnimation::HighlandScenery(Car& e, RaceState& race, PhysicsTables& t)
{
    std::vector<int>& data = t.sceneryHighland;
    if (cs::IsNull(data) || len(data) < BarrierInts)
        return;
    SceneryRecord& r = race.Scenery.Pieces[0];
    race.Scenery.Timer = (int16_t)(race.Scenery.Timer + StatueStep);
    r.Flag = 0;
    r.AY = (int16_t)(race.Scenery.Timer & 0x1FFF);
    if (OpponentDriver::Abs16(e.X - data[0]) > SceneryRange || OpponentDriver::Abs16(e.Height - data[1]) > SceneryHeightRange
        || OpponentDriver::Abs16(e.Z - data[2]) > SceneryRange)
        return;
    r.Flag = 1;
    r.X = (int16_t)data[0];
    r.Y = (int16_t)data[1];
    r.Z = (int16_t)data[2];
    r.AZ = (int16_t)data[3];
    r.Extra = (int16_t)data[4];
}

//Flag 1 (objeto sozinho): x, altura, z, rumo e +$E.
void SceneryAnimation::SetSingle(SceneryRecord& r, std::vector<int>& data, int a)
{
    r.Flag = 1;
    r.X = (int16_t)data[a];
    r.Y = (int16_t)data[a + 1];
    r.Z = (int16_t)data[a + 2];
    r.AY = (int16_t)data[a + 3];
    r.Extra = (int16_t)data[a + 4];
}

//$0038C0: com o jogador a até $C80 em x e z e $1400 na altura, base e peça com a flag 2 (a peça
//desenhada relativa à base, hle.c). A rolagem da peça (+$20) já foi escrita.
bool SceneryAnimation::PlaceScenery(Car& e, std::vector<int>& data, int a1, SceneryRecord& root, SceneryRecord& piece)
{
    if (OpponentDriver::Abs16(e.X - data[a1]) > SceneryRange)
        return false;
    if (OpponentDriver::Abs16(e.Height - data[a1 + 1]) > SceneryHeightRange)
        return false;
    if (OpponentDriver::Abs16(e.Z - data[a1 + 2]) > SceneryRange)
        return false;
    root.Flag = 2;
    root.X = (int16_t)data[a1];
    root.Y = (int16_t)data[a1 + 1];
    root.Z = (int16_t)data[a1 + 2];
    root.AY = (int16_t)data[a1 + 3];
    piece.Flag = 2;
    piece.X = (int16_t)data[a1 + 5];
    piece.Y = (int16_t)data[a1 + 6];
    piece.Z = (int16_t)data[a1 + 7];
    piece.AY = (int16_t)data[a1 + 8];
    return true;
}

} //namespace vrsim
