//Os carros na cena (Docs/04_Render.md): o carro do jogador, os efeitos dele e os 15 oponentes, com os modelos de
//um tipo de carro (romfs:/models/Cars/<tipo>, montados pelo Assembly.txt do tools/pack_cars.py) e os de
//romfs:/models/Effects.
//
//Todos os materiais dos carros têm o viés de profundidade: 2 unidades na direção da câmera.
#pragma once
#include "Renderer.h"
#include "ModelFile.h"
#include "sim.h"
#include <vector>

namespace vrrender
{
    class CarView
    {
    public:
        CarView() = default;
        CarView(const CarView&) = delete;
        CarView& operator=(const CarView&) = delete;
        ~CarView() { Free(); }

        //O tipo (0 Formula, 1 Stock Car, 2 Prototype) e a cor de cada oponente (aiProfileIndex >> 4).
        bool Load(int carType, const std::vector<int>& aiProfileIndex);
        //O CAR LOD da VIDEO SETTINGS: desligado, o médio e o longe viram o de perto, com as rodas.
        void SetCarLod(bool on) { carLod = on; }
        void Free();

        //Antes do tick: o estado atual dos oponentes vira o anterior.
        void Store(vrsim::RaceState& race);

        //O carro do jogador em carPos (o centro interpolado), entre os registros a e b.
        void DrawPlayer(Renderer& renderer, const C3D_FVec& carPos, vrsim::RaceState& race, const vrsim::SceneRecord& a,
            const vrsim::SceneRecord& b, float t, bool transparentPass);
        void DrawOpponents(Renderer& renderer, vrsim::RaceState& race, float t, bool transparentPass);

        //O cockpit (vista 0; hle.c cockpit_matrices), no espaço da câmera do
        //cockpit: height e distance = o deslocamento interpolado da câmera, em unidades de mundo.
        void DrawCockpit(Renderer& renderer, vrsim::RaceState& race, const vrsim::SceneRecord& a,
            const vrsim::SceneRecord& b, float t, float height, float distance, bool transparentPass);

    private:
        enum { PartBody, PartFrontWheel1, PartFrontWheel2, PartRearAxle, PartShadow, PartCount };
        enum { Colors = 4, Details = 3, Opponents = 15 };
        bool carLod = true;
        enum { Sequences = 5, MaxFrames = 11, EffectRecords = 8 };

        void DrawEffects(Renderer& renderer, const C3D_Mtx& root, vrsim::RaceState& race, bool transparentPass);

        //O registro de desenho de um oponente ($36DE).
        struct Record
        {
            int16_t x, y, z, ax, ay, az, w1, w2;
        };
        static Record Read(vrsim::Car& c, vrsim::RaceState& race);
        static bool Hidden(vrsim::Car& c, vrsim::RaceState& race);

        vrassets::Model parts[PartCount];
        C3D_FVec partPosition[PartCount] = {};
        vrassets::Model opponentModels[Colors][Details];
        vrassets::Model opponentWheels[2];
        C3D_FVec opponentWheelPosition[2] = {};
        //O cockpit: o corpo, o volante (filho do corpo) e as rodas da frente (o Stock
        //Car e o Prototype não têm).
        vrassets::Model cockpitBody, steeringWheel;
        C3D_FVec steeringPosition = {};
        vrassets::Model cockpitWheels[2];
        C3D_FVec cockpitWheelPosition[2] = {};
        int cockpitWheelCount = 0;
        C3D_Tex palette{};
        //Os efeitos (romfs:/models/Effects): as 5 sequências de modelos e a posição dos 8 registros (sem o espelho).
        vrassets::Model effectFrames[Sequences][MaxFrames];
        int effectFrameCount[Sequences] = {};
        C3D_FVec effectPosition[EffectRecords] = {};
        C3D_Tex effectPalette{};
        bool loaded = false;
        int opponentColor[Opponents] = {};
        std::vector<Record> previous;
    };
}
