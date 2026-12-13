//O HUD da corrida (Docs/05_UI.md): a lista de sprites do SH2 dividida entre as duas telas, o "GOAL" / "GAME OVER",
//o mapa e o ponteiro do conta-giros.
//  - Tela de cima: os registros críticos da lista FF6800 (TIME, contagem, EXTEND TIME, PIT, REVERSE, LAP TIME / BEST
//    LAP, PAUSE), o "GOAL" / "GAME OVER" e o fade, num plano a 1,1 da câmera do HUD: com o 3D, saem da tela na
//    frente da corrida (o deslocamento por olho é o do 3D da terceira pessoa, por padrão 0,2 / 2).
//  - Tela de baixo: o fundo quadriculado do título, o mapa da pista visto de cima (girando com a câmera, o carro no
//    centro) com os pontos dos 15 oponentes, o ponteiro do conta-giros, o resto da lista e o fade.
//Tudo do estado da Sim no tick atual (só o mapa segue a posição interpolada do carro).
#pragma once
#include "Renderer.h"
#include "SpriteBatch.h"
#include "ModelFile.h"
#include "sim.h"
#include <unordered_map>
#include <vector>

namespace vrrender
{
    class RaceHud
    {
    public:
        RaceHud() = default;
        RaceHud(const RaceHud&) = delete;
        RaceHud& operator=(const RaceHud&) = delete;
        ~RaceHud() { Free(); }

        //O atlas e o layout (romfs:/ui/RaceHud), o fundo, a paleta do HUD e os pontos do mapa.
        bool Load();
        void Free();
        //O mapa da pista (romfs:/models/HUD/Map_Track*.vrm).
        bool LoadMap(int trackIndex);

        //Depois do 3D de cada olho. paused: o PAUSE (registro 31) vem da cena da corrida, não da Sim.
        void DrawTop(Renderer& renderer, SpriteBatch& sprites, vrsim::RaceState& race, bool paused);
        //O 3D do HUD de cima: o da terceira pessoa, da VIDEO SETTINGS.
        void SetStereo(float depthOfView, float depthLevel) { stereoDepthOfView = depthOfView; stereoDepthLevel = depthLevel; }
        //A tela de baixo inteira (depois do Renderer::BeginBottom). carX, carZ, yaw: RaceView::MapX/MapZ/MapYaw.
        void DrawBottom(Renderer& renderer, SpriteBatch& sprites, vrsim::RaceState& race, float carX, float carZ, float yaw);

    private:
        float stereoDepthOfView = 0.2f, stereoDepthLevel = 2.0f;
        void DrawList(SpriteBatch& sprites, vrsim::RaceState& race, bool top, bool paused, float originX);
        void DrawRecord(SpriteBatch& sprites, vrsim::RaceState& race, int index, bool top, bool paused, bool board,
            int boardExtra, float originX);
        void TimeRow(SpriteBatch& sprites, const uint8_t* r, int font, int x, int y, bool big, float originX);
        void Glyph(SpriteBatch& sprites, bool big, int font, int glyph, int x, int y, float originX);
        void Sprite(SpriteBatch& sprites, uint32_t pointer, int x, int y, float originX);
        void Needle(SpriteBatch& sprites, vrsim::RaceState& race);
        void EndText(SpriteBatch& sprites, vrsim::RaceState& race);
        void Fade(SpriteBatch& sprites, vrsim::RaceState& race, float x0, float x1);
        void DrawMap(Renderer& renderer, vrsim::RaceState& race, float carX, float carZ, float yaw);
        int Mask(vrsim::RaceState& race, bool top) const;
        static int BoardExtra(vrsim::RaceState& race);

        C3D_Tex atlas{}, back{}, palette{};
        bool loaded = false, mapLoaded = false;
        vrassets::Model map, dots;
        int dotsType = -1;
        std::vector<int> spriteAddresses, spriteRects, smallFont, bigFont;
        std::vector<int> needleVertices, needleQuads, needleColors, needleRecords, mapDotColors;
        std::vector<int> endVertices, endQuads, endColors, endFirstQuad;
        int glyphCount = 15;
        std::unordered_map<uint32_t, int> spriteIndex;
    };
}
