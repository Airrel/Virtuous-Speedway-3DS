//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//$CDD2 / $CD4C / $A80A, na inicialização da corrida: os 15 oponentes no grid da pista (a tabela
//$9382BA tem os 16 carros; o 0 é o jogador), com voltas em -1 (largam atrás da linha), a linha
//de corrida e o perfil de cada um, os vizinhos iniciais (o anterior e o seguinte no grid) e a
//velocidade-base (+$0A = +$B6) pelo tipo de carro e pela dificuldade.
//$4B58: as voltas são -1 só em Big Forest (a largada no box, atrás da linha); nas outras pistas o
//grid fica depois da linha e elas são 0.
void OpponentDriver::InitOpponents(Car& player, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    InitOpponents(player, race, t, track, t.grid, (int16_t)(race.Track == 0 ? -1 : 0));
}

//$CDD2 também põe no jogador (carro 0) a altura da tabela do grid; o assentamento do
//PrepareStart parte dela (do 0, as 16 passadas param 1 abaixo do original).
int16_t OpponentDriver::GridHeight(RaceState& race, PhysicsTables& t)
{
    return (int16_t)t.grid[race.Player.CarType * 320 + race.Track * 64 + 1];
}

//grids: o grid da corrida (t.grid) ou o da demo (t.demoGrid, DemoDirector.cpp); laps: o d1 de
//$CDD2, as voltas com que os oponentes largam (-1 na corrida de Big Forest, 0 na demo).
void OpponentDriver::InitOpponents(Car& player, RaceState& race, PhysicsTables& t, TrackCollision& track, std::vector<int>& grids, int16_t laps)
{
    race.Cars.Resize(Opponents + 1);
    race.Cars.Set(0, player);
    player.CarAhead = 15;                 //$CD0A: os vizinhos iniciais do jogador
    player.CarBehind = 1;
    std::vector<int>& box = t.cars[race.Player.CarType].hitBox; //$CCFA
    for (int i = 0; i < 8; i++)
        race.Collision.HitBox[i] = (int16_t)box[i];
    int grid = race.Player.CarType * 320 + race.Track * 64;
    int speeds = grids == t.demoGrid ? DemoSpeeds : race.Player.CarType * 48 + race.Difficulty * 16;
    for (int i = 1; i <= Opponents; i++)
    {
        Car c = Car();
        int g = grid + i * 4;
        c.X = (int16_t)grids[g];
        c.Height = (int16_t)grids[g + 1];
        c.Z = (int16_t)grids[g + 2];
        c.Heading = (int16_t)grids[g + 3];
        c.MoveHeading = c.Heading;
        c.Laps = laps;
        c.LineCrossings = laps;
        c.RacingLine = (uint8_t)t.aiLine0[i - 1];
        c.SpeedProfile = (int16_t)t.aiProfileIndex[i - 1];
        c.CarAhead = (int16_t)((i - 1) & 15);
        c.CarBehind = (int16_t)((i + 1) & 15);
        c.MaxSpeed = (int16_t)t.aiBaseSpeed[speeds + i - 1];
        c.BaseSpeed = c.MaxSpeed;
        //$CF0C: 9 passadas do $7AB6; com +$C0 bit 7 apagado, só o centro ($7BAC), e as 9 médias
        //assentam o carro no chão (trace do BizHawk)
        for (int n = 0; n < GroundPasses; n++)
            MeasureGround(c, race, t, track);
        c.GroundPitch = CarDrift::ApplyTilt(t.opponentPitch, (int16_t)(c.SideGroundHeight - c.Height));
        //$CF0C: o desvio lateral antes da referência, com o centro do trecho ainda em 0 (+$72 =
        //x, +$E2 = z até o primeiro tick); sem isso o $A4EC do primeiro tick mede a faixa errada
        //(trace do BizHawk). O +$26 fica em 0 e +$76/+$78 também, como no original.
        CrashRecovery::UpdateSegmentOffset(c);
        track.UpdateReference(c);
        //A rolagem calculada é perdida: o +$3E recebe o d0 que sobra do $714A, o trecho x 4
        //(640 no carro 1 de Big Forest), até o primeiro tick do oponente depois da largada
        c.GroundRoll = (int16_t)(c.Segment * 4);
        c.BodyYaw = c.SpinHeading;
        race.Cars.SetNew(i, std::move(c));
    }
}

