//A equipe do box (Docs/04_Render.md). Os 4 mecânicos que a lógica liga e posiciona (RaceState.Pit.CrewActive,
//CrewX/Y/Z, $FF66DC) e anima pelo quadro C026 (0..27, PitStop). Cada
//quadro de cada mecânico tem até 4 modelos (o mecânico na pose, o pneu velho, a roda e o pneu novo; tabela $895B7E,
//romfs:/models/PitCrew/Sequences.txt do tools/pack_pit_crew.py), já posicionados: todos são desenhados na posição do
//mecânico, sem giro e sem interpolação (o estado do tick atual), com o viés de profundidade dos carros.
#pragma once
#include "Renderer.h"
#include "ModelFile.h"
#include "sim.h"

namespace vrrender
{
    class PitCrewView
    {
    public:
        PitCrewView() = default;
        PitCrewView(const PitCrewView&) = delete;
        PitCrewView& operator=(const PitCrewView&) = delete;
        ~PitCrewView() { Free(); }

        bool Load();
        void Free();
        void Draw(Renderer& renderer, vrsim::RaceState& race, bool transparentPass);

    private:
        enum { Crews = 4, Frames = 28, Slots = 4, MaxModels = 128 };

        vrassets::Model models[MaxModels + 1];      //pelo número do Frame_NNN (1..128); só os usados
        int16_t frames[Crews][Frames][Slots] = {};  //número do modelo ou -1
        C3D_Tex palette{};
        bool loaded = false;
    };
}
