#include "RaceHud.h"
#include "TextureFile.h"
#include "UiLayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace vrsim;

namespace vrrender
{
    namespace
    {
        //Os registros de cada tela: bit i = registro i.
        constexpr int Bits(std::initializer_list<int> records)
        {
            int m = 0;
            for (int i : records)
                m |= 1 << i;
            return m;
        }
        //Tela de cima: TIME (3), o tempo (11), REVERSE (19), LAP TIME / BEST LAP (20) e o tempo do centro (21),
        //EXTEND TIME (22), PIT WORK (23), a contagem (24), PIT START (25), a luz da largada (28) e PAUSE (31).
        const int TopRecords = Bits({ 3, 11, 19, 20, 21, 22, 23, 24, 25, 28, 31 });
        //Tela de baixo: o resto (28 a 30 nunca aparecem na corrida).
        const int BottomRecords = Bits({ 0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 16, 17, 18, 26, 27 });
        //Time Attack (a lista $899300): o 3 é o LAP da contagem das voltas e o 15 a parcial do centro.
        const int TopTimeAttackRecords = Bits({ 15, 19, 20, 21, 22, 23, 24, 25, 28, 31 });
        const int BottomTimeAttackRecords = Bits({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 16, 17, 18, 26, 27 });

        const int PauseRecord = 31, CrosshairRecord = 27;
        const int BoardMask = 0xFF;                      //o placar: registros 0..7
        const int BoardRowLimit = 512, BoardLimit = 320; //$06003D3E / $06003D24, $06003D54
        const int BoardStep = 30, BoardSteps = 11, BoardSlideState = 9; //$434A
        const float BoardSlideScale = 1.5f;              //o placar anda 1,5 vez o caminho do original
        const int Framebuffer = 0x4020000, FramebufferLine = 512, FirstLine = 32;
        const int DigitsDown = 2;                        //os tipos 3, 4 e 6 ficam 2 linhas abaixo do endereço
        const int TimeLabelRecord = 3, TimeRecord = 11;
        const int TimeRaise = 25;                        //o TIME sobe 25 linhas na tela de cima
        const int TopMargin = 8;                         //(240 - 224) / 2
        const int TopOriginX = 40, BottomOriginX = 0;    //os 320 do original centrados na tela

        //O mapa (o original: x 260, 16 unidades por pixel).
        const int MapCenterX = 160, OriginalMapCenterX = 260;
        const float MapUnitsPerPixel = 8.0f;
        const float MapCameraHeight = -400.0f, MapHeight = -500.0f, MapDotsHeight = -499.0f;
        const float MapScale = 32.0f;                    //o modelo do mapa em escala 32 x 1 x 32
        const float MapNear = 1.0f, MapFar = 200.0f;     //a câmera do mapa
        const float UnitsPerWorld = 16.0f, DotHalfSize = 16.0f;
        const int Unlit = 256;
        const int DotCount = 15;

        //O fundo da tela de baixo, no TitleBack (16 x 256).
        const int BackTopLines = 16, BackBottomFirst = 168, BackLines = 192;

        //A câmera do HUD de cima: plano a 1,1, o 3D da terceira pessoa (SetStereo), foco 112 pixels.
        const float PlaneDistance = 1.1f;
        const float Focus = 112.0f, HalfHeight = 120.0f;
        const float FadeMargin = 100.0f;                 //o fade de cima, 0,25 da largura a mais de cada lado (3D)
        const float EndUnits = 4.0f, EndNearestZ = 1.0f;

        //A projeção do ponteiro: 112 x escala (EXTRA << 8) / $10000 pixels por 1024 do modelo.
        const float NeedleProjection = 112.0f * 256.0f / 65536.0f / 1024.0f;
        const float TwoPi = 6.28318530718f;

        uint32_t Long(const uint8_t* p)
        {
            return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
        }

        //Escuridão do fade de FF60D5 (a mesma de DemoScreens).
        float Darkness(int value)
        {
            if (value == -128)
                return 0.0f;
            if (value < 0)
                return (8 + value) / 8.0f;
            if (value == 0)
                return 1.0f;
            return std::min(value, 8) / 8.0f;
        }
    }

