//O logo SEGA da abertura, como na ROM japonesa (Docs/07_Flow.md). Instalação $894BD6: 50 quadros pretos; a vinheta
//começa 25 quadros depois. A vinheta (romfs:/sound/SFX/SEGALOGO.vrs, o PWM do SH2) vem da ROM japonesa, quando
//presente, gravada no build por tools/rom_sounds.py com o BizHawk, ou da pasta sound/ do usuário; sem ela, o logo
//fica mudo. Laço $894D6E, um tick a cada 3 quadros, estados C082 ($14DC6):
//  Clear: zera os contadores;
//  Delay: A006 = 1 tick, depois a primeira imagem ($90F872);
//  Wipe:  as 27 imagens de $14F82[C084], uma por tick (START pula para a última, C084 = $1A);
//  Hold:  a última, 40 ticks;
//  Fade:  9 passos (A008 = $0902, $14ED2: cores x 8/8 .. 0/8), e então a demo da vez.
//Tela de cima só com o 2D (preta em volta); a de baixo preta. A demo entra direto, sem a Loading (cena leve).
#include "Game.h"
#include "InputScript.h"
#include <cstdio>
#include "TextureFile.h"
#include "SoundFile.h"
#include "UiLayout.h"

namespace vrflow
{
    namespace
    {
        const int WaitFrames = 50, SoundFrame = 25, FramesPerTick = 3, HoldTicks = 0x28, FadeSteps = 9;
        const int Left = 40, Top = 8;                  //a área de 320 x 224 do original na tela de cima
        const int JingleChannel = 7;                    //livre: 0..6 são do RaceSound
        enum class LogoState { Clear, Delay, Wipe, Hold, Fade, Done };
    }

    SceneId RunLogo(Game& game)
    {
        game.sound.StopAll();
        consoleClear();
        vrassets::UiLayout layout;
        C3D_Tex texture{};
        if (!layout.Load("romfs:/ui/SegaLogo.txt") || !vrassets::LoadTexture("romfs:/ui/SegaLogo.t3x", texture))
            return SceneId::Demo;
        const std::vector<int>& rects = layout.Get("rects");
        const std::vector<int>& frames = layout.Get("frames");
        int first = layout.Value("first"), x = Left + layout.Value("position"), y = Top + layout.Get("position")[1];
        vrassets::Sound jingleSound;
        vraudio::Voice jingle;
        jingle.Bind(JingleChannel);
        bool hasJingle = vraudio::Available() && jingleSound.Load("romfs:/sound/SFX/SEGALOGO.vrs");

        LogoState state = LogoState::Clear;
        int frame = 0, counter = 0, image = -1;
        float shade = 1.0f;
        bool startPressed = false;
        while (state != LogoState::Done && aptMainLoop())
        {
            vrdebug::ScanInput();
            u32 down = vrdebug::KeysDown();
            game.ToggleStats(down, vrdebug::KeysHeld());
            //O original lê o controle uma vez por tick: o aperto vale até o próximo.
            //START, SELECT, A ou Y (A e Y são o confirmar do 3DS; no original só o START).
            if (down & (KEY_START | KEY_SELECT | KEY_A | KEY_Y))
                startPressed = true;
            for (int k = 0; k < game.logicPerDraw && state != LogoState::Done; k++)
            {
                if (frame == SoundFrame && hasJingle)
                    jingle.Play(jingleSound, false);
                if (frame >= WaitFrames && (frame - WaitFrames) % FramesPerTick == 0)
                {
                    switch (state)
                    {
                        case LogoState::Clear:      //$14DDA
                            counter = 1;
                            state = LogoState::Delay;
                            break;
                        case LogoState::Delay:      //$14DEC
                            if (--counter <= 0)
                            {
                                state = LogoState::Wipe;
                                counter = 0;
                                image = first;
                            }
                            break;
                        case LogoState::Wipe:       //$14E08
                            if (startPressed)
                                counter = (int)frames.size() - 1;
                            image = frames[counter];
                            if (++counter >= (int)frames.size())
                            {
                                state = LogoState::Hold;
                                counter = HoldTicks;
                            }
                            break;
                        case LogoState::Hold:       //$14E44: no último tick o fade já começa (8/8)
                            if (--counter <= 0)
                            {
                                state = LogoState::Fade;
                                counter = FadeSteps - 1;
                                shade = counter / 8.0f;
                            }
                            break;
                        case LogoState::Fade:       //$14E6C: cores x (A008 - 1) / 8
                            if (counter == 0)
                                state = LogoState::Done;
                            else
                                shade = --counter / 8.0f;
                            break;
                        case LogoState::Done:
                            break;
                    }
                    startPressed = false;
                }
                frame++;
            }
            jingle.Update();

            vrrender::Renderer& renderer = game.renderer;
            vrrender::SpriteBatch& sprites = game.sprites;
            renderer.BeginFrame();
            sprites.NewFrame();
            renderer.SetViewWindow(0, 0);
            renderer.BeginEye(0);
            sprites.Begin(400);
            if (image >= 0 && state != LogoState::Done && 4 * image + 3 < (int)rects.size())
            {
                u32 c = (u32)(shade * 255.0f + 0.5f);
                sprites.Image(texture, rects[4 * image], rects[4 * image + 1], rects[4 * image + 2],
                    rects[4 * image + 3], x, y, (c << 24) | (c << 16) | (c << 8) | 0xFF);
            }
            sprites.End();
            if (!game.showStats)
                renderer.BeginBottom();
            renderer.EndFrame();
            if (game.showStats && frame % 60 < game.logicPerDraw)
                game.PrintHeader("LOGO SEGA");
        }
        //A vinheta acaba antes do fade (a ROM também a deixa terminar sozinha); se ainda tocar, para.
        jingle.Stop();
        C3D_TexDelete(&texture);
        return SceneId::Demo;
    }
}
