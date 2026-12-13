#include "CarView.h"
#include "TextureFile.h"
#include <cstdio>
#include <cstring>

using namespace vrsim;

namespace vrrender
{
    namespace
    {
        const char* const CarFolders[] = { "Type0_Formula", "Type1_StockCar", "Type2_Prototype" };
        const char* const PartRoles[] = { "Body", "FrontWheel1", "FrontWheel2", "RearAxle", "Shadow" };
        const char* const DetailNames[] = { "Near", "Mid", "Far" };
        //Os efeitos (o Models.json extraído dos efeitos): as sequências e os 8 registros de FF6178 ($3F86): a
        //sequência e o espelho (flag 2) de cada um, na ordem dos registros.
        const char* const SequenceNames[] = { "Smoke", "Sparks", "Exhaust", "Grass", "Dirt" };
        const int SequenceFrames[] = { 8, 11, 10, 8, 8 };
        const int RecordSequence[] = { 0, 0, 1, 2, 3, 3, 4, 4 };
        const bool RecordMirrored[] = { true, false, false, false, true, false, true, false };
        const float UnitsPerWorld = 16.0f;
        const float HeightPerWorld = 256.0f;
        //Viés de profundidade dos carros: 2 unidades resolvem 99,8% das rodas abaixo do chão (medido em simulação).
        const float CarDepthBias = 2.0f;

        bool LoadPart(vrassets::Model& model, const char* folder, const char* name)
        {
            char path[128];
            std::snprintf(path, sizeof path, "romfs:/models/Cars/%s/%s.vrm", folder, name);
            return model.Load(path);
        }

        //A matriz de uma peça filha: parent · T(posição) · rotação.
        void Child(C3D_Mtx& out, const C3D_Mtx& parent, const C3D_FVec& position, const C3D_Mtx& rotation)
        {
            C3D_Mtx t = parent;
            Mtx_Translate(&t, position.x, position.y, position.z, true);
            Mtx_Multiply(&out, &t, &rotation);
        }
    }

    bool CarView::Load(int carType, const std::vector<int>& aiProfileIndex)
    {
        Free();
        const char* folder = CarFolders[carType];
        char path[128];
        std::snprintf(path, sizeof path, "romfs:/models/Cars/%s/Assembly.txt", folder);
        FILE* f = std::fopen(path, "r");
        if (!f)
            return false;
        bool ok = true;
        int found = 0, wheels = 0, effects = 0;
        bool body = false, steering = false;
        cockpitWheelCount = 0;
        char line[160], kind[32], role[32], name[32];
        float x, y, z;
        while (ok && std::fgets(line, sizeof line, f))
        {
            if (std::sscanf(line, "%31s", kind) != 1)
                continue;
            if (std::strcmp(kind, "part") == 0 && std::sscanf(line, "%*s %31s %31s %f %f %f", role, name, &x, &y, &z) == 5)
            {
                for (int i = 0; i < PartCount; i++)
                    if (std::strcmp(role, PartRoles[i]) == 0)
                    {
                        ok = LoadPart(parts[i], folder, name);
                        partPosition[i] = FVec3_New(x, y, z);
                        found |= 1 << i;
                    }
            }
            else if (std::strcmp(kind, "cockpitBody") == 0 && std::sscanf(line, "%*s %31s", name) == 1)
                ok = body = LoadPart(cockpitBody, folder, name);
            else if (std::strcmp(kind, "cockpitWheel") == 0 && cockpitWheelCount < 2
                && std::sscanf(line, "%*s %31s %f %f %f", name, &x, &y, &z) == 4)
            {
                ok = LoadPart(cockpitWheels[cockpitWheelCount], folder, name);
                cockpitWheelPosition[cockpitWheelCount++] = FVec3_New(x, y, z);
            }
            else if (std::strcmp(kind, "steeringWheel") == 0 && std::sscanf(line, "%*s %31s %f %f %f", name, &x, &y, &z) == 4)
            {
                ok = steering = LoadPart(steeringWheel, folder, name);
                steeringPosition = FVec3_New(x, y, z);
            }
            else if (std::strcmp(kind, "opponentWheel") == 0 && wheels < 2
                && std::sscanf(line, "%*s %31s %f %f %f", name, &x, &y, &z) == 4)
            {
                ok = LoadPart(opponentWheels[wheels], folder, name);
                opponentWheelPosition[wheels++] = FVec3_New(x, y, z);
            }
            else if (std::strcmp(kind, "effect") == 0 && effects < EffectRecords
                && std::sscanf(line, "%*s %f %f %f", &x, &y, &z) == 3)
                effectPosition[effects++] = FVec3_New(x, y, z);
        }
        std::fclose(f);
        ok = ok && found == (1 << PartCount) - 1 && wheels == 2 && effects == EffectRecords && body && steering;
        for (int c = 0; ok && c < Colors; c++)
            for (int d = 0; ok && d < Details; d++)
            {
                std::snprintf(name, sizeof name, "Opponent_Color%d_%s", c, DetailNames[d]);
                ok = LoadPart(opponentModels[c][d], folder, name);
            }
        for (int s = 0; ok && s < Sequences; s++)
            for (int k = 0; ok && k < SequenceFrames[s]; k++)
            {
                std::snprintf(path, sizeof path, "romfs:/models/Effects/%s_%02d.vrm", SequenceNames[s], k);
                ok = effectFrames[s][k].Load(path);
                effectFrameCount[s] = k + 1;
            }
        std::snprintf(path, sizeof path, "romfs:/models/Cars/%s/Palette.t3x", folder);
        if (!ok || !vrassets::LoadTexture(path, palette))
        {
            Free();
            return false;
        }
        if (!vrassets::LoadTexture("romfs:/models/Effects/Palette.t3x", effectPalette))
        {
            C3D_TexDelete(&palette);
            Free();
            return false;
        }
        for (int i = 0; i < Opponents; i++)
            opponentColor[i] = i < (int)aiProfileIndex.size() ? (aiProfileIndex[i] >> 4) & 3 : 0;
        loaded = true;
        return true;
    }