    bool RaceHud::Load()
    {
        Free();
        vrassets::UiLayout layout;
        if (!layout.Load("romfs:/ui/RaceHud.txt"))
            return false;
        spriteAddresses = layout.Get("spriteAddresses");
        spriteRects = layout.Get("spriteRects");
        glyphCount = layout.Value("glyphCount", 15);
        smallFont = layout.Get("smallFont");
        bigFont = layout.Get("bigFont");
        needleVertices = layout.Get("needleVertices");
        needleQuads = layout.Get("needleQuads");
        needleColors = layout.Get("needleColors");
        needleRecords = layout.Get("needleRecords");
        mapDotColors = layout.Get("mapDotColors");
        endVertices = layout.Get("endVertices");
        endQuads = layout.Get("endQuads");
        endColors = layout.Get("endColors");
        endFirstQuad = layout.Get("endFirstQuad");
        spriteIndex.clear();
        for (size_t i = 0; i < spriteAddresses.size(); i++)
            spriteIndex[(uint32_t)spriteAddresses[i]] = (int)i;
        if (spriteRects.size() < spriteAddresses.size() * 5)
            return false;

        if (!vrassets::LoadTexture("romfs:/ui/RaceHud.t3x", atlas))
            return false;
        if (!vrassets::LoadTexture("romfs:/ui/TitleBack.t3x", back))
        {
            C3D_TexDelete(&atlas);
            return false;
        }
        if (!vrassets::LoadTexture("romfs:/models/HUD/Palette.t3x", palette))
        {
            C3D_TexDelete(&atlas);
            C3D_TexDelete(&back);
            return false;
        }
        C3D_TexSetWrap(&back, GPU_REPEAT, GPU_REPEAT);

        //Os pontos do mapa: uma malha só de 15 quadrados sem luz, refeita a cada quadro.
        dots.vertices = (vrassets::ModelVertex*)linearAlloc(sizeof(vrassets::ModelVertex) * DotCount * 4);
        dots.indices = (u16*)linearAlloc(sizeof(u16) * DotCount * 6);
        if (!dots.vertices || !dots.indices)
        {
            Free();
            return false;
        }
        dots.vertexCount = DotCount * 4;
        dots.indexCount = DotCount * 6;
        for (int i = 0; i < DotCount; i++)
        {
            const u16 v = (u16)(i * 4);
            //Os triângulos (v, v+1, v+2 / v, v+2, v+3) na ordem inversa: a mesma orientação das faces dos .vrm
            //(tools/convert_models.py), que é a que o culling do Renderer espera.
            const u16 tri[6] = { v, (u16)(v + 2), (u16)(v + 1), v, (u16)(v + 3), (u16)(v + 2) };
            std::memcpy(dots.indices + i * 6, tri, sizeof tri);
        }
        GSPGPU_FlushDataCache(dots.indices, sizeof(u16) * DotCount * 6);
        vrassets::ModelGroup g{};
        std::strcpy(g.name, "MapDots");
        for (int k = 0; k < 3; k++)
        {
            g.min[k] = -1.0e6f;
            g.max[k] = 1.0e6f;
        }
        g.vertexCount = DotCount * 4;
        g.firstIndex[vrassets::MaterialUnlit] = 0;
        g.indexCount[vrassets::MaterialUnlit] = DotCount * 6;
        dots.groups.push_back(g);
        dotsType = -1;
        loaded = true;
        return true;
    }

    void RaceHud::Free()
    {
        if (loaded)
        {
            C3D_TexDelete(&atlas);
            C3D_TexDelete(&back);
            C3D_TexDelete(&palette);
        }
        loaded = false;
        dots.Free();
        map.Free();
        mapLoaded = false;
    }

    bool RaceHud::LoadMap(int trackIndex)
    {
        static const char* const MapNames[] = { "Map_Track0_BigForest", "Map_Track1", "Map_Track2", "Map_Track3", "Map_Track4" };
        map.Free();
        char path[96];
        std::snprintf(path, sizeof path, "romfs:/models/HUD/%s.vrm", MapNames[trackIndex]);
        mapLoaded = map.Load(path);
        return mapLoaded;
    }

    //Os registros desta tela: no placar, a de cima fica com ele (e o PAUSE) e a de baixo com nada.
    int RaceHud::Mask(RaceState& race, bool top) const
    {
        bool timeAttack = TimeAttackRules::IsActive(race);
        int records = top ? (timeAttack ? TopTimeAttackRecords : TopRecords)
            : (timeAttack ? BottomTimeAttackRecords : BottomRecords);
        if (!race.Hud.ResultBoard)
            return records;
        return top ? BoardMask | (TopRecords & (1 << PauseRecord)) : 0;
    }

