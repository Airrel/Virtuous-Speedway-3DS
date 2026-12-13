#include "PitCrewView.h"
#include "TextureFile.h"
#include <cstdio>

using namespace vrsim;

namespace vrrender
{
    namespace
    {
        const float UnitsPerWorld = 16.0f;    //como no resto da corrida (CarView, RaceView)
        const float HeightPerWorld = 256.0f;
        const float CrewDepthBias = 2.0f;     //o mesmo dos carros (CarView)
    }

    bool PitCrewView::Load()
    {
        Free();
        FILE* f = std::fopen("romfs:/models/PitCrew/Sequences.txt", "rb");
        if (!f)
            return false;
        bool ok = true;
        for (int c = 0; ok && c < Crews; c++)
            for (int k = 0; ok && k < Frames; k++)
            {
                int n[Slots];
                ok = std::fscanf(f, "%d %d %d %d", &n[0], &n[1], &n[2], &n[3]) == Slots;
                for (int s = 0; ok && s < Slots; s++)
                {
                    ok = n[s] == -1 || (n[s] >= 1 && n[s] <= MaxModels);
                    frames[c][k][s] = (int16_t)n[s];
                }
            }
        std::fclose(f);
        char path[64];
        for (int c = 0; ok && c < Crews; c++)
            for (int k = 0; ok && k < Frames; k++)
                for (int s = 0; ok && s < Slots; s++)
                {
                    int n = frames[c][k][s];
                    if (n < 0 || models[n].vertices)
                        continue;
                    std::snprintf(path, sizeof path, "romfs:/models/PitCrew/Frame_%03d.vrm", n);
                    ok = models[n].Load(path);
                }
        if (!ok || !vrassets::LoadTexture("romfs:/models/PitCrew/Palette.t3x", palette))
        {
            Free();
            return false;
        }
        loaded = true;
        return true;
    }

    void PitCrewView::Free()
    {
        if (loaded)
            C3D_TexDelete(&palette);
        loaded = false;
        for (auto& m : models)
            m.Free();
    }

    //O mecânico ligado mostra o quadro C026 limitado a 0..27.
    void PitCrewView::Draw(Renderer& renderer, RaceState& race, bool transparentPass)
    {
        if (!loaded)
            return;
        PitState& pit = race.Pit;
        for (int i = 0; i < Crews && i < (int)pit.CrewActive.size(); i++)
        {
            if (!pit.CrewActive[i])
                continue;
            int frame = pit.CrewFrame < 0 ? 0 : pit.CrewFrame > Frames - 1 ? Frames - 1 : pit.CrewFrame;
            C3D_Mtx m;
            Mtx_Identity(&m);
            Mtx_Translate(&m, pit.CrewX[i] / UnitsPerWorld, pit.CrewY[i] / HeightPerWorld, pit.CrewZ[i] / UnitsPerWorld,
                true);
            for (int s = 0; s < Slots; s++)
            {
                int n = frames[i][frame][s];
                if (n >= 0)
                    renderer.DrawModel(models[n], palette, m, transparentPass, CrewDepthBias);
            }
        }
    }
}
