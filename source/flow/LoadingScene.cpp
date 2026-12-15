//A cena Loading: "LOADING" e o progresso em 20 blocos na tela de cima, na fonte amarela 8 x 16 do SH2 (a do ranking
//da demo, ui/DemoOverlay), no canto de baixo à esquerda da tela, a 8 pixels das bordas, com um ponto por bloco logo
//depois do texto ("LOADING....."). A cena anterior já saiu da memória (a pesada nunca coexiste com a próxima). Carrega
//em passos, com os pontos andando a cada um, e espera 1 s com a barra cheia antes de entrar.
#include "Game.h"
#include "InputScript.h"
#include <cstdio>
#include "TextureFile.h"

namespace vrflow
{
    namespace
    {
        const int TotalBlocks = 20, WaitFrames = 60;
        const int Margin = 8;                           //a distância do canto de baixo à esquerda
        const int GlyphWidth = 8, GlyphCell = 16, GlyphsPerRow = 16, GlyphHeight = 14, BlockStep = 8;
        const char* const Title = "LOADING";
        const char BarGlyph = '.';                      //amarelo como as letras (o "-" é branco)

        void Glyph(vrrender::SpriteBatch& sprites, C3D_Tex& font, char c, int x, int y)
        {
            if (c == ' ')
                return;
            sprites.Image(font, (c % GlyphsPerRow) * GlyphWidth, (c / GlyphsPerRow) * GlyphCell, GlyphWidth,
                GlyphHeight, x, y);
        }

        void Draw(Game& game, C3D_Tex& font, int blocks)
        {
            vrrender::Renderer& renderer = game.renderer;
            vrrender::SpriteBatch& sprites = game.sprites;
            renderer.BeginFrame();
            sprites.NewFrame();
            renderer.SetViewWindow(0, 0);
            renderer.BeginEye(0);
            sprites.Begin(400);
            const int length = 7;
            int x = Margin, y = 240 - Margin - GlyphHeight;
            for (int c = 0; c < length; c++)
                Glyph(sprites, font, Title[c], x + c * GlyphWidth, y);
            x += length * GlyphWidth;
            for (int b = 0; b < blocks; b++)
                Glyph(sprites, font, BarGlyph, x + b * BlockStep, y);
            sprites.End();
            if (!game.showStats)
                renderer.BeginBottom();
            renderer.EndFrame();
        }

        //Os passos da corrida: os arquivos da pista, os modelos e texturas (RaceView) e o mapa da tela de baixo.
        bool LoadRace(Game& game, C3D_Tex& font)
        {
            game.raceAssets.reset(new RaceAssets());
            RaceAssets& a = *game.raceAssets;
            Draw(game, font, 0);
            if (!LoadTrack(game.raceTrack, a.files, game.raceCar))
                return false;
            Draw(game, font, 6);
            if (!a.view.Load(game.raceTrack, game.raceCar, game.tables.aiProfileIndex, true))
                return false;
            Draw(game, font, 17);
            return game.raceHud.LoadMap(game.raceTrack);
        }
    }

    SceneId RunLoading(Game& game)
    {
        game.sound.StopAll();
        consoleClear();
        C3D_Tex font{};
        if (!vrassets::LoadTexture("romfs:/ui/DemoOverlay.t3x", font))
            return SceneId::Quit;
        bool ok = true;
        if (game.afterLoading == SceneId::Race)
            ok = LoadRace(game, font);
        for (int i = 0; ok && i < WaitFrames && aptMainLoop(); i++)
        {
            vrdebug::ScanInput();
            u32 down = vrdebug::KeysDown();
            game.ToggleStats(down, vrdebug::KeysHeld());
            Draw(game, font, TotalBlocks);
            if (game.showStats)
                game.PrintHeader("LOADING");
        }
        C3D_TexDelete(&font);
        if (!ok)
        {
            game.raceAssets.reset();
            consoleClear();
            std::printf("Erro: arquivos da corrida em %s\n", Tracks[game.raceTrack]);
            return SceneId::Logo;
        }
        return game.afterLoading;
    }
}