    //O que falta o placar andar ($434A: até o estado 9 inteiro, 11 passos de 30), vezes boardSlideScale - 1.
    int RaceHud::BoardExtra(RaceState& race)
    {
        if (!race.Hud.ResultBoard)
            return 0;
        int phase = race.Rules.EndSequence >> 2;
        int steps = phase < BoardSlideState ? BoardSteps : phase == BoardSlideState ? BoardSteps - race.Rules.HudSlide : 0;
        return (int)std::lround(std::max(steps, 0) * BoardStep * (BoardSlideScale - 1.0f));
    }

    void RaceHud::DrawTop(Renderer& renderer, SpriteBatch& sprites, RaceState& race, bool paused)
    {
        if (!loaded)
            return;
        float tanHalfX = HalfHeight / Focus * 400.0f / 240.0f;
        sprites.SetOffset(renderer.PlaneShift(PlaneDistance, tanHalfX, stereoDepthOfView, stereoDepthLevel));
        EndText(sprites, race);
        DrawList(sprites, race, true, paused, TopOriginX);
        Fade(sprites, race, -FadeMargin, 400.0f + FadeMargin);
        sprites.SetOffset(0.0f);
    }

    void RaceHud::DrawBottom(Renderer& renderer, SpriteBatch& sprites, RaceState& race, float carX, float carZ, float yaw)
    {
        if (!loaded)
            return;
        //O fundo (sempre atrás do mapa): o xadrez das linhas 0..15 em cima, a linha 16 esticada
        //no meio e o xadrez das linhas 168..191 embaixo, 1:1 com a textura repetindo na horizontal.
        sprites.Begin(320);
        float h = (float)back.height, u1 = 320.0f / back.width;
        int bottomLines = BackLines - BackBottomFirst;
        sprites.Area(back, 0, 0, 320, BackTopLines, 0, 1.0f - 0 / h, u1, 1.0f - BackTopLines / h);
        sprites.Area(back, 0, BackTopLines, 320, 240 - bottomLines, 0, 1.0f - BackTopLines / h, u1,
            1.0f - (BackTopLines + 1) / h);
        sprites.Area(back, 0, 240 - bottomLines, 320, 240, 0, 1.0f - BackBottomFirst / h, u1, 1.0f - BackLines / h);
        sprites.End();
        renderer.ForgetProgram();

        if (race.Hud.MapShown != 0)
            DrawMap(renderer, race, carX, carZ, yaw);

        sprites.Begin(320);
        if (race.Hud.NeedleShown != 0)
            Needle(sprites, race);
        DrawList(sprites, race, false, false, BottomOriginX);
        Fade(sprites, race, 0.0f, 320.0f);
        sprites.End();
    }

    //A câmera do mapa olha para baixo, gira com a câmera da corrida e põe o carro a
    //(MapCenterX - 160) pixels à direita do centro; ortográfica de 120 x 8 unidades para cima e para baixo.
    void RaceHud::DrawMap(Renderer& renderer, RaceState& race, float carX, float carZ, float yaw)
    {
        C3D_Mtx rotation, view, m;
        EulerRotation(rotation, 90.0f, yaw, 0.0f);
        float side = (MapCenterX - 160.0f) * MapUnitsPerPixel;
        C3D_FVec right = Mtx_MultiplyFVec3(&rotation, FVec3_New(1.0f, 0.0f, 0.0f));
        C3D_FVec position = FVec3_New(carX - right.x * side, MapCameraHeight, carZ - right.z * side);
        ViewMatrix(view, rotation, position);
        renderer.SetOrthoCamera(view, 160.0f * MapUnitsPerPixel, 120.0f * MapUnitsPerPixel, MapNear, MapFar);

        if (mapLoaded)
        {
            Mtx_Identity(&m);
            Mtx_Translate(&m, 0.0f, MapHeight, 0.0f, true);
            Mtx_Scale(&m, MapScale, 1.0f, MapScale);
            renderer.DrawModel(map, palette, m, false);
            renderer.DrawModel(map, palette, m, true);
        }

        //Os pontos dos oponentes: quadrados de 32 unidades na cor de cada um, por tick.
        int count = std::min(len(race.Cars) - 1, DotCount);
        if (count <= 0)
            return;
        int type = race.Player.CarType4 >> 2;
        for (int i = 0; i < count; i++)
        {
            Car& e = race.Cars[i + 1];
            float x = e.X / UnitsPerWorld, z = e.Z / UnitsPerWorld;
            int k = type * DotCount + i;
            float color = (float)(((k < (int)mapDotColors.size() ? mapDotColors[k] : 0) >> 8 & 0xFF) + Unlit);
            const float corners[4][2] = { { x - DotHalfSize, z - DotHalfSize }, { x - DotHalfSize, z + DotHalfSize },
                { x + DotHalfSize, z + DotHalfSize }, { x + DotHalfSize, z - DotHalfSize } };
            for (int n = 0; n < 4; n++)
                dots.vertices[i * 4 + n] = { corners[n][0], 0.0f, corners[n][1], 0.0f, 1.0f, 0.0f, color };
        }
        GSPGPU_FlushDataCache(dots.vertices, sizeof(vrassets::ModelVertex) * count * 4);
        dots.groups[0].vertexCount = count * 4;
        dots.groups[0].indexCount[vrassets::MaterialUnlit] = count * 6;
        Mtx_Identity(&m);
        Mtx_Translate(&m, 0.0f, MapDotsHeight, 0.0f, true);
        renderer.DrawModel(dots, palette, m, false);
    }

