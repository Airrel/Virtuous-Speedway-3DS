#include "RaceView.h"
#include "TextureFile.h"
#include <cmath>
#include <cstdio>

using namespace vrsim;

namespace vrrender
{
    namespace
    {
        const char* const TrackNames[] = { "BigForest", "BayBridge", "Acropolis", "Highland", "SandPark" };

        const float UnitsPerWorld = 16.0f;    //x e z do 68000 / 16 = unidade de mundo
        const float HeightPerWorld = 256.0f;  //alturas e distâncias da câmera / 256
        const float FarZ = 255.0f;            //far da câmera de cima
        const float BaseFovDeg = 90.0f;       //field of view vertical da câmera de cima
        //Near por vista: 2 contra o z-fighting das faixas; 1 nas vistas 0 e 1 (e
        //nas transições que passam por elas); 0,875 no cockpit parado.
        const float NearClose = 1.0f, NearFar = 2.0f, NearCockpit = 0.875f;
        const float SkyWindow = 400.0f * 224.0f / 240.0f;
        //O 3D da terceira pessoa vem da VIDEO SETTINGS (padrão 0,2 / 2,0); no cockpit, o DEPTH OF VIEW dela e o plano da
        //tela a 0,2.
        const float CockpitDepthLevel = 0.2f;
        //A câmera do cockpit: 90°, near 0,02, far 4; desenha depois de limpar só a profundidade.
        const float CockpitFovDeg = 90.0f, CockpitNear = 0.02f, CockpitFar = 4.0f;

        float Near(RaceState& race)
        {
            bool isNear = (race.Camera.ViewX4 >> 2) <= 1
                || (race.Camera.Transitioning != 0 && (race.Camera.TransitionIndex >> 4) <= 1);
            bool isCockpit = (race.Camera.ViewX4 >> 2) == 0 && race.Camera.Transitioning == 0;
            return isCockpit ? NearCockpit : isNear ? NearClose : NearFar;
        }

        //FF60CC: a distância da projeção; $100 = o campo de visão normal.
        float FieldOfView(int16_t focus)
        {
            float half = BaseFovDeg * 0.5f * (float)M_PI / 180.0f;
            if (focus > 0 && focus != 0x100)
                half = std::atan(std::tan(half) * 0x100 / focus);
            return 2.0f * half;
        }
    }

    bool RaceView::Load(int trackIndex, int carType, const std::vector<int>& aiProfileIndex, bool withCrew)
    {
        Free();
        this->trackIndex = trackIndex;
        if (!cars.Load(carType, aiProfileIndex) || !scenery.Load(trackIndex) || (withCrew && !crew.Load()))
            return false;
        char path[96];
        std::snprintf(path, sizeof path, "romfs:/tracks/%s/Track.vrm", TrackNames[trackIndex]);
        if (!track.Load(path))
            return false;
        std::snprintf(path, sizeof path, "romfs:/tracks/%s/Palette.t3x", TrackNames[trackIndex]);
        if (!vrassets::LoadTexture(path, palette))
            return false;
        std::snprintf(path, sizeof path, "romfs:/tracks/%s/Sky.t3x", TrackNames[trackIndex]);
        if (!vrassets::LoadTexture(path, sky))
        {
            C3D_TexDelete(&palette);
            return false;
        }
        //O céu repete na horizontal: a textura de 1024 é uma volta inteira do rumo.
        C3D_TexSetWrap(&sky, GPU_REPEAT, GPU_REPEAT);
        loaded = true;
        SetVideo(video);
        return true;
    }

    void RaceView::SetVideo(const VideoOptions& options)
    {
        video = options;
        cars.SetCarLod(options.carLod);
        bool smooth = loaded && options.smoothSky;
        if (smooth && !smoothLoaded)
        {
            char path[96];
            std::snprintf(path, sizeof path, "romfs:/tracks/%s/SkySmooth.t3x", TrackNames[trackIndex]);
            smoothLoaded = vrassets::LoadTexture(path, skySmooth);
            if (smoothLoaded)
                C3D_TexSetWrap(&skySmooth, GPU_REPEAT, GPU_REPEAT);
        }
        else if (!smooth && smoothLoaded)
        {
            C3D_TexDelete(&skySmooth);
            smoothLoaded = false;
        }
    }

    void RaceView::Free()
    {
        if (loaded)
        {
            C3D_TexDelete(&palette);
            C3D_TexDelete(&sky);
        }
        if (smoothLoaded)
            C3D_TexDelete(&skySmooth);
        loaded = smoothLoaded = false;
        track.Free();
        cars.Free();
        scenery.Free();
        crew.Free();
    }

