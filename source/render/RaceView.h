//A vista 3D da corrida e da demo (Docs/04_Render.md). Guarda o estado de antes do tick e desenha cada quadro
//entre ele e o atual.
//
//Conversão: x e z do 68000 / 16 e alturas / 256 = unidades de mundo; ângulos do SH2 ($2000 = volta) em graus pelo
//caminho curto; a rotação da câmera é a EulerRotation (z, depois x, depois y).
#pragma once
#include "Renderer.h"
#include "ModelFile.h"
#include "CarView.h"
#include "SceneryView.h"
#include "PitCrewView.h"
#include "sim.h"

namespace vrrender
{
    //A VIDEO SETTINGS das OPTIONS: o LoD dos oponentes, o céu sem pontilhado e o 3D (o DEPTH OF VIEW nas duas
    //vistas, o DEPTH LEVEL só na terceira pessoa).
    struct VideoOptions
    {
        bool carLod = true, smoothSky = false;
        float depthOfView = 0.2f, depthLevel = 2.0f;
    };

    class RaceView
    {
    public:
        RaceView() = default;
        RaceView(const RaceView&) = delete;
        RaceView& operator=(const RaceView&) = delete;
        ~RaceView() { Free(); }

        //A pista (0 Big Forest .. 4 Sand Park): Track.vrm, Palette.t3x e Sky.t3x de romfs:/tracks/<pista>; e os
        //carros do tipo carType (CarView), com a cor de cada oponente pelo aiProfileIndex. withCrew: os mecânicos do
        //box (PitCrewView), só na corrida (a demo não os desenha).
        bool Load(int trackIndex, int carType, const std::vector<int>& aiProfileIndex, bool withCrew = false);
        void Free();

        //A VIDEO SETTINGS: na largada e, na pausa, a cada mudança. O céu liso (SkySmooth.t3x) só fica na memória com a
        //opção ligada.
        void SetVideo(const VideoOptions& options);

        //Antes de cada tick (e na largada): o que o quadro interpola.
        void Store(vrsim::RaceState& race, vrsim::Car& car);

        //Um quadro, t entre o tick anterior e o atual (0, 1/3, 2/3).
        void Draw(Renderer& renderer, vrsim::RaceState& race, vrsim::Car& car, float t);

        //O que o último Draw usou para o mapa da tela de baixo (RaceHud::DrawBottom): a posição do carro em unidades
        //de mundo e o giro da câmera (graus).
        float MapX() const { return mapX; }
        float MapZ() const { return mapZ; }
        float MapYaw() const { return mapYaw; }

    private:
        vrassets::Model track;
        CarView cars;
        SceneryView scenery;
        PitCrewView crew;
        C3D_Tex palette{}, sky{}, skySmooth{};
        bool loaded = false, smoothLoaded = false;
        int trackIndex = 0;
        VideoOptions video;
        float mapX = 0.0f, mapZ = 0.0f, mapYaw = 0.0f;
        int16_t previousX = 0, previousZ = 0, previousSky = 0;
        vrsim::SceneRecord previous;
    };
}