    void RaceHud::DrawList(SpriteBatch& sprites, RaceState& race, bool top, bool paused, float originX)
    {
        int mask = Mask(race, top);
        int boardExtra = BoardExtra(race);
        for (int i = 0; i < HudList::HudRecords; i++)
            if (mask & (1 << i))
                DrawRecord(sprites, race, i, top, paused, race.Hud.ResultBoard, boardExtra, originX);
    }

    //Um registro como o SH2 o desenha ($06003CB4).
    void RaceHud::DrawRecord(SpriteBatch& sprites, RaceState& race, int index, bool top, bool paused, bool board,
        int boardExtra, float originX)
    {
        const uint8_t* r = race.Hud.Sprites.data() + index * HudList::HudRecordBytes;
        int type = r[0], font = r[1];
        int address = (int)Long(r + 4) - Framebuffer;
        int x = address % FramebufferLine, y = address / FramebufferLine - FirstLine;
        if (index == PauseRecord)
            type = paused ? 1 : 0;
        if (index == CrosshairRecord)
            x += MapCenterX - OriginalMapCenterX;
        if (top && !board && (index == TimeLabelRecord || index == TimeRecord))
            y -= TimeRaise;
        int slide = (int16_t)(r[2] << 8 | r[3]);
        switch (type)
        {
            case 7:
                if (slide < BoardRowLimit)
                    Sprite(sprites, Long(r + 8), x + slide + boardExtra, y, originX);
                break;
            case 0x0A:
                if (slide < BoardLimit)
                    Sprite(sprites, Long(r + 8), x + (slide & ~3) + boardExtra, y, originX);
                break;
            case 8:
                if (slide < BoardLimit)
                    TimeRow(sprites, r, font, x + (slide & ~3) + boardExtra, y, false, originX);
                break;
            case 1:
            case 9:
                Sprite(sprites, Long(r + 8), x, y, originX);
                break;
            case 2:
            case 3:
                TimeRow(sprites, r, font, x, y, type == 3, originX);
                break;
            case 4:
                if (r[10] != 0)
                    Glyph(sprites, true, font, r[10], x, y + DigitsDown, originX);
                Glyph(sprites, true, font, r[11], x + 8, y + DigitsDown, originX);
                break;
            case 6:
            {
                bool leading = true;
                for (int c = 0; c < 3; c++)
                {
                    int digit = r[9 + c];
                    leading &= digit == 0 && c < 2;
                    if (!leading)
                        Glyph(sprites, true, font, digit, x + c * 8, y + DigitsDown, originX);
                }
                break;
            }
            default:
                break;
        }
    }

    //Tipos 2, 3 e 8: bytes 8 e 9 (pulados se 0), 10, ', 11, 12, ", 13, 14, 15, 8 pixels por caractere.
    void RaceHud::TimeRow(SpriteBatch& sprites, const uint8_t* r, int font, int x, int y, bool big, float originX)
    {
        if (big)
            y += DigitsDown;
        const int row[10] = { r[8], r[9], r[10], 10, r[11], r[12], 11, r[13], r[14], r[15] };
        for (int c = 0; c < 10; c++)
            if (c > 1 || row[c] != 0)
                Glyph(sprites, big, font, row[c], x + c * 8, y, originX);
    }

    void RaceHud::Glyph(SpriteBatch& sprites, bool big, int font, int glyph, int x, int y, float originX)
    {
        const std::vector<int>& table = big ? bigFont : smallFont;
        int k = (std::max(0, std::min(font, 2)) * glyphCount + glyph) * 2;
        if (glyph < 0 || glyph >= glyphCount || k + 1 >= (int)table.size())
            return;
        sprites.Image(atlas, table[k], table[k + 1], 8, big ? 16 : 8, (int)originX + x, TopMargin + y);
    }