    void CarView::Free()
    {
        if (loaded)
        {
            C3D_TexDelete(&palette);
            C3D_TexDelete(&effectPalette);
        }
        loaded = false;
        for (auto& s : effectFrames)
            for (auto& m : s)
                m.Free();
        for (auto& p : parts)
            p.Free();
        for (auto& c : opponentModels)
            for (auto& m : c)
                m.Free();
        for (auto& w : opponentWheels)
            w.Free();
        cockpitBody.Free();
        steeringWheel.Free();
        for (auto& w : cockpitWheels)
            w.Free();
        cockpitWheelCount = 0;
        previous.clear();
    }

    CarView::Record CarView::Read(Car& c, RaceState& race)
    {
        Record r;
        r.x = c.X;
        r.y = (int16_t)(race.Player.DrawHeight + c.Height);
        r.z = c.Z;
        r.ax = (int16_t)-(c.GroundPitch >> 3);
        r.ay = (int16_t)((int16_t)(c.Heading + c.SpinHeading) >> 3);
        r.az = (int16_t)-(c.GroundRoll >> 3);
        r.w1 = (int16_t)(c.WheelRotation >> 3);
        r.w2 = (int16_t)(c.RearWheelRotation >> 3);
        return r;
    }

    //$3706 (o cruzamento de Highland): com o jogador na tabela alternativa ou na vista alta, não desenha quem está
    //em polígono com o bit 3 de +$19; com o jogador num deles, quem está na tabela alternativa.
    bool CarView::Hidden(Car& c, RaceState& race)
    {
        Car& player = race.Cars[0];
        if (player.AlternateTable != 0 || race.Camera.HighView != 0)
            return (c.SurfaceFlags & 8) != 0;
        return (player.SurfaceFlags & 8) != 0 && c.AlternateTable != 0;
    }

    void CarView::Store(RaceState& race)
    {
        int n = len(race.Cars) - 1;
        if (n > Opponents)
            n = Opponents;
        if (n < 0)
            n = 0;
        previous.resize(n);
        for (int i = 0; i < n; i++)
            previous[i] = Read(race.Cars[i + 1], race);
    }

