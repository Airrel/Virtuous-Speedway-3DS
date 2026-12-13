#include "DemoScreens.h"
#include "TextureFile.h"
#include <cmath>

using namespace vrsim;

namespace vrrender
{
    namespace
    {
        const float Lines = 224.0f;
        const float TextureHeight = 256.0f;   //os logos no canto de cima à esquerda de texturas de 512 x 256
        const float TextureWidth = 512.0f;
        const int Half = 96;                  //linhas de cada metade do logo
        const int FirstLine = 16;             //a faixa fixa de cima (e a de baixo, 208..223)
        const int LogoLeft = 40;              //coluna da tela da coluna 0 do logo ((400 - 320) / 2)
        const int Seam = 120;                 //linha da tela onde as metades se encontram
        const float BackWidth = 16.0f;        //TitleBack: um período do xadrez
        const int LogoWidth = 320, LogoHeight = 192;
        //A célula da fonte do ranking e a margem da sobreposição (8 linhas em cima).
        const int GlyphWidth = 8, GlyphCell = 16, GlyphsPerRow = 16, RowChars = 28, TopMargin = 8;
        const u32 Dimmed = 0x595959FF;        //Color(0,35; 0,35; 0,35)

        //Escuridão do fade de FF60D5: entrada -1 .. -8, $80 normal, saída 1 .. 8 e 0 no fim.
        float Darkness(int value)
        {
            if (value == -128)
                return 0.0f;
            if (value < 0)
                return (8 + value) / 8.0f;
            if (value == 0)
                return 1.0f;
            return (value < 8 ? value : 8) / 8.0f;
        }
    }

    int DemoScreens::Px(float line)
    {
        return (int)std::lround(line * 240.0f / Lines);
    }

    DemoScreens::Sprite DemoScreens::MakeSprite(const vrassets::UiLayout& layout, const char* rect, const char* position)
    {
        Sprite s;
        const std::vector<int>& r = layout.Get(rect);
        const std::vector<int>& p = layout.Get(position);
        if (r.size() >= 4)
        {
            s.u = r[0];
            s.v = r[1];
            s.width = r[2];
            s.height = r[3];
        }
        if (p.size() >= 2)
        {
            s.x = p[0];
            s.y = p[1];
        }
        return s;
    }

    bool DemoScreens::Load()
    {
        Free();
        vrassets::UiLayout layout;
        if (!layout.Load("romfs:/ui/DemoOverlay.txt"))
            return false;
        header = MakeSprite(layout, "sprites.header", "positions.header");
        ranking = MakeSprite(layout, "sprites.ranking", "positions.ranking");
        sega = MakeSprite(layout, "sprites.sega", "positions.sega");
        pressStart = MakeSprite(layout, "sprites.pressStart", "positions.pressStart");
        for (int i = 0; i < 5; i++)
        {
            char key[32];
            std::snprintf(key, sizeof key, "sprites.track%d", i);
            tracks[i] = MakeSprite(layout, key, "positions.track");
        }
        rows = layout.Get("rows");
        glyphHeight = layout.Value("glyphHeight", 14);
        if (rows.size() < 2 * DemoOverlay::RankingRows)
            return false;
        if (!vrassets::LoadTexture("romfs:/ui/TitleLogo.t3x", logo))
            return false;
        if (!vrassets::LoadTexture("romfs:/ui/TitleBigLogo.t3x", bigLogo))
        {
            C3D_TexDelete(&logo);
            return false;
        }
        if (!vrassets::LoadTexture("romfs:/ui/TitleBack.t3x", back))
        {
            C3D_TexDelete(&logo);
            C3D_TexDelete(&bigLogo);
            return false;
        }
        if (!vrassets::LoadTexture("romfs:/ui/DemoOverlay.t3x", overlay))
        {
            C3D_TexDelete(&logo);
            C3D_TexDelete(&bigLogo);
            C3D_TexDelete(&back);
            return false;
        }
        //O fundo quadriculado repete nas duas direções (16 colunas na largura toda; linhas além do logo).
        C3D_TexSetWrap(&back, GPU_REPEAT, GPU_REPEAT);
        loaded = true;
        return true;
    }

    void DemoScreens::Free()
    {
        if (loaded)
        {
            C3D_TexDelete(&logo);
            C3D_TexDelete(&bigLogo);
            C3D_TexDelete(&back);
            C3D_TexDelete(&overlay);
        }
        loaded = false;
    }