//$58C8 / $5908 / $593C: os três grupos de oponentes (o original divide os 15 pelos quadros; aqui
//os 15 no tick). Em Big Forest param só na largada (C094), no fim do tempo e na variante $20
//(C26C & $130, a variante do jogador em um bit, $6B8A).
void OpponentDriver::Tick(RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    if (len(race.Cars) <= 1)
        return;
    int v = race.Pipeline.Current;
    if (v == race.Pipeline.Start || v == race.Pipeline.TimeOver || v == 0x20)
        return;
    //$58D0: fora de Big Forest a máscara de C26C é $138 em vez de $130: também parados com o carro
    //preso (C092), até a luz verde
    if (v == race.Pipeline.Held && race.Track != 0)
        return;
    for (int i = 1; i < len(race.Cars); i++)
        TickOne(race.Cars[i], race, t, track);
}

//$0059EC: um oponente.
void OpponentDriver::TickOne(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    PlayerSpeed::ClampSpeed(e); //$009B12
    Friction(e, race, t);      //$00A3BA
    Accelerate(e, race, t);    //$00A3EA
    Drive(e, race, t, track);  //$00A470 -> $A666
    //$5A00: MOVE.W +$54 / ANDI.W #9: os bits 0 (parede, fora da pista) e 3 (grama) do byte +$55, a
    //colisão (CollisionFlags), e não o SpinRequestFlags (a demo de Acropolis tem um oponente que roda).
    if ((e.CollisionFlags & 9) != 0 && e.SpinTicks == 0 && e.Speed > 0x64)
        e.Flags |= 0x1000;         //pedido de rodada
    CrashRecovery::GrassSpin(e, t);                //$00A350
    if (e.Speed != 0)
    {
        e.WheelRotation = (int16_t)(e.WheelRotation - 0x2000);
        e.RearWheelRotation = (int16_t)(e.RearWheelRotation - 0x1800);
    }
    MeasureGround(e, race, t, track); //$007AB6
    e.GroundPitch = CarDrift::ApplyTilt(t.opponentPitch, (int16_t)(e.SideGroundHeight - e.Height));
    e.GroundRoll = CarDrift::ApplyTilt(t.opponentRoll, (int16_t)(e.Height - e.FrontGroundHeight));
    e.BodyYaw = e.SpinHeading;
    CrashRecovery::UpdateSegmentOffset(e); //$00764E
    track.UpdateReference(e);             //$00714A
    if ((int16_t)(e.PreviousLineW() - e.LineW()) >= 0x64)
        e.Laps++;                  //passou a linha
}