    void CarView::DrawPlayer(Renderer& renderer, const C3D_FVec& carPos, RaceState& race, const SceneRecord& a,
        const SceneRecord& b, float t, bool transparentPass)
    {
        //PLAYER_CAR, peças e sombra: flag 2 no cockpit, 0 escondido na vista 3; sem sombra na batida forte.
        if (!loaded || b.Cockpit || b.Hidden)
            return;
        C3D_Mtx root, rotation, moved;
        EulerRotation(rotation, -AngleLerp(a.CarAX, b.CarAX, t), -AngleLerp(a.CarAY, b.CarAY, t),
            -AngleLerp(a.CarAZ, b.CarAZ, t));
        Mtx_Identity(&moved);
        Mtx_Translate(&moved, carPos.x, carPos.y, carPos.z, true);
        Mtx_Multiply(&root, &moved, &rotation);

        float spin = AngleLerp(a.WheelAX, b.WheelAX, t);
        float steer = AngleLerp(a.WheelAY, b.WheelAY, t);
        C3D_Mtx wheel, axle, none, m;
        EulerRotation(wheel, -spin, -steer, 0.0f);
        EulerRotation(axle, -spin, 0.0f, 0.0f);
        Mtx_Identity(&none);
        //As rodas à vista na troca de pneus ($3CC4, FF6128): bits 0 e 1 as da frente, 2 e 3 o eixo de trás.
        int bits = race.Pit.Wheels;
        const bool shown[PartCount] = { true, (bits & 1) != 0, (bits & 2) != 0, (bits & 0x0C) != 0, !b.NoShadow };
        const C3D_Mtx* rotations[PartCount] = { &none, &wheel, &wheel, &axle, &none };
        //Viés por objeto: corpo, rodas, eixo e sombra recuam todos pela origem do carro, como se fossem uma malha só,
        //para a ordem de profundidade entre as peças não mudar.
        renderer.SetBiasRoot(&root);
        for (int i = 0; i < PartCount; i++)
        {
            if (!shown[i])
                continue;
            Child(m, root, partPosition[i], *rotations[i]);
            renderer.DrawModel(parts[i], palette, m, transparentPass, CarDepthBias);
        }
        renderer.SetBiasRoot(nullptr);
        DrawEffects(renderer, root, race, transparentPass);
    }

    //Os 8 registros de efeito ($3F86) na matriz do carro, cada um deslocado pela posição dele; com flag 2 a matriz é
    //espelhada da esquerda para a direita (hle.c): escala x -1, com o x da posição trocado de sinal. O quadro de
    //cada um vem da lógica (CarEffects, $9B54); -1 = nenhum. Com o carro escondido o SH2 pula os efeitos.
    void CarView::DrawEffects(Renderer& renderer, const C3D_Mtx& root, RaceState& race, bool transparentPass)
    {
        EffectsState& e = race.Effects;
        const int frames[EffectRecords] = { e.Smoke, e.Smoke, e.Sparks, e.Exhaust, e.GrassLeft, e.GrassRight, e.DirtLeft,
            e.DirtRight };
        C3D_Mtx m;
        for (int i = 0; i < EffectRecords; i++)
        {
            int s = RecordSequence[i];
            if (frames[i] < 0 || frames[i] >= effectFrameCount[s])
                continue;
            C3D_FVec p = effectPosition[i];
            //Stock Car: o x da fumaça a cada tick (FF617A/FF618E, $9B04), em 1/256; -1 = o da tabela.
            int16_t smokeX = i == 0 ? e.SmokeX : i == 1 ? e.SmokeMirrorX : -1;
            if (smokeX >= 0)
                p.x = smokeX / 256.0f;
            m = root;
            if (RecordMirrored[i])
            {
                Mtx_Translate(&m, -p.x, p.y, p.z, true);
                Mtx_Scale(&m, -1.0f, 1.0f, 1.0f);
            }
            else
                Mtx_Translate(&m, p.x, p.y, p.z, true);
            renderer.DrawModel(effectFrames[s][frames[i]], effectPalette, m, transparentPass, CarDepthBias,
                RecordMirrored[i]);
        }
    }

