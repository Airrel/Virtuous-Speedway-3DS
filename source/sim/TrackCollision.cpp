//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

TrackCollision::TrackCollision(std::vector<uint8_t>& map, std::vector<uint8_t>& data, std::vector<uint8_t>& corners, std::vector<uint8_t>& segments)
{
    this->map = map;
    this->data = data;
    this->corners = corners;
    this->segments = segments;
    target = (uint16_t)W(segments, 0);
    line = (uint16_t)W(segments, 2);
    center = (uint16_t)W(segments, 4);
    raceLine = (uint16_t)W(segments, 6);
    box = (uint16_t)W(segments, 8);
    lanes = (uint16_t)W(segments, 12);
    laneStep = (uint16_t)W(segments, 14);
}

//move.b 0(a1,d0.w): índice com sinal, como o original (d0 nunca fica negativo aqui).
uint8_t TrackCollision::Target(int16_t index)
{
return segments[target + index]; 
}

uint8_t TrackCollision::Line(int segment)
{
return segments[line + segment]; 
}

int16_t TrackCollision::CenterX(int16_t index4)
{
return W(segments, center + index4); 
}

int16_t TrackCollision::CenterZ(int16_t index4)
{
return W(segments, center + index4 + 2); 
}

//Linha de corrida: (12,a3,d1.w) com d1 = índice * 6, ou seja, o ponto 2 adiante.
int16_t TrackCollision::RacingLineX(bool inPit, int16_t d1)
{
return W(segments, (inPit ? box : raceLine) + d1 + 12); 
}

int16_t TrackCollision::RacingLineZ(bool inPit, int16_t d1)
{
return W(segments, (inPit ? box : raceLine) + d1 + 14); 
}

int16_t TrackCollision::RacingLineFactor(bool inPit, int16_t d1)
{
return W(segments, (inPit ? box : raceLine) + d1 + 4); 
}

//As 4 linhas de corrida dos oponentes (+$18 de cada um, $898A7C), contíguas: a primeira é a do
//jogador, menos em Sand Park, onde a do jogador é outra. d1 = índice x 6; +4 = fator de velocidade do ponto
//($A4A2), +12/+14 = o ponto 2 adiante.
int16_t TrackCollision::LineX(int lineIndex, int16_t d1)
{
return W(segments, LineBase(lineIndex) + d1 + 12); 
}

int16_t TrackCollision::LineZ(int lineIndex, int16_t d1)
{
return W(segments, LineBase(lineIndex) + d1 + 14); 
}

int16_t TrackCollision::LineFactor(int lineIndex, int16_t d1)
{
return W(segments, LineBase(lineIndex) + d1 + 4); 
}

int TrackCollision::LineBase(int lineIndex)
{
return lanes + lineIndex * laneStep; 
}

int16_t TrackCollision::W(std::vector<uint8_t>& b, int o)
{
    return (int16_t)(b[o] << 8 | b[o + 1]);
}

//track_data_index_calc_table_lookup ($0073E8): ponto -> offset do registro do tile, no mapa
//alternativo com o +$E4 do carro ligado (o polígono sob o centro tem o bit 0 de +$19).
int TrackCollision::Tile(Car& e, int16_t x, int16_t z)
{
    int16_t d4 = (int16_t)(x >> 4);
    d4 = (int16_t)(d4 + 0x400);
    d4 = (int16_t)(d4 >> 5);
    int16_t d3 = 0x400;
    d3 = (int16_t)(d3 + (int16_t)(z >> 4));
    d3 = (int16_t)(d3 & 0xFFE0);
    d3 = (int16_t)(d3 << 1);
    d3 = (int16_t)(d3 + d4);
    d3 = (int16_t)(d3 + d3);
    int word = (uint16_t)W(map, (uint16_t)d3 + (e.AlternateTable != 0 ? AlternateMap : 0));
    return word * 2;
}

//track_data_extract_033 ($0076A2): cantos do carro para o ângulo (rumo + escala).
void TrackCollision::ExtractCorners(int16_t angle, RaceState& race)
{
    int i = ((uint16_t)angle >> 6) * 2;
    for (int k = 0; k < 4; k++)
    {
        int o = k * 0x800 + i;
        race.Collision.CornerX[k] = (int8_t)corners[o];
        race.Collision.CornerZ[k] = (int8_t)corners[o + 1];
    }
}

//Um byte da tabela de cantos ($C268, a mesma de ExtractCorners): a batida entre carros ($AE0A).
int8_t TrackCollision::Corner(int offset)
{
    return (int8_t)corners[offset];
}

//Normalização do início de angle_normalize: posição -> coordenada dentro do tile (0..1022).
int16_t TrackCollision::Normalize(int16_t v)
{
    return (int16_t)((((v + 0x4000) & 0x1FF) << 1));
}

//angle_normalize ($00748C, ponto já normalizado = entrada +24): o ponto (d1, d2) cai em algum
//polígono do registro? Devolve o offset do polígono, ou -1.
int TrackCollision::FindPolygon(int record, int16_t d1, int16_t d2)
{
    int d7 = W(data, record);
    if (d7 < 0)
        return -1;
    int a2 = record + 2;
    while (true)
    {
        if (InsidePolygon(a2, d1, d2))
            return a2;
        a2 += 0x1C;
        d7--;
        if (d7 < 0)
            return -1;
    }
}