    void RaceHud::Sprite(SpriteBatch& sprites, uint32_t pointer, int x, int y, float originX)
    {
        auto it = spriteIndex.find(pointer);
        if (it == spriteIndex.end())
            return;
        const int* s = spriteRects.data() + it->second * 5;
        sprites.Image(atlas, s[0], s[1], s[2], s[3], (int)originX + x + s[4], TopMargin + y);
    }

    //O ponteiro ($CAD0, registro FF6740): o modelo de pé girado no sentido horário por FF674C ($2000 = volta; $800
    //aponta para a direita), centrado em (160 + x, 112 - y) do registro. Por baixo da lista, como no original.
    void RaceHud::Needle(SpriteBatch& sprites, RaceState& race)
    {
        int type = race.Player.CarType4 >> 2;
        if (type < 0 || type * 3 + 2 >= (int)needleRecords.size())
            return;
        int y = race.Hud.NeedleY >= 0 ? race.Hud.NeedleY : needleRecords[type * 3 + 1]; //$CAA0 no Time Attack
        float pivotX = 160.0f + needleRecords[type * 3], pivotY = 112.0f - y;
        float scale = needleRecords[type * 3 + 2] * NeedleProjection;
        float angle = race.Hud.Needle * (TwoPi / 0x2000);
        float sn = std::sin(angle), cs = std::cos(angle);
        for (int q = 0; q * 4 + 3 < (int)needleQuads.size() && q * 2 + 1 < (int)needleColors.size(); q++)
        {
            //A cor no canto do texel (needleColors), sem o meio texel: a amostragem cai no mesmo texel.
            float u = needleColors[q * 2] / (float)atlas.width, v = 1.0f - needleColors[q * 2 + 1] / (float)atlas.height;
            float xy[8];
            for (int n = 0; n < 4; n++)
            {
                int vertex = needleQuads[q * 4 + n] * 2;
                float mx = needleVertices[vertex] * scale, my = -needleVertices[vertex + 1] * scale;
                xy[n * 2] = BottomOriginX + pivotX + mx * cs - my * sn;
                xy[n * 2 + 1] = TopMargin + pivotY + mx * sn + my * cs;
            }
            sprites.Polygon(atlas, xy, u, v);
        }
    }

    //O "GOAL" / "GAME OVER" (FF6754, $06001E7E): o modelo plano girado em torno do x, na altura e
    //distância do registro (x 4), projetado com o foco de 112 pixels a partir do centro da tela de cima.
    void RaceHud::EndText(SpriteBatch& sprites, RaceState& race)
    {
        int model = race.Hud.EndSprite - 1;
        if (model < 0 || model + 1 >= (int)endFirstQuad.size() || model * 2 + 1 >= (int)endColors.size())
            return;
        int first = endFirstQuad[model], count = endFirstQuad[model + 1] - first;
        float u = (endColors[model * 2] + 0.5f) / atlas.width, v = 1.0f - (endColors[model * 2 + 1] + 0.5f) / atlas.height;
        float angle = race.Hud.EndAngle * (TwoPi / 0x2000);
        float sn = std::sin(angle), cs = std::cos(angle);
        float offsetY = race.Hud.EndY * EndUnits, offsetZ = race.Hud.EndZ * EndUnits;
        for (int q = 0; q < count; q++)
        {
            float xy[8];
            bool ok = true;
            for (int n = 0; n < 4; n++)
            {
                int k = (first + q) * 4 + n;
                if (k >= (int)endQuads.size() || endQuads[k] * 3 + 2 >= (int)endVertices.size())
                {
                    ok = false;
                    break;
                }
                int vi = endQuads[k] * 3;
                float mx = endVertices[vi], my = endVertices[vi + 1], mz = endVertices[vi + 2];
                float y = my * cs + mz * sn + offsetY;
                float z = std::max(mz * cs - my * sn + offsetZ, EndNearestZ);
                xy[n * 2] = 200.0f + mx * Focus / z;
                xy[n * 2 + 1] = HalfHeight - y * Focus / z;
            }
            if (ok)
                sprites.Polygon(atlas, xy, u, v);
        }
    }

    //O fade de saída ($B6DA, FF60D5) por cima de tudo, por alpha.
    void RaceHud::Fade(SpriteBatch& sprites, RaceState& race, float x0, float x1)
    {
        float dark = Darkness(race.Screen.Fade);
        if (dark <= 0.0f)
            return;
        sprites.Fill(x0, 0.0f, x1, 240.0f, (u32)std::lround(dark * 255.0f));
    }
}