    //No espaço da câmera do cockpit (rotação identidade): a base em T(0, -altura, distância) · Rx(-arfagem), com a
    //arfagem da câmera + a do carro (C0C8); as rodas penduram nela; o corpo gira ainda Rz(rolagem da câmera + a do
    //carro) e o volante, filho do corpo, Rz(-C088). Os materiais são os do carro, com o viés.
    void CarView::DrawCockpit(Renderer& renderer, RaceState& race, const SceneRecord& a, const SceneRecord& b, float t,
        float height, float distance, bool transparentPass)
    {
        if (!loaded)
            return;
        float pitch = AngleLerp((int16_t)(a.CameraAX + a.CarAX), (int16_t)(b.CameraAX + b.CarAX), t);
        float roll = AngleLerp((int16_t)(a.CameraAZ + a.CarAZ), (int16_t)(b.CameraAZ + b.CarAZ), t);
        C3D_Mtx base, moved, rotation, body, m;
        Mtx_Identity(&moved);
        Mtx_Translate(&moved, 0.0f, -height, distance, true);
        EulerRotation(rotation, -pitch, 0.0f, 0.0f);
        Mtx_Multiply(&base, &moved, &rotation);
        EulerRotation(rotation, 0.0f, 0.0f, roll);
        Mtx_Multiply(&body, &base, &rotation);
        renderer.DrawModel(cockpitBody, palette, body, transparentPass, CarDepthBias);
        EulerRotation(rotation, 0.0f, 0.0f, -AngleLerp(a.SteeringWheelAZ, b.SteeringWheelAZ, t));
        Child(m, body, steeringPosition, rotation);
        renderer.DrawModel(steeringWheel, palette, m, transparentPass, CarDepthBias);
        //As rodas do cockpit na troca de pneus ($3CC4, FF6128): bits 0 e 1, as da frente (as únicas no cockpit).
        EulerRotation(rotation, -AngleLerp(a.WheelAX, b.WheelAX, t), -AngleLerp(a.WheelAY, b.WheelAY, t), 0.0f);
        for (int i = 0; i < cockpitWheelCount; i++)
        {
            if ((race.Pit.Wheels & (1 << (i & 1))) == 0)
                continue;
            Child(m, base, cockpitWheelPosition[i], rotation);
            renderer.DrawModel(cockpitWheels[i], palette, m, transparentPass, CarDepthBias);
        }
    }

    void CarView::DrawOpponents(Renderer& renderer, RaceState& race, float t, bool transparentPass)
    {
        if (!loaded)
            return;
        int n = (int)previous.size();
        if (n > len(race.Cars) - 1)
            n = len(race.Cars) - 1;
        C3D_Mtx root, moved, rotation, wheel, m;
        for (int i = 0; i < n; i++)
        {
            Car& c = race.Cars[i + 1];
            int detail = Hidden(c, race) ? 0 : c.DrawDetail & 0xFF;
            if (detail < 1 || detail > Details)
                continue;
            //CAR LOD desligado: o médio e o longe viram o de perto.
            if (!carLod)
                detail = 1;
            const Record& a = previous[i];
            Record b = Read(c, race);
            Mtx_Identity(&moved);
            Mtx_Translate(&moved, LinearLerp(a.x, b.x, t) / UnitsPerWorld, LinearLerp(a.y, b.y, t) / HeightPerWorld,
                LinearLerp(a.z, b.z, t) / UnitsPerWorld, true);
            EulerRotation(rotation, -AngleLerp(a.ax, b.ax, t), -AngleLerp(a.ay, b.ay, t), -AngleLerp(a.az, b.az, t));
            Mtx_Multiply(&root, &moved, &rotation);
            renderer.DrawModel(opponentModels[opponentColor[i]][detail - 1], palette, root, transparentPass, CarDepthBias);
            if (detail == 1)
            {
                EulerRotation(wheel, -AngleLerp(a.w1, b.w1, t), 0.0f, 0.0f);
                Child(m, root, opponentWheelPosition[0], wheel);
                renderer.DrawModel(opponentWheels[0], palette, m, transparentPass, CarDepthBias);
                EulerRotation(wheel, -AngleLerp(a.w2, b.w2, t), 0.0f, 0.0f);
                Child(m, root, opponentWheelPosition[1], wheel);
                renderer.DrawModel(opponentWheels[1], palette, m, transparentPass, CarDepthBias);
            }
        }
    }
}