    void RaceView::Store(RaceState& race, Car& car)
    {
        previousX = car.X;
        previousZ = car.Z;
        previous.CopyFrom(race.Scene);
        previousSky = race.Screen.SkyScroll;
        cars.Store(race);
        scenery.Store(race);
    }

    void RaceView::Draw(Renderer& renderer, RaceState& race, Car& car, float t)
    {
        if (!loaded)
            return;
        SceneRecord& a = previous;
        SceneRecord& b = race.Scene;

        //A câmera ($2984). No replay, a troca para uma câmera de TV é um corte.
        if (a.Fixed != b.Fixed || (b.Fixed && (a.FixedX != b.FixedX || a.FixedY != b.FixedY || a.FixedZ != b.FixedZ)))
            t = 1.0f;
        C3D_FVec carPos = FVec3_New(LinearLerp(previousX, car.X, t) / UnitsPerWorld,
            LinearLerp(a.CarY, b.CarY, t) / HeightPerWorld, LinearLerp(previousZ, car.Z, t) / UnitsPerWorld);
        mapX = carPos.x;
        mapZ = carPos.z;
        mapYaw = AngleLerp(a.CameraAY, b.CameraAY, t);
        C3D_Mtx rotation;
        EulerRotation(rotation, AngleLerp(a.CameraAX, b.CameraAX, t), AngleLerp(a.CameraAY, b.CameraAY, t),
            AngleLerp(a.CameraAZ, b.CameraAZ, t));
        float height = LinearLerp(a.CameraY, b.CameraY, t) / HeightPerWorld;
        float distance = LinearLerp(a.CameraZ, b.CameraZ, t) / HeightPerWorld;
        float side = LinearLerp(a.CameraX, b.CameraX, t) / HeightPerWorld;
        C3D_FVec camPos;
        if (b.Fixed)
            camPos = FVec3_New(b.FixedX / UnitsPerWorld, b.FixedY / HeightPerWorld, b.FixedZ / UnitsPerWorld);
        else
        {
            C3D_FVec local = FVec3_New(side, height, -distance);
            C3D_FVec offset = Mtx_MultiplyFVec3(&rotation, local);
            camPos = FVec3_Add(carPos, offset);
        }
        C3D_Mtx view;
        ViewMatrix(view, rotation, camPos);
        //O 3D: o da VIDEO SETTINGS; no cockpit, o plano da tela a 0,2.
        renderer.SetStereo(video.depthOfView, b.Cockpit ? CockpitDepthLevel : video.depthLevel);
        renderer.SetCamera(view, FieldOfView(b.Focus), Near(race), FarZ);

        //O céu, interpolado como a câmera, só com o FF8000 ligado.
        if (race.Screen.Sky != 0)
        {
            int delta = ((race.Screen.SkyScroll - previousSky + 512) & 1023) - 512;
            float scroll = previousSky + delta * t;
            float left = -(SkyWindow - 320.0f) * 0.5f - scroll;
            renderer.DrawSky(smoothLoaded ? skySmooth : sky, left / 1024.0f);
        }

        C3D_Mtx identity;
        Mtx_Identity(&identity);
        //Opacos (a pista, o cenário animado, os carros, os mecânicos), depois os transparentes (as faixas e janelas da
        //pista, as sombras).
        renderer.DrawModel(track, palette, identity, false);
        scenery.Draw(renderer, race, t);
        cars.DrawPlayer(renderer, carPos, race, a, b, t, false);
        cars.DrawOpponents(renderer, race, t, false);
        crew.Draw(renderer, race, false);
        renderer.DrawModel(track, palette, identity, true);
        cars.DrawPlayer(renderer, carPos, race, a, b, t, true);
        cars.DrawOpponents(renderer, race, t, true);
        crew.Draw(renderer, race, true);

        //O cockpit, por cima de tudo, com a câmera dele e a profundidade limpa.
        if (b.Cockpit)
        {
            renderer.ClearDepth();
            Mtx_Identity(&identity);
            renderer.SetCamera(identity, CockpitFovDeg * (float)M_PI / 180.0f, CockpitNear, CockpitFar);
            cars.DrawCockpit(renderer, race, a, b, t, height, distance, false);
            cars.DrawCockpit(renderer, race, a, b, t, height, distance, true);
        }
    }
}