//$007AB6: a altura do chão de um oponente. Sem +$C0 bit 7 (longe do jogador, UpdateDrawDetail),
//só o centro ($7BAC), copiado em +$C6/+$C8 (arfagem e rolagem 0). Com ele, também o ponto
//lateral (+$C6) e o traseiro (+$C8) da tabela $93661E pelo rumo, cada um em média com o valor
//anterior, e o centro; o ponto lateral guarda o tile e o polígono em $A000/$A004, e os pontos
//seguintes no mesmo tile testam esse polígono antes da lista do tile.
void OpponentDriver::MeasureGround(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    if ((e.DrawDetail & 0x8000) == 0)
    {
        GroundUnderCenter(e, track, track.Tile(e, e.X, e.Z), -2);
        e.FrontGroundHeight = e.Height;
        e.SideGroundHeight = e.Height;
        return;
    }
    int i = ((uint16_t)(e.MoveHeading + e.BodyYaw) >> 6) * 2;
    //o ponto lateral
    int16_t x = (int16_t)(e.X + t.groundPoints[i]);
    int16_t z = (int16_t)(e.Z + t.groundPoints[i + 1]);
    int16_t d1 = TrackCollision::Normalize(x), d2 = TrackCollision::Normalize(z);
    int tile = track.Tile(e, x, z);
    int polygon = track.FindPolygon(tile, d1, d2);
    if (polygon < 0)
    {
        race.Collision.GroundTile = -1;
        race.Collision.GroundPolygon = -1;
    }
    else
    {
        race.Collision.GroundTile = tile;
        race.Collision.GroundPolygon = polygon;
        int h = track.PlaneHeight(polygon, d1, d2);
        if (h > 0)
            e.FrontGroundHeight = (int16_t)((h + e.FrontGroundHeight) >> 1);
    }
    //o ponto traseiro. Fora de qualquer polígono, o original mede um polígono que sobrou da busca;
    //aqui fica a altura anterior.
    x = (int16_t)(e.X + t.groundPoints[0x800 + i]);
    z = (int16_t)(e.Z + t.groundPoints[0x800 + i + 1]);
    d1 = TrackCollision::Normalize(x);
    d2 = TrackCollision::Normalize(z);
    polygon = CachedPolygon(race, track, track.Tile(e, x, z), d1, d2);
    if (polygon >= 0)
    {
        int h = track.PlaneHeight(polygon, d1, d2);
        if (h > 0)
            e.SideGroundHeight = (int16_t)((h + e.SideGroundHeight) >> 1);
    }
    //o centro
    tile = track.Tile(e, e.X, e.Z);
    GroundUnderCenter(e, track, tile, CachedPolygon(race, track, tile, TrackCollision::Normalize(e.X),
        TrackCollision::Normalize(e.Z)));
}

//$7B48 / $7B8E: no tile do ponto lateral, o polígono dele, se tiver o ponto; senão a lista do tile.
int OpponentDriver::CachedPolygon(RaceState& race, TrackCollision& track, int tile, int16_t d1, int16_t d2)
{
    if (race.Collision.GroundTile >= 0 && tile == race.Collision.GroundTile &&
        track.InsidePolygon(race.Collision.GroundPolygon, d1, d2))
        return race.Collision.GroundPolygon;
    return track.FindPolygon(tile, d1, d2);
}

//$007BAC: o polígono sob o centro (polygon; -2 = procurar na lista do tile), a superfície (+$55:
//1 parede, 2 pista, 4/8/$10 grama e areia, como $7A40, sem o freio do jogador) e a altura ($75C8),
//média com a anterior.
void OpponentDriver::GroundUnderCenter(Car& e, TrackCollision& track, int tile, int polygon)
{
    e.CollisionFlags = 1;
    int16_t d1 = TrackCollision::Normalize(e.X), d2 = TrackCollision::Normalize(e.Z);
    if (polygon == -2)
        polygon = track.FindPolygon(tile, d1, d2);
    if (polygon < 0)
        return;
    e.CenterPolygon = polygon;
    switch (track.SurfaceType(polygon) & 0x0F)
    {
        case 0: e.CollisionFlags = 1; break;
        case 2: e.CollisionFlags = 4; break;
        case 3: e.CollisionFlags = 8; break;
        case 8: e.CollisionFlags = 0x10; break;
        default: e.CollisionFlags = 2; break;
    }
    int h = track.PlaneHeight(polygon, d1, d2);
    if (h > 0)
        e.Height = (int16_t)((h + e.Height) >> 1);
}

