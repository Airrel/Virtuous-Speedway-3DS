#include "SceneryView.h"
#include "TextureFile.h"
#include <cstdio>

using namespace vrsim;

namespace vrrender
{
    namespace
    {
        const float UnitsPerWorld = 16.0f;
        const float HeightPerWorld = 256.0f;
        const float DegreesPerUnit = 360.0f / 0x2000;

        //Os objetos de cada pista: o registro da base, o modelo dela e o da peça (nullptr: objeto
        //sozinho). Big Forest: os pares "animated" do Models.json extraído do cenário, nos registros 0-1 e 2-3.
        struct ItemSpec
        {
            int record;
            const char* base;
            const char* piece;
        };
        const ItemSpec BigForestItems[] = { { 0, "Structure_2A1498", "FerrisWheel" }, { 2, "Structure_2A1DBE", "Boat" } };
        const ItemSpec BayBridgeItems[] = { { 0, "StripedBarrier", nullptr }, { 1, "Tower", nullptr },
            { 2, "Windmill_House", "Windmill_Blades" } };
        const ItemSpec HighlandItems[] = { { 0, "Statue", nullptr } };
        const int HighlandTrack = 3;
        const char* const BannerKinds[] = { "START", "CP" };

        bool LoadModel(vrassets::Model& model, const char* folder, const char* name)
        {
            char path[128];
            std::snprintf(path, sizeof path, "romfs:/models/%s/%s.vrm", folder, name);
            return model.Load(path);
        }

        //A matriz de um objeto no mundo: T(x/16, y/256, z/16) · Ry(-rumo), com a escala do x local (a largura).
        void Place(C3D_Mtx& out, const SceneryRecord& r, float headingDeg, float scaleX)
        {
            C3D_Mtx moved, rotation;
            Mtx_Identity(&moved);
            Mtx_Translate(&moved, r.X / UnitsPerWorld, r.Y / HeightPerWorld, r.Z / UnitsPerWorld, true);
            EulerRotation(rotation, 0.0f, -headingDeg, 0.0f);
            Mtx_Multiply(&out, &moved, &rotation);
            if (scaleX != 1.0f)
                Mtx_Scale(&out, scaleX, 1.0f, 1.0f);
        }
    }

    bool SceneryView::Load(int trackIndex)
    {
        Free();
        const ItemSpec* specs = nullptr;
        int count = 0;
        if (trackIndex == 0) { specs = BigForestItems; count = 2; }
        else if (trackIndex == 1) { specs = BayBridgeItems; count = 3; }
        else if (trackIndex == HighlandTrack) { specs = HighlandItems; count = 1; }
        bool ok = true;
        for (int i = 0; ok && i < count; i++)
        {
            Item& item = items[i];
            item.record = specs[i].record;
            item.hasPiece = specs[i].piece != nullptr;
            item.spins = trackIndex == HighlandTrack;
            item.previous = 0;
            ok = LoadModel(item.base, "Scenery", specs[i].base) && (!item.hasPiece || LoadModel(item.piece, "Scenery", specs[i].piece));
        }
        itemCount = count;
        char name[32];
        for (int k = 0; ok && k < BannerFrames; k++)
        {
            std::snprintf(name, sizeof name, "Banner_%s_%d", BannerKinds[k / 6], k % 6);
            ok = LoadModel(banner[k], "Banners", name);
        }
        if (!ok || !vrassets::LoadTexture("romfs:/models/Scenery/Palette.t3x", palette))
        {
            Free();
            return false;
        }
        if (!vrassets::LoadTexture("romfs:/models/Banners/Palette.t3x", bannerPalette))
        {
            C3D_TexDelete(&palette);
            Free();
            return false;
        }
        loaded = true;
        return true;
    }

    void SceneryView::Free()
    {
        if (loaded)
        {
            C3D_TexDelete(&palette);
            C3D_TexDelete(&bannerPalette);
        }
        loaded = false;
        for (Item& item : items)
        {
            item.base.Free();
            item.piece.Free();
        }
        itemCount = 0;
        for (auto& b : banner)
            b.Free();
    }

    void SceneryView::Store(RaceState& race)
    {
        int n = (int)race.Scenery.Pieces.size();
        for (int i = 0; i < itemCount; i++)
        {
            Item& item = items[i];
            if (item.hasPiece && item.record + 1 < n)
                item.previous = race.Scenery.Pieces[item.record + 1].AZ;
            else if (item.spins && item.record < n)
                item.previous = race.Scenery.Pieces[item.record].AY;
        }
    }

    void SceneryView::Draw(Renderer& renderer, RaceState& race, float t)
    {
        if (!loaded)
            return;
        int n = (int)race.Scenery.Pieces.size();
        C3D_Mtx root, m, moved, rotation;
        for (int i = 0; i < itemCount; i++)
        {
            Item& item = items[i];
            if (item.record + (item.hasPiece ? 1 : 0) >= n)
                continue;
            const SceneryRecord& b = race.Scenery.Pieces[item.record];
            if (b.Flag == 0)
                continue;   //fora do alcance
            //A estátua gira (interpolada); as outras bases têm rumo fixo, e a barreira salta, sem interpolar.
            float heading = item.spins ? AngleLerp(item.previous, b.AY, t) : b.AY * DegreesPerUnit;
            if (!item.hasPiece)
            {
                //Sozinho (flag 1, como a faixa): a largura (+$E / 256) só no x local, depois do rumo (hle.c).
                Place(root, b, heading, b.Extra / 256.0f);
                renderer.DrawModel(item.base, palette, root, false, 0.0f, b.Extra < 0);
                continue;
            }
            Place(root, b, heading, 1.0f);
            renderer.DrawModel(item.base, palette, root, false);
            //A peça fica relativa à base com os 3 eixos na unidade da altura ($06001B1C, hle.c: << 8), girada só
            //pela rolagem.
            const SceneryRecord& p = race.Scenery.Pieces[item.record + 1];
            moved = root;
            Mtx_Translate(&moved, p.X / HeightPerWorld, p.Y / HeightPerWorld, p.Z / HeightPerWorld, true);
            EulerRotation(rotation, 0.0f, 0.0f, -AngleLerp(item.previous, p.AZ, t));
            Mtx_Multiply(&m, &moved, &rotation);
            renderer.DrawModel(item.piece, palette, m, false);
        }

        //A faixa START/C.P. (FF659C) troca de quadro por tick, sem interpolação.
        const SceneryRecord& f = race.Scenery.Banner;
        if (f.Flag != 0 && f.Frame >= 0 && f.Frame < BannerFrames)
        {
            Place(root, f, f.AY * DegreesPerUnit, f.Extra / 256.0f);
            renderer.DrawModel(banner[f.Frame], bannerPalette, root, false, 0.0f, f.Extra < 0);
        }
    }
}
