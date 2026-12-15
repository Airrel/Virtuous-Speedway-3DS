//A VIDEO SETTINGS e a CONTROL SETTINGS das OPTIONS, gravadas no save (gameplaySettings, com os mesmos rótulos da
//reimplementação anterior em C#, para os saves serem intercambiáveis). Lidas do save a cada consulta (as listas têm
//poucos itens); o arquivo é escrito no Flush, ao sair da página.
#pragma once
#include <3ds.h>
#include "SaveSystem.h"
#include "RaceView.h"

namespace vrflow
{
    //VideoSettings: CAR LOD (padrão ligado, como no original), SMOOTH SKY (padrão desligado) e o 3D em décimos: DEPTH
    //OF VIEW (o fator do efeito, 0..10, nas duas vistas) e DEPTH LEVEL (a distância do plano da tela, 1..30, só na
    //terceira pessoa). Os padrões 0,2 e 2,0 foram escolhidos testando no aparelho.
    namespace VideoSettings
    {
        static constexpr const char* CarLodLabel = "CarLod";
        static constexpr const char* SmoothSkyLabel = "SmoothSky";
        static constexpr const char* DepthOfViewLabel = "StereoDepthOfView";
        static constexpr const char* DepthLevelLabel = "StereoDepthLevel";
        const int DefaultDepthOfView = 2, DefaultDepthLevel = 20;
        const int MinDepthOfView = 0, MaxDepthOfView = 10, MinDepthLevel = 1, MaxDepthLevel = 30;   //até 3,0: acima disso o 3D cansava a vista

        inline int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

        inline bool CarLod(SaveSystem& s) { return s.GetGameplaySetting(CarLodLabel, 1) != 0; }
        inline void SetCarLod(SaveSystem& s, bool on) { s.SetGameplaySetting(CarLodLabel, on ? 1 : 0); }
        inline bool SmoothSky(SaveSystem& s) { return s.GetGameplaySetting(SmoothSkyLabel, 0) != 0; }
        inline void SetSmoothSky(SaveSystem& s, bool on) { s.SetGameplaySetting(SmoothSkyLabel, on ? 1 : 0); }
        inline int DepthOfViewTenths(SaveSystem& s)
        {
            return Clamp(s.GetGameplaySetting(DepthOfViewLabel, DefaultDepthOfView), MinDepthOfView, MaxDepthOfView);
        }
        inline int DepthLevelTenths(SaveSystem& s)
        {
            return Clamp(s.GetGameplaySetting(DepthLevelLabel, DefaultDepthLevel), MinDepthLevel, MaxDepthLevel);
        }
        inline void StepDepthOfView(SaveSystem& s, int step)
        {
            s.SetGameplaySetting(DepthOfViewLabel, Clamp(DepthOfViewTenths(s) + step, MinDepthOfView, MaxDepthOfView));
        }
        inline void StepDepthLevel(SaveSystem& s, int step)
        {
            s.SetGameplaySetting(DepthLevelLabel, Clamp(DepthLevelTenths(s) + step, MinDepthLevel, MaxDepthLevel));
        }
        //O DEFAULT da página: os dois valores do 3D de volta ao padrão.
        inline void ResetStereo(SaveSystem& s)
        {
            s.SetGameplaySetting(DepthOfViewLabel, DefaultDepthOfView);
            s.SetGameplaySetting(DepthLevelLabel, DefaultDepthLevel);
        }
        inline vrrender::VideoOptions Options(SaveSystem& s)
        {
            vrrender::VideoOptions o;
            o.carLod = CarLod(s);
            o.smoothSky = SmoothSky(s);
            o.depthOfView = DepthOfViewTenths(s) * 0.1f;
            o.depthLevel = DepthLevelTenths(s) * 0.1f;
            return o;
        }
    }

    //RaceBindings: o botão do 3DS de cada ação da corrida (save BindButton0..4). Os menus e a pausa não mudam; esquerda
    //e direita ficam no d-pad e no Circle Pad; START e SELECT são reservados. Troca: se outra ação tinha o botão, ela
    //fica com o antigo desta. O Y acelera também enquanto nenhuma ação o usa.
    namespace RaceBindings
    {
        enum Action { Accel = 0, Brake = 1, ShiftUp = 2, ShiftDown = 3, View = 4, Count = 5 };
        enum Button { None = 0, A = 1, B = 2, X = 3, Y = 4, L = 5, R = 6, ZL = 7, ZR = 8, Buttons = 9 };
        //Os padrões: A acelera, B freia, R e L trocam a marcha, X a câmera.
        const Button Defaults[Count] = { A, B, R, L, X };
        const char* const Names[Buttons] = { "-", "A", "B", "X", "Y", "L", "R", "ZL", "ZR" };
        const u32 Keys[Buttons] = { 0, KEY_A, KEY_B, KEY_X, KEY_Y, KEY_L, KEY_R, KEY_ZL, KEY_ZR };

        inline const char* Label(int action)
        {
            static const char* const labels[Count] = { "BindButton0", "BindButton1", "BindButton2", "BindButton3",
                "BindButton4" };
            return labels[action];
        }

        inline Button Get(SaveSystem& s, int action)
        {
            int b = s.GetGameplaySetting(Label(action), Defaults[action]);
            return b > 0 && b < Buttons ? (Button)b : Defaults[action];
        }

        inline void Set(SaveSystem& s, int action, Button b)
        {
            Button old = Get(s, action);
            for (int j = 0; j < Count; j++)
                if (j != action && Get(s, j) == b)
                    s.SetGameplaySetting(Label(j), old);
            s.SetGameplaySetting(Label(action), b);
        }

        inline void ResetDefaults(SaveSystem& s)
        {
            for (int i = 0; i < Count; i++)
                s.SetGameplaySetting(Label(i), Defaults[i]);
        }

        //As teclas de cada ação (Load, uma vez na largada) e a do Y extra (0 se alguma ação usa o Y).
        struct Map
        {
            u32 keys[Count] = {};
            u32 extraAccel = 0;

            void Load(SaveSystem& s)
            {
                extraAccel = KEY_Y;
                for (int i = 0; i < Count; i++)
                {
                    Button b = Get(s, i);
                    keys[i] = Keys[b];
                    if (b == Y)
                        extraAccel = 0;
                }
            }
        };

        //O primeiro botão escolhível apertado (a espera da página), ou None.
        inline Button Pressed(u32 down)
        {
            for (int b = 1; b < Buttons; b++)
                if (down & Keys[b])
                    return (Button)b;
            return None;
        }
    }
}
