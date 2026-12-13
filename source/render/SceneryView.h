//O cenário animado da pista (Docs/04_Render.md). Big Forest: a roda-gigante e o barco-viking (base e peça); Bay
//Bridge: a barreira listrada, a torre e o moinho com as pás; Highland: a estátua, cujo rumo muda a cada tick;
//Acropolis e Sand Park: só a faixa START/C.P. (os 12 quadros de romfs:/models/Banners), que todas as pistas têm.
#pragma once
#include "Renderer.h"
#include "ModelFile.h"
#include "sim.h"

namespace vrrender
{
    class SceneryView
    {
    public:
        SceneryView() = default;
        SceneryView(const SceneryView&) = delete;
        SceneryView& operator=(const SceneryView&) = delete;
        ~SceneryView() { Free(); }

        bool Load(int trackIndex);
        void Free();

        //Antes do tick: a rolagem atual de cada peça (ou o rumo, na estátua) vira a anterior.
        void Store(vrsim::RaceState& race);
        //Os objetos são todos sem luz (VR_Unlit): uma passada só, a opaca.
        void Draw(Renderer& renderer, vrsim::RaceState& race, float t);

    private:
        enum { MaxItems = 3, BannerFrames = 12 };

        struct Item
        {
            int record = 0;        //o registro de FF65B0 da base
            bool hasPiece = false; //a peça móvel, presa à base (o registro seguinte)
            bool spins = false;    //o rumo da base muda a cada tick (a estátua)
            vrassets::Model base, piece;
            int16_t previous = 0;  //a rolagem da peça (ou o rumo, em spins) antes do tick
        };

        Item items[MaxItems];
        int itemCount = 0;
        vrassets::Model banner[BannerFrames];  //0..5 START, 6..11 C.P.
        C3D_Tex palette{}, bannerPalette{};
        bool loaded = false;
    };
}