//$00A3BA: o atrito pela velocidade (a tabela $93925E fixa, a do Formula AT, e não a C27C; no Prototype / 4) e o arrasto extra (+$14).
void OpponentDriver::Friction(Car& e, RaceState& race, PhysicsTables& t)
{
    int d0 = t.speed[e.Speed];
    if (race.Player.CarType == 2)
        d0 = (int16_t)d0 >> 2;
    e.EffectiveSpeed = (int16_t)d0;
    if (e.DragTicks > 0)
    {
        e.DragTicks--;
        e.EffectiveSpeed = (int16_t)(e.EffectiveSpeed + 0x738);
    }
}

//$00A3EA: f06 vai para o alvo f08, subindo no máximo ($899DA4[f04] - f16) / $67 (e AiMaxAccel) e
//descendo no máximo AiMaxBrake.
void OpponentDriver::Accelerate(Car& e, RaceState& race, PhysicsTables& t)
{
    int d1 = (int16_t)(t.aiAccel[e.Speed] - e.EffectiveSpeed);
    d1 = (int16_t)(d1 / 0x67);
    int d0 = (int16_t)(e.TargetSpeed - e.DisplaySpeed);
    if (d1 > race.Parameters.AiMaxAccel)
        d1 = race.Parameters.AiMaxAccel;
    if (d0 >= d1)
        d0 = d1;
    else if (d0 < race.Parameters.AiMaxBrake)
        d0 = race.Parameters.AiMaxBrake;
    e.DisplaySpeed = (int16_t)(e.DisplaySpeed + d0);
    if (e.DisplaySpeed < 0)
        e.DisplaySpeed = 0;
}

//collision_avoidance_speed_calc ($00A470) para um oponente: o ponto 2 adiante na sua linha; o
//alvo f08 = base + (perfil C280[+$C2 >> 4] x fator do ponto) >> 8 (rodando: 150); na pista
//(+$55 bit 1), o desvio do carro de trás (+$A6) e a frenagem atrás do da frente (+$A4) ou do
//jogador ($A6F8); e a integração ($A666).
void OpponentDriver::Drive(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    int16_t d1 = (int16_t)(e.LineW() * 6);
    LineDrive(e, race, t, track, track.LineX(e.RacingLine, d1), track.LineZ(e.RacingLine, d1),
        track.LineFactor(e.RacingLine, d1));
}

//$00A470 de qualquer carro: dos oponentes (Drive, a linha de +$18) e do jogador conduzido
//pela linha (DriveAlongLine: f92 > 0, a demo, a volta à pista e o piloto automático do fim). O
//alvo é o ponto 2 adiante e factor o fator de velocidade do ponto atual.
void OpponentDriver::LineDrive(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, int16_t targetX, int16_t targetZ, int16_t factor)
{
    int speed = 0x96;
    if (e.SpinTicks == 0)
    {
        int column = (e.SpeedProfile >> 3) >> 1;
        int profile = race.Player.DemoProfile
            ? t.demoProfile[race.Player.CarType * 24 + race.Track * 4 + column]
            : t.aiProfile[race.Player.CarType * 72 + race.Difficulty * 24 + race.Track * 4 + column];
        int scaled = (profile * factor) >> 8;
        speed = (int16_t)(e.MaxSpeed + (int16_t)scaled);
    }
    e.TargetSpeed = (int16_t)speed;
    if ((e.CollisionFlags & 0x02) != 0 && len(race.Cars) > 1)
    {
        cs::RefArray<Car>& cars = race.Cars;
        if (e.CarAhead == 0 || cars[e.CarAhead].CarAhead == 0)
            AvoidPlayer(e, cars[0]);  //$A6F8
        else if (e.CarBehind == 0 || e.Speed >= 0x82) //lento com carro atrás: sem desvio
        {
            AvoidBehind(e, cars[e.CarBehind], race); //$A4EC (com +$A6 = 0: o jogador)
            FollowAhead(e, cars);                    //$A582
        }
    }
    CrashRecovery::TurnTowardTarget(e, t, targetX, targetZ); //$00A666
}

