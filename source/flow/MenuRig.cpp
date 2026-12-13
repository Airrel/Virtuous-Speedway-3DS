#include "MenuRig.h"
#include <cstdio>
#include "TextureFile.h"

namespace vrflow
{
    namespace
    {
        const float AngleToDegrees = 360.0f / 0x2000;
        //A tela de cima, o zoom do recorte do SH2, os planos e o 3D fixo dos menus. O xadrez de cima: BackMargin da
        //largura a mais de cada lado, a BackDistance numa câmera de 60 graus verticais (tan 30° = 0,57735).
        const float TopWidth = 400.0f, TopHeight = 240.0f, Zoom = 2.0f, Near = 0.1f, Far = 64.0f;
        const float TopDepthOfView = 0.2f, TopDepthLevel = 3.0f;
        const float BackMargin = 0.25f, BackDistance = 32.0f, BackTanHalfX = 0.57735027f * 400.0f / 240.0f;
        const int Margin = 8;                           //a margem de cima das duas telas (240 - 224) / 2
    }

    bool MenuModel::Load(const char* screen, const char* prefix, int index)
    {
        char path[96];
        std::snprintf(path, sizeof path, "romfs:/models/%s/%s%d/%s%d.vrm", screen, prefix, index, prefix, index);
        if (!model.Load(path))
            return false;
        std::snprintf(path, sizeof path, "romfs:/models/%s/%s%d/Palette.t3x", screen, prefix, index);
        if (!vrassets::LoadTexture(path, palette))
            return false;
        loaded = true;
        return true;
    }

    void MenuModel::Place(const vrassets::UiLayout& layout, int index, float distance, float modelScale)
    {
        const std::vector<float>& positions = layout.GetReal("modelPositions");
        const std::vector<int>& angles = layout.Get("modelAngles");
        if ((int)positions.size() >= index * 3 + 3)
        {
            x = positions[index * 3] * distance;
            y = positions[index * 3 + 1] * distance;
            z = positions[index * 3 + 2] * distance;
        }
        if ((int)angles.size() >= index * 2 + 2)
        {
            angleX = angles[index * 2];
            angleZ = angles[index * 2 + 1];
        }
        scale = modelScale;
    }

    MenuRig::~MenuRig()
    {
        if (hasBack)
            C3D_TexDelete(&back);
        if (hasOptionsBack)
            C3D_TexDelete(&optionsBack);
        //A luz é global: volta à vertical das outras cenas.
        game.renderer.SetLight(0.0f, -1.0f, 0.0f);
    }

    bool MenuRig::Load()
    {
        if (!mode.Load("romfs:/ui/ModeSelect.txt") || !vrassets::LoadTexture("romfs:/ui/ModeSelectBack.t3x", back))
            return false;
        hasBack = true;
        C3D_TexSetWrap(&back, GPU_REPEAT, GPU_REPEAT);
        //O xadrez cinza das OPTIONS (a paleta $8BB57C), no lugar do do MODE SELECT nas duas telas.
        if (!vrassets::LoadTexture("romfs:/ui/OptionsBack.t3x", optionsBack))
            return false;
        hasOptionsBack = true;
        C3D_TexSetWrap(&optionsBack, GPU_REPEAT, GPU_REPEAT);
        //A luz e a câmera do layout: foco, centro x e y, recorte x0, y0, x1, y1.
        const std::vector<float>& l = mode.GetReal("light");
        if (l.size() >= 3)
            for (int i = 0; i < 3; i++)
                light[i] = l[i];
        const std::vector<int>& cam = mode.Get("camera");
        float focal = 112, centerX = 160, centerY = 64, middleX = 160, middleY = 72;
        if (cam.size() >= 7)
        {
            focal = (float)cam[0];
            centerX = (float)cam[1];
            centerY = (float)cam[2];
            middleX = 0.5f * (cam[3] + cam[5]);
            middleY = 0.5f * (cam[4] + cam[6]);
        }
        //A projeção: o centro do recorte no centro da tela, Zoom pixels por pixel do original.
        float halfX = TopWidth * 0.5f / Zoom, halfY = TopHeight * 0.5f / Zoom;
        frustum[0] = (middleX - halfX - centerX) / focal;
        frustum[1] = (middleX + halfX - centerX) / focal;
        frustum[3] = (centerY - (middleY - halfY)) / focal;
        frustum[2] = (centerY - (middleY + halfY)) / focal;
        return true;
    }