//Laço interno de angle_normalize / angle_normalize_alt ($007534): as 4 arestas de um polígono.
//Cada aresta lê 2 bits do seletor (qual coordenada, coeficiente ou valor direto) e um
//terceiro, que diz de que lado da aresta é "dentro".
bool TrackCollision::InsidePolygon(int a2, int16_t d1, int16_t d2)
{
    int p = a2;
    int d3 = (uint16_t)W(data, p);
    p += 2;
    for (int edge = 0; edge < 4; edge++)
    {
        bool usesD2 = Bit(d3);
        bool direct = Bit(d3);
        if (!usesD2)
        {
            if (!direct)
            {
                //d2 contra (d1 * coef + const << 9) >> 9
                int r = (Fx::Muls(d1, W(data, p)) + (W(data, p + 2) << 9)) >> 9;
                p += 4;
                bool side = Bit(d3);
                if (d2 < r) { if (!side) return false; }
                else { if (side) return false; }
            }
            else
            {
                int16_t v = W(data, p);
                bool side = Bit(d3);
                if (d1 < v) { if (side) return false; }
                else { if (!side) return false; }
                p += 4;
            }
        }
        else
        {
            if (!direct)
            {
                int r = (Fx::Muls(d2, W(data, p)) + (W(data, p + 2) << 9)) >> 9;
                p += 4;
                bool side = Bit(d3);
                if (d1 < r) { if (side) return false; }
                else { if (!side) return false; }
            }
            else
            {
                int16_t v = W(data, p);
                bool side = Bit(d3);
                if (d2 < v) { if (!side) return false; }
                else { if (side) return false; }
                p += 4;
            }
        }
    }
    return true;
}

//ASL.W #1: o bit 15 vai para o carry.
bool TrackCollision::Bit(int& d3)
{
    bool carry = (d3 & 0x8000) != 0;
    d3 = (d3 << 1) & 0xFFFF;
    return carry;
}

//plane_eval_signed ($0075E0): altura do plano do polígono no ponto (d1, d2) do tile.
int TrackCollision::Height(int polygon, int16_t d1, int16_t d2)
{
    int r = Fx::Muls(d1, W(data, polygon + 0x12)) + Fx::Muls(d2, W(data, polygon + 0x14));
    r += W(data, polygon + 0x16) << 5;
    return (data[polygon + 0x19] & 0x80) != 0 ? r >> 5 : r >> 6;
}

//$0075C8: a altura do plano sem olhar o +$19 (sempre >> 6), a dos oponentes ($7AB6 / $7BAC).
int TrackCollision::PlaneHeight(int polygon, int16_t d1, int16_t d2)
{
    int r = Fx::Muls(d1, W(data, polygon + 0x12)) + Fx::Muls(d2, W(data, polygon + 0x14));
    r += W(data, polygon + 0x16) << 5;
    return r >> 6;
}

//object_type_dispatch ($007A40) e as rotinas em $7A8A..$7AB2 (lidas na ROM): 0 = parede (1,
//colisão); 2, 3 e 8 = grama/areia (contam em $C31A, que freia o carro); o resto = 2.
uint8_t TrackCollision::Classify(int polygon, RaceState& race)
{
    switch (data[polygon + 0x18] & 0x0F)
    {
        case 0: return 1;
        case 2: race.Player.SoftCorners++; return 4;
        case 3: race.Player.SoftCorners++; return 8;
        case 8: race.Player.SoftCorners++; return 0x10;
        default: return 2; //1, 4, 13; os tipos 5..7 e 9..12 dividem por zero no original
    }
}

uint8_t TrackCollision::SurfaceType(int polygon)
{
    return data[polygon + 0x18];
}

//object_link_copy_table_lookup ($00714A), lida na ROM: com o polígono sob o centro, trecho,
//índice na linha de corrida ($C704), centro do trecho ($C700), direção da pista (word +$1A com
//o byte baixo zerado) e flags (+$E4 = bit 0: a tabela alternativa de colisão, Tile).
void TrackCollision::UpdateReference(Car& e)
{
    int p = e.CenterPolygon;
    if (p < 0)
        return; //o original sempre tem um ponteiro; aqui, antes do 1º polígono achado
    int d0 = data[p + 0x1B];
    e.Segment = (uint8_t)d0;
    e.PreviousLine = e.Line;
    e.Line = Line(d0);
    int16_t i4 = (int16_t)(d0 * 4);
    e.SegmentCenterX = CenterX(i4);
    e.SegmentCenterZ = CenterZ(i4);
    e.TrackHeading = (int16_t)(W(data, p + 0x1A) & 0xFF00);
    e.SurfaceFlags = data[p + 0x19];
    e.AlternateTable = (uint8_t)((e.SurfaceFlags & 1) != 0 ? 1 : 0);
}

} //namespace vrsim
