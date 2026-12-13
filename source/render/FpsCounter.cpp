#include "FpsCounter.h"
#include "TextureFile.h"

namespace vrrender
{
    namespace
    {
        //A célula da fonte da Loading: 8 x 16, 16 por linha, 14 linhas de desenho.
        const int GlyphWidth = 8, GlyphCell = 16, GlyphsPerRow = 16, GlyphHeight = 14;
        //O canto inferior direito do texto, 4 pixels para dentro das bordas.
        const int Right = 320 - 4, Bottom = 240 - 4;
    }

    bool FpsCounter::Load()
    {
        Free();
        loaded = vrassets::LoadTexture("romfs:/ui/DemoOverlay.t3x", font);
        return loaded;
    }

    void FpsCounter::Free()
    {
        if (loaded)
            C3D_TexDelete(&font);
        loaded = false;
    }

    void FpsCounter::Overlay(void* self, bool bottomDrawn)
    {
        static_cast<FpsCounter*>(self)->Frame(bottomDrawn);
    }

    void FpsCounter::Frame(bool bottomDrawn)
    {
        //Um quadro a mais; passado 1 s, o valor arredondado de quadros / tempo.
        u64 now = svcGetSystemTick();
        if (start == 0)
            start = now;
        frames++;
        double seconds = (double)(now - start) / SYSCLOCK_ARM11;
        if (seconds >= 1.0)
        {
            value = (int)(frames / seconds + 0.5);
            frames = 0;
            start = now;
        }
        if (!bottomDrawn || !loaded || !sprites)
            return;
        //"00" antes da primeira medida (valor 0); os dígitos saem do último para o primeiro, alinhados à direita.
        char text[8];
        int n = 0, v = value;
        do
        {
            text[n++] = (char)('0' + v % 10);
            v /= 10;
        } while (v > 0 && n < (int)sizeof text);
        if (value == 0)
            text[n++] = '0';
        sprites->Begin(320);
        for (int i = 0; i < n; i++)
        {
            char c = text[i];
            sprites->Image(font, (c % GlyphsPerRow) * GlyphWidth, (c / GlyphsPerRow) * GlyphCell, GlyphWidth, GlyphHeight,
                Right - (i + 1) * GlyphWidth, Bottom - GlyphHeight);
        }
        sprites->End();
    }
}