//$00A4EC: o carro de trás (+$A6). Perto (Manhattan < 320; ou < 160 sem ser mais lento que ele)
//e na mesma faixa (lateral +$72 a menos de 64), o rumo é empurrado para longe dele (x 6; x 36 na
//variante $1C); muito perto (< 112) e virado para o mesmo lado, acompanha metade do rumo dele.
void OpponentDriver::AvoidBehind(Car& e, Car& a1, RaceState& race)
{
    int d0 = a1.X - e.X; if ((int16_t)d0 < 0) d0 = -d0;
    int d7 = a1.Z - e.Z; if ((int16_t)d7 < 0) d7 = -d7;
    d7 = (int16_t)(d7 + d0);
    int d3 = (int16_t)(a1.LateralOffset - e.LateralOffset);
    int d6 = d3 < 0 ? -d3 : d3;
    if (d7 >= 0x140)
        return;
    bool push = true;
    if (d7 > 0xA0 && (int16_t)(e.Speed - a1.Speed) > 0)
        push = false;
    if (push && d6 < 0x40)
    {
        int f = 0x40 - d6;
        if (d3 < 0) f = -f;
        if (race.Pipeline.Current == 0x1C)
            f = (int16_t)(f * 36);
        else
            f = (int16_t)(f * 6);
        e.MoveHeading = (int16_t)(e.MoveHeading + f);
    }
    if (d7 < 0x70)
        FollowHeading(e, a1, d3, true);
}

//$00A582: o carro da frente (+$A4; o jogador se ele estiver até 4 pontos à frente do da frente):
//sendo mais lento e perto (Manhattan 64..480, lateral até 48), o alvo cai (x 2^((480 - d) >> 6));
//sendo mais lento ou bem perto, desvia de lado (x 4); muito perto, acompanha o rumo dele.
void OpponentDriver::FollowAhead(Car& e, cs::RefArray<Car>& cars)
{
    Car* a1p = &cars[e.CarAhead];
    if (a1p->CarAhead == 0 && (int16_t)(cars[0].LineW() - a1p->LineW()) <= 4)
        a1p = &cars[0];
    Car& a1 = *a1p;
    int d0 = a1.X - e.X; if ((int16_t)d0 < 0) d0 = -d0;
    int d7 = a1.Z - e.Z; if ((int16_t)d7 < 0) d7 = -d7;
    d7 = (int16_t)(d7 + d0);
    int d3 = (int16_t)(a1.LateralOffset - e.LateralOffset);
    int d6 = d3 < 0 ? -d3 : d3;
    d0 = (int16_t)(a1.DisplaySpeed - e.DisplaySpeed);
    if (d0 < 0 && d7 <= 0x1E0 && d7 > 0x40 && d6 <= 0x30 && e.Speed > 0x64)
    {
        d0 = (int16_t)(d0 << ((0x1E0 - d7) >> 6)); //ASL.W d1,d0: o valor deslocado segue adiante
        e.TargetSpeed = (int16_t)(e.TargetSpeed + d0);
    }
    if (d6 < 0x70 && !(d0 > 0 && d7 > 0xA0))
    {
        int limit = (int16_t)((int16_t)(-d0) >> 1) + 0xA00;
        if (limit <= (int16_t)(d7 << 4) && d6 < 0x40)
        {
            int f = 0x40 - d6;
            if (d3 < 0) f = -f;
            e.MoveHeading = (int16_t)(e.MoveHeading + f * 4);
        }
    }
    if (d7 < 0x70)
        FollowHeading(e, a1, d3, false);
}

//Fim de $A4EC/$A582: virado para o mesmo lado do outro (diferença de rumo, com o sinal do lado,
//entre 0 e $1800), metade da diferença.
void OpponentDriver::FollowHeading(Car& e, Car& a1, int d3, bool allowZero)
{
    int d0 = (int16_t)(a1.MoveHeading - e.MoveHeading);
    int d1 = d3 >= 0 ? -d0 : d0;
    d1 = (int16_t)d1;
    if (d1 < 0 || (!allowZero && d1 == 0) || d1 >= 0x1800)
        return;
    e.MoveHeading = (int16_t)(e.MoveHeading + ((int16_t)d0 >> 1));
}