    //As linhas from..to da tela (pixels inteiros) com as linhas da imagem a partir de
    //firstRow. back: o fundo na largura toda, u em períodos de 16 com a coluna 0 da textura na coluna 0 do logo;
    //senão o logo, 1:1.
    void DemoScreens::Strip(SpriteBatch& sprites, C3D_Tex& tex, int from, int to, int firstRow, bool isBack)
    {
        int count = to - from;
        if (count <= 0)
            return;
        float v0 = 1.0f - firstRow / TextureHeight, v1 = 1.0f - (firstRow + count) / TextureHeight;
        if (isBack)
            sprites.Area(tex, 0.0f, from, 400.0f, to, -LogoLeft / BackWidth, v0, (400 - LogoLeft) / BackWidth, v1);
        else
            sprites.Area(tex, LogoLeft, from, LogoLeft + LogoWidth, to, 0.0f, v0, LogoWidth / TextureWidth, v1);
    }

    void DemoScreens::DrawTop(SpriteBatch& sprites, RaceState& race)
    {
        if (!loaded)
            return;
        //As metades do logo nas faixas fechando ($BDD6): a de cima desce da faixa até a borda edge; a de baixo sobe da
        //faixa a partir da borda. Atrás de cada uma, o fundo quadriculado na largura toda.
        int rowsShown = race.Demo.CurtainDrawn != 0 ? race.Demo.CurtainLine - FirstLine : 0;
        if (rowsShown > 0)
        {
            int barTop = Px(FirstLine), barBottom = Px(Lines - FirstLine);
            int edge = Px(FirstLine + rowsShown);
            Strip(sprites, back, barTop, edge, barTop - edge + Half, true);
            int from = edge - Half > barTop ? edge - Half : barTop;
            Strip(sprites, logo, from, edge, from - edge + Half, false);
            edge = Px(Lines - FirstLine - rowsShown);
            Strip(sprites, back, edge, barBottom, Half, true);
            Strip(sprites, logo, edge, edge + Half < barBottom ? edge + Half : barBottom, Half, false);
        }
        //O "V.R." grande (FF6850), linhas 24..216 da tela.
        if (race.Demo.BigLogo != 0)
            sprites.Area(bigLogo, LogoLeft, Seam - Half, LogoLeft + LogoWidth, Seam + Half, 0.0f, 1.0f,
                LogoWidth / TextureWidth, 1.0f - 2 * Half / TextureHeight);
        //"PRESS START BUTTON" (FF6830): x do original + 40, a linha na escala do 3D.
        if (race.Demo.PressStart != 0)
            sprites.Image(overlay, pressStart.u, pressStart.v, pressStart.width, pressStart.height,
                LogoLeft + pressStart.x, Px(pressStart.y));
        //O fade (FF60D5), em preto por cima de tudo.
        float dark = Darkness(race.Screen.Fade);
        if (dark > 0.0f)
            sprites.Fill(0.0f, 0.0f, 400.0f, 240.0f, (u32)std::lround(dark * 255.0f));
    }

    void DemoScreens::DrawBottom(SpriteBatch& sprites, RaceState& race, PhysicsTables& tables)
    {
        if (!loaded)
            return;
        //O logo, 320 x 192 no meio da tela de 320 x 240, escurecido enquanto o cabeçalho do ranking está ligado.
        int top = (240 - LogoHeight) / 2;
        sprites.Area(logo, 0.0f, top, LogoWidth, top + LogoHeight, 0.0f, 1.0f, LogoWidth / TextureWidth,
            1.0f - LogoHeight / TextureHeight, race.Overlay.Header != 0 ? Dimmed : 0xFFFFFFFF);

        //As sobreposições ($BE68), na tela do original com 8 linhas de margem em cima.
        auto sprite = [&](const Sprite& s) {
            sprites.Image(overlay, s.u, s.v, s.width, s.height, s.x, s.y + TopMargin);
        };
        if (race.Overlay.Header != 0)
            sprite(header);
        if (race.Overlay.Ranking != 0)
            sprite(ranking);
        if (race.Overlay.TrackName != 0 && race.Track >= 0 && race.Track < 5)
            sprite(tracks[race.Track]);
        if (race.Overlay.Sega != 0)
            sprite(sega);
        for (int i = 0; i < DemoOverlay::RankingRows; i++)
        {
            RankingRow& row = race.Overlay.Rows[i];
            if (row.Reveal == 0)
                continue;
            //$060041A4: positivo, os primeiros caracteres; negativo, pula os primeiros (apagando).
            int from = row.Reveal > 0 ? 0 : -row.Reveal, to = row.Reveal > 0 ? row.Reveal : RowChars;
            text.assign(RowChars, 0);
            DemoOverlay::RankingText(row, tables, text);
            for (int c = from; c < to && c < RowChars && c < (int)text.size(); c++)
            {
                int code = text[c];
                if (code == 0 || code == ' ')
                    continue;
                sprites.Image(overlay, (code % GlyphsPerRow) * GlyphWidth, (code / GlyphsPerRow) * GlyphCell, GlyphWidth,
                    glyphHeight, rows[i * 2] + c * GlyphWidth, rows[i * 2 + 1] + TopMargin);
            }
        }
    }
}
