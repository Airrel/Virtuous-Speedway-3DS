//Traduzido da reimplementação anterior em C# (ROM: posição e colisão com o chão, $6F98 / $7700); mantido à mão.
#include "sim.h"

namespace vrsim
{

//entity_pos_update ($006F98), os três caminhos (lidos na ROM). Todos terminam em JMP para a
//colisão, sem RTS entre as duas: o normal em $7700 (com busca binária), os outros em $7816
//(só sonda e altura, sem busca e sem guardar a posição anterior).
void GroundFollow::Move(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track)
{
    if (e.RicochetTicks != 0)
    {
        CrashRecovery::RicochetMove(e);        //$007008: ricochete na parede
        CollideWithoutSearch(e, race, track); //$007816
        return;
    }
    if (e.GuidedTicks > 0)
    {
        //counter_guard ($006FFA): BNE.W para $A470, que volta direto ao chamador
        e.GuidedTicks--;
        if (e.DisplaySpeed != 0)
            CrashRecovery::DriveAlongLine(e, race, t, track); //$00A470 -> physics_integration $A666
        CollideWithoutSearch(e, race, track);
        return;
    }
    int16_t heading = (int16_t)(e.Heading + e.DriftHeading);
    e.MoveHeading = heading;
    int16_t d0 = (int16_t)(-heading);
    int16_t v = e.DisplaySpeed;
    e.X = (int16_t)(e.X + (int16_t)(Fx::Muls(Trig::Sine(d0), v) >> 12));
    e.Z = (int16_t)(e.Z + (int16_t)(Fx::Muls(Trig::Cosine(d0), v) >> 12));
    Collide(e, race, track);
}

//Entrada $007816 de collision_response_surface_tracking: JSR track_boundary e a altura, sem a
//busca binária (a desmontagem marca essa JSR como código morto; é a entrada dos caminhos
//especiais da posição e das variantes de volta à pista).
void GroundFollow::CollideWithoutSearch(Car& e, RaceState& race, TrackCollision& track)
{
    ClassifyCorners(e, race, track);
    UpdateGroundHeight(e, race, track);
}

//track_boundary_collision_detection ($00789C): centro e 4 cantos do carro contra os
//polígonos de superfície. Canto fora de todo polígono, ou em parede, = colisão (bit 0).
void GroundFollow::ClassifyCorners(Car& e, RaceState& race, TrackCollision& track)
{
    race.Player.SoftCorners = 0;
    track.ExtractCorners((int16_t)(e.MoveHeading + e.BodyYaw), race);

    int tile = track.Tile(e, e.X, e.Z);
    int16_t d1 = TrackCollision::Normalize(e.X);
    int16_t d2 = TrackCollision::Normalize(e.Z);
    int polygon = track.FindPolygon(tile, d1, d2);
    if (polygon < 0)
    {
        race.Collision.CenterTile = -1;
        race.Collision.CenterPolygon = -1;
    }
    else
    {
        race.Collision.CenterTile = tile;
        race.Collision.CenterPolygon = polygon;
        e.CenterPolygon = polygon;
        race.Player.CenterSurface = track.SurfaceType(polygon);
        race.Collision.TileCenterX = d1;
        race.Collision.TileCenterZ = d2;
    }

    for (int k = 0; k < 4; k++)
    {
        int16_t x = (int16_t)(e.X + race.Collision.CornerX[k]);
        int16_t z = (int16_t)(e.Z + race.Collision.CornerZ[k]);
        e.CornerSurfaces[k] = 1; //padrão: colisão
        int cornerTile = track.Tile(e, x, z);
        int16_t n1 = TrackCollision::Normalize(x);
        int16_t n2 = TrackCollision::Normalize(z);
        int found;
        if (race.Collision.CenterTile >= 0 && cornerTile == race.Collision.CenterTile)
        {
            //Mesmo tile do centro: tenta primeiro o polígono do centro (angle_normalize_alt).
            found = track.InsidePolygon(race.Collision.CenterPolygon, n1, n2) ? race.Collision.CenterPolygon
                : track.FindPolygon(cornerTile, n1, n2);
        }
        else
        {
            found = track.FindPolygon(cornerTile, n1, n2);
        }
        if (found >= 0)
        {
            e.CornerPolygons[k] = found;
            race.Collision.TileCornerX[k] = n1;
            race.Collision.TileCornerZ[k] = n2;
            e.CornerSurfaces[k] = track.Classify(found, race);
        }
    }
    e.CollisionFlags = (uint8_t)(e.CornerSurfaces[0] | e.CornerSurfaces[1] | e.CornerSurfaces[2] | e.CornerSurfaces[3]);
}

//collision_response_surface_tracking ($007700): se bateu, refaz o movimento do tick em 4
//quartos e para no último que não bate; depois atualiza a altura do chão (média com a anterior).
void GroundFollow::Collide(Car& e, RaceState& race, TrackCollision& track)
{
    ClassifyCorners(e, race, track);
    if (e.RicochetTicks <= 0 && (e.CollisionFlags & 1) != 0)
    {
        int16_t d3 = (int16_t)((int16_t)(e.MoveHeading - e.PreviousHeading) >> 2);
        int16_t d4 = (int16_t)((int16_t)(e.BodyYaw - e.PreviousBodyYaw) >> 2);
        int16_t d5 = (int16_t)((int16_t)(e.X - e.PreviousX) >> 2);
        int16_t d6 = (int16_t)((int16_t)(e.Z - e.PreviousZ) >> 2);
        e.X = e.PreviousX;
        e.Z = e.PreviousZ;
        e.MoveHeading = e.PreviousHeading;
        e.BodyYaw = e.PreviousBodyYaw;
        for (int step = 0; step < 4; step++)
        {
            e.MoveHeading = (int16_t)(e.MoveHeading + d3);
            e.BodyYaw = (int16_t)(e.BodyYaw + d4);
            e.X = (int16_t)(e.X + d5);
            e.Z = (int16_t)(e.Z + d6);
            ClassifyCorners(e, race, track);
            if ((e.CollisionFlags & 1) != 0)
            {
                e.MoveHeading = (int16_t)(e.MoveHeading - d3);
                e.BodyYaw = (int16_t)(e.BodyYaw - d4);
                e.X = (int16_t)(e.X - d5);
                e.Z = (int16_t)(e.Z - d6);
                break;
            }
        }
    }
    e.PreviousHeading = e.MoveHeading;
    e.PreviousBodyYaw = e.BodyYaw;
    e.PreviousX = e.X;
    e.PreviousZ = e.Z;
    UpdateGroundHeight(e, race, track);
}

//Segunda metade de $7700: altura do chão nos cantos 0..2 (GroundHeight1..3) e no centro, nova = (antiga + chão) / 2,
//só quando o plano dá altura positiva.
void GroundFollow::UpdateGroundHeight(Car& e, RaceState& race, TrackCollision& track)
{
    e.GroundHeight1 = SmoothHeight(e.GroundHeight1, track, e.CornerPolygons[0], race.Collision.TileCornerX[0], race.Collision.TileCornerZ[0]);
    e.GroundHeight2 = SmoothHeight(e.GroundHeight2, track, e.CornerPolygons[1], race.Collision.TileCornerX[1], race.Collision.TileCornerZ[1]);
    e.GroundHeight3 = SmoothHeight(e.GroundHeight3, track, e.CornerPolygons[2], race.Collision.TileCornerX[2], race.Collision.TileCornerZ[2]);
    e.Height = SmoothHeight(e.Height, track, e.CenterPolygon, race.Collision.TileCenterX, race.Collision.TileCenterZ);
}

int16_t GroundFollow::SmoothHeight(int16_t current, TrackCollision& track, int polygon, int16_t d1, int16_t d2)
{
    if (polygon < 0)
        return current; //o original leria um ponteiro zerado; aqui nunca foi achado
    int h = track.Height(polygon, d1, d2);
    if (h <= 0)
        return current;
    return (int16_t)((h + current) >> 1);
}

} //namespace vrsim