//$00A6F8: o jogador como referência (sem carro da frente). Mais lento que ele e perto (Manhattan
//< 560, lateral até 64, f04 > 100): o alvo cai (x 2^((560 - d) >> 6), não abaixo de 0) e, na
//mesma faixa, desvia de lado (x 24).
void OpponentDriver::AvoidPlayer(Car& e, Car& a1)
{
    int d0 = a1.X - e.X; if ((int16_t)d0 < 0) d0 = -d0;
    int d7 = a1.Z - e.Z; if ((int16_t)d7 < 0) d7 = -d7;
    d7 = (int16_t)(d7 + d0);
    int d3 = (int16_t)(a1.LateralOffset - e.LateralOffset);
    int d6 = d3 < 0 ? -d3 : d3;
    d0 = (int16_t)(a1.DisplaySpeed - e.DisplaySpeed);
    if (d0 >= 0 || d7 > 0x230 || d6 > 0x40 || e.Speed <= 0x64)
        return;
    d0 = (int16_t)(d0 << ((0x230 - d7) >> 6)); //ASL.W d1,d0
    e.TargetSpeed = (int16_t)(e.TargetSpeed + d0);
    if (e.TargetSpeed < 0)
        e.TargetSpeed = 0;
    if (d6 >= 0x70 || (d0 > 0 && d7 > 0xF0))
        return;
    int limit = (int16_t)((int16_t)(-d0) >> 1) + 0xF00;
    if (limit > (int16_t)(d7 << 4) || d6 >= 0x60)
        return;
    int f = 0x60 - d6;
    if (d3 < 0) f = -f;
    e.MoveHeading = (int16_t)(e.MoveHeading + f * 24);
}

//$0086FE: o detalhe do desenho de cada oponente pela distância ao jogador (a maior entre x e z):
//mais de $1000 escondido; até $1000 longe (3); até $2C0 médio (2); até $1C0 médio com as alturas
//do chão ($8002); até $140 perto ($8001: rodas e pose).
void OpponentDriver::UpdateDrawDetail(RaceState& race)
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
        if (dx > 0x1C0 || dz > 0x1C0) continue;
        c.DrawDetail = ((int16_t)0x8002);
        if (dx > 0x140 || dz > 0x140) continue;
        c.DrawDetail = ((int16_t)0x8001);
    }
}

int16_t OpponentDriver::Abs16(int v)
{
    int16_t d = (int16_t)v;
    return d < 0 ? (int16_t)-d : d;
}

//$009DE2: para cada posição, compara com todas as seguintes e troca se a seguinte for maior; no
//empate, desempata pela posição ao longo da direção da pista do primeiro (+$1E, em quadrantes).
void OpponentDriver::Sort(std::vector<int>& order, std::vector<int16_t>& key, cs::RefArray<Car>& cars)
{
    int n = len(order);
    for (int i = 0; i < n - 1; i++)
        for (int j = i + 1; j < n; j++)
        {
            int16_t a = key[order[i]], b = key[order[j]];
            bool swap;
            if (a < b)
                swap = true;
            else if (a > b)
                swap = false;
            else
            {
                Car& p = cars[order[i]], &q = cars[order[j]];
                int quadrant = (((uint16_t)(p.TrackHeading + 0x2000)) >> 14) & 3;
                switch (quadrant)
                {
                    case 0: swap = p.Z < q.Z; break;
                    case 1: swap = p.X > q.X; break;
                    case 2: swap = p.Z > q.Z; break;
                    default: swap = p.X <= q.X; break;
                }
            }
            if (swap)
            {
                int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
            }
        }
}

} //namespace vrsim