    void MenuRig::BeginFrame()
    {
        game.renderer.BeginFrame();
        game.sprites.NewFrame();
        game.sprites.drawCalls = 0;
    }

    void MenuRig::DrawTop(const MenuModel* model, float heading, float fade, bool gray)
    {
        vrrender::Renderer& renderer = game.renderer;
        vrrender::SpriteBatch& sprites = game.sprites;
        renderer.SetViewWindow(0, 240);
        renderer.SetStereo(TopDepthOfView, TopDepthLevel);
        C3D_Tex& checker = Checker(gray);
        int scroll = CheckerScroll(gray);
        for (int eye = 0; eye < renderer.Eyes(); eye++)
        {
            renderer.BeginEye(eye);
            //O xadrez longe (atrás dos modelos no 3D): BackMargin da largura a mais de cada lado, repetindo.
            float extra = TopWidth * BackMargin;
            float u0 = (160.0f - TopWidth * (0.5f + BackMargin) + scroll) / checker.width;
            float u1 = u0 + TopWidth * (1.0f + 2.0f * BackMargin) / checker.width;
            float vTop = 1.0f + Margin / (float)checker.height, vBottom = vTop - TopHeight / checker.height;
            sprites.Begin(400);
            sprites.SetOffset(renderer.PlaneShift(BackDistance, BackTanHalfX, TopDepthOfView, TopDepthLevel));
            sprites.Area(checker, -extra, 0.0f, TopWidth + extra, TopHeight, u0, vTop, u1, vBottom);
            sprites.End();
            renderer.ForgetProgram();
            if (model)
                DrawModel(*model, heading);
            if (fade > 0.0f)
            {
                sprites.Begin(400);
                sprites.Fill(0.0f, 0.0f, TopWidth, TopHeight, (u32)(fade * 255.0f + 0.5f));
                sprites.End();
            }
        }
    }

    //A matriz do modelo: T · Rx(-x) · Ry(-rumo) · Rz(-z).
    void MenuRig::DrawModel(const MenuModel& m, float heading)
    {
        C3D_Mtx rx, ry, rz, t, rotation, model;
        vrrender::EulerRotation(rx, -m.angleX * AngleToDegrees, 0.0f, 0.0f);
        vrrender::EulerRotation(ry, 0.0f, -heading * AngleToDegrees, 0.0f);
        vrrender::EulerRotation(rz, 0.0f, 0.0f, -m.angleZ * AngleToDegrees);
        Mtx_Multiply(&t, &ry, &rz);
        Mtx_Multiply(&rotation, &rx, &t);
        Mtx_Identity(&model);
        Mtx_Translate(&model, m.x, m.y, m.z, true);
        Mtx_Multiply(&t, &model, &rotation);
        model = t;
        Mtx_Scale(&model, m.scale, m.scale, m.scale);
        C3D_Mtx view;
        Mtx_Identity(&view);
        vrrender::Renderer& renderer = game.renderer;
        //A câmera dos modelos fica na origem, sem giro: a luz do mundo vale na vista.
        renderer.SetOffCenterCamera(view, frustum[0], frustum[1], frustum[2], frustum[3], Near, Far);
        renderer.SetLight(light[0], light[1], light[2]);
        renderer.DrawModel(m.model, const_cast<C3D_Tex&>(m.palette), model, false); //o C3D_Tex só é lido
        renderer.DrawModel(m.model, const_cast<C3D_Tex&>(m.palette), model, true);
    }

    //A tela de baixo: o xadrez em pixels inteiros, com a rolagem do original; o 2D vem depois, no mesmo lote.
    void MenuRig::BeginBottom(bool gray)
    {
        game.renderer.BeginBottom();
        vrrender::SpriteBatch& sprites = game.sprites;
        sprites.Begin(320);
        C3D_Tex& checker = Checker(gray);
        int scroll = CheckerScroll(gray);
        float u0 = scroll / (float)checker.width, u1 = u0 + 320.0f / checker.width;
        float vTop = 1.0f + Margin / (float)checker.height, vBottom = vTop - 240.0f / checker.height;
        sprites.Area(checker, 0.0f, 0.0f, 320.0f, 240.0f, u0, vTop, u1, vBottom);
    }

    void MenuRig::EndBottom(float fade)
    {
        vrrender::SpriteBatch& sprites = game.sprites;
        if (fade > 0.0f)
            sprites.Fill(0.0f, 0.0f, 320.0f, 240.0f, (u32)(fade * 255.0f + 0.5f));
        sprites.End();
    }
}
