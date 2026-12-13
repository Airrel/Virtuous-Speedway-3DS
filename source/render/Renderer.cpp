#include "Renderer.h"
#include <cmath>
#include <cstring>
#include "palette_shbin.h"
#include "sky_shbin.h"

using namespace vrassets;

namespace vrrender
{
    namespace
    {
        //Saída da tela de cima: RGBA8 -> RGB8, sem escala (como os exemplos do devkitPro).
        const u32 DisplayTransferFlags =
            GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
            GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
            GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);

        //Saída da tela de baixo: o console do libctru a deixa em RGB565 (e com buffer simples); o 2D usa o mesmo formato.
        const u32 BottomTransferFlags =
            GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
            GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) |
            GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);

        //Cor de fundo (0,1; 0,12; 0,2), em RGBA8. O céu cobre a tela; ela só aparece se ele faltar.
        const u32 ClearColor = 0x1A1F33FF;

        //O céu: a tela mostra 373,33 pixels do plano (400 x 224 / 240) na horizontal e, na vertical, as linhas 0,5 a
        //224 da textura de 256 (v 0,998 em cima, 0,125 embaixo), o enquadramento da reimplementação anterior em C#.
        const float SkyWindow = 400.0f * 224.0f / 240.0f;
        const float SkyVTop = 0.998046875f, SkyVBottom = 0.125f;

        //Os v da paleta (materiais opaco e transparente): metade opaca e metade com alpha 0,5.
        const float PaletteOpaqueV = 0.25f, PaletteTransparentV = 0.75f;

        void ReplaceTexEnv()
        {
            C3D_TexEnv* env = C3D_GetTexEnv(0);
            C3D_TexEnvInit(env);
            C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
        }
    }

    bool Renderer::Init()
    {
        if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 4))
            return false;
        top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        if (!top)
            return false;
        C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, DisplayTransferFlags);
        //O olho direito do 3D (o esquerdo é a imagem do 2D).
        topRight = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        if (!topRight)
            return false;
        C3D_RenderTargetSetOutput(topRight, GFX_TOP, GFX_RIGHT, DisplayTransferFlags);
        gfxSet3D(true);
        bottom = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH16);
        if (!bottom)
            return false;
        C3D_RenderTargetSetOutput(bottom, GFX_BOTTOM, GFX_LEFT, BottomTransferFlags);

        paletteDvlb = DVLB_ParseFile((u32*)palette_shbin, palette_shbin_size);
        shaderProgramInit(&paletteProgram);
        shaderProgramSetVsh(&paletteProgram, &paletteDvlb->DVLE[0]);
        locProjection = shaderInstanceGetUniformLocation(paletteProgram.vertexShader, "projection");
        locModelView = shaderInstanceGetUniformLocation(paletteProgram.vertexShader, "modelView");
        locMaterial = shaderInstanceGetUniformLocation(paletteProgram.vertexShader, "material");
        locBias = shaderInstanceGetUniformLocation(paletteProgram.vertexShader, "bias");
        locBiasOrigin = shaderInstanceGetUniformLocation(paletteProgram.vertexShader, "biasOrigin");
        locLight = shaderInstanceGetUniformLocation(paletteProgram.vertexShader, "light");

        skyDvlb = DVLB_ParseFile((u32*)sky_shbin, sky_shbin_size);
        shaderProgramInit(&skyProgram);
        shaderProgramSetVsh(&skyProgram, &skyDvlb->DVLE[0]);
        locSkyProjection = shaderInstanceGetUniformLocation(skyProgram.vertexShader, "projection");
        locSkyScroll = shaderInstanceGetUniformLocation(skyProgram.vertexShader, "scroll");

        //Tela em pixels, y = 0 em cima.
        Mtx_OrthoTilt(&skyProjection, 0.0f, 400.0f, 240.0f, 0.0f, 0.0f, 1.0f, true);
        const float u1 = SkyWindow / 1024.0f;
        const float quad[4][5] = {
            { 0.0f, 0.0f, 0.5f, 0.0f, SkyVTop }, { 0.0f, 240.0f, 0.5f, 0.0f, SkyVBottom },
            { 400.0f, 240.0f, 0.5f, u1, SkyVBottom }, { 400.0f, 0.0f, 0.5f, u1, SkyVTop },
        };
        skyVertices = (float*)linearAlloc(sizeof quad);
        std::memcpy(skyVertices, quad, sizeof quad);
        GSPGPU_FlushDataCache(skyVertices, sizeof quad);
        return true;
    }

    void Renderer::Exit()
    {
        if (skyVertices)
            linearFree(skyVertices);
        skyVertices = nullptr;
        shaderProgramFree(&paletteProgram);
        shaderProgramFree(&skyProgram);
        if (paletteDvlb)
            DVLB_Free(paletteDvlb);
        if (skyDvlb)
            DVLB_Free(skyDvlb);
        if (top)
            C3D_RenderTargetDelete(top);
        if (topRight)
            C3D_RenderTargetDelete(topRight);
        if (bottom)
            C3D_RenderTargetDelete(bottom);
        C3D_Fini();
    }

    void Renderer::BeginFrame()
    {
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        slider = osGet3DSliderState();
        iod = 0.0f;
        drawCalls = 0;
        triangles = 0;
        culled = 0;
        bottomDrawn = false;
    }

    void Renderer::BeginEye(int index)
    {
        eye = index;
        C3D_RenderTarget* target = eye == 0 ? top : topRight;
        //Com a janela menor que a tela, limpa de preto (a limpeza não respeita o scissor) e recorta o 3D nela. O alvo é
        //a tela deitada (240 x 400): a linha y da tela é o x = 239 - y do alvo.
        bool full = viewFirst <= 0 && viewEnd >= 240;
        C3D_RenderTargetClear(target, C3D_CLEAR_ALL, full ? ClearColor : 0x000000FF, 0);
        C3D_FrameDrawOn(target);
        if (full || ViewHidden())
            C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
        else
            C3D_SetScissor(GPU_SCISSOR_NORMAL, 240 - viewEnd, 0, 240 - viewFirst, 400);
        boundProgram = 0;
    }

    void Renderer::BeginBottom()
    {
        C3D_RenderTargetClear(bottom, C3D_CLEAR_ALL, 0x000000FF, 0);
        C3D_FrameDrawOn(bottom);
        boundProgram = 0;
        bottomDrawn = true;
    }

    void Renderer::ClearDepth()
    {
        //A limpeza entra na fila do GX: antes, o que já foi desenhado precisa ir para a fila (FrameSplit), senão a
        //limpeza passaria na frente dele.
        C3D_RenderTarget* target = eye == 0 ? top : topRight;
        C3D_FrameSplit(0);
        C3D_RenderTargetClear(target, C3D_CLEAR_DEPTH, 0, 0);
        C3D_FrameDrawOn(target);
        boundProgram = 0;
    }

    void Renderer::SetStereo(float depthOfView, float depthLevel)
    {
        //Escala medida na reimplementação anterior em C# rodando no 3DS (controle no máximo, olhos em resolução
        //cheia, terceira pessoa 0,2 / 2): a disparidade é 9,9 px no infinito e -7,2 na asa. O modelo (olhos de lado +
        //cisalhamento) encaixa com a separação 0,85 x 0,2 e o plano da tela a 2; a largura do carro é a mesma em 2D e
        //em cada olho (a câmera não recua).
        //A separação cresce com o depthLevel: na câmera estéreo do SDK (nn::ulcd), o depthLevel é a distância do plano
        //da tela e a paralaxe no infinito é o limite do LCD (10 mm, ~50 px) x o fator; 0,2 dá os ~10 px medidos. Com
        //uma separação fixa, o cockpit (0,2 / 0,2) teria 10 vezes a paralaxe certa no fundo.
        iod = StereoSeparation(depthOfView, depthLevel);
        screen = depthLevel;
    }

    void Renderer::EndFrame()
    {
        if (overlay)
        {
            if (bottomDrawn)
            {
                C3D_FrameDrawOn(bottom);
                boundProgram = 0;
            }
            overlay(overlayContext, bottomDrawn);   //chamado todo quadro: conta os quadros mesmo sem a tela de baixo
            boundProgram = 0;
        }
        C3D_FrameEnd(0);
    }

    void Renderer::SetCamera(const C3D_Mtx& viewMatrix, float fov, float nearZ, float farZ)
    {
        view = viewMatrix;
        //Near efetivo: o corte de perto fica a nearZ x farZ / (2 farZ - nearZ), quase a metade do near da câmera (com
        //near 1 e far 255, 0,502), o mesmo medido no emulador e no aparelho na reimplementação anterior em C#, cujo
        //enquadramento das câmeras foi ajustado com ele. É o que sai se a profundidade da projeção é convertida duas
        //vezes de [-w, w] para [-w, 0]: o far fica e a distribuição da profundidade é a mesma da projeção com esse
        //near. O viés dos carros continua com o near da câmera (nearPlane).
        nearPlane = nearZ;
        clipNear = nearZ * farZ / (2.0f * farZ - nearZ);
        farPlane = farZ;
        fovY = fov;
        Mtx_PerspTilt(&projection, fov, C3D_AspectRatioTop, clipNear, farZ, true);
        //3D: o olho fica e = -+iod/2 para o lado (esquerdo -) e a imagem é cisalhada para a paralaxe ser zero a `screen`
        //unidades: no espaço da vista, x' = x - e + e z / screen (a projeção vezes K, à direita). Perto da tela o
        //objeto sai dela; longe, entra; no infinito o deslocamento é e / screen na tangente (o do céu, em DrawSky).
        if (iod > 0.0f)
        {
            float e = eye == 0 ? -0.5f * iod : 0.5f * iod;
            C3D_Mtx k, p = projection;
            Mtx_Identity(&k);
            k.r[0].z = e / screen;
            k.r[0].w = -e;
            Mtx_Multiply(&projection, &p, &k);
        }
    }

    void Renderer::SetOrthoCamera(const C3D_Mtx& viewMatrix, float halfWidth, float halfHeight, float nearZ, float farZ)
    {
        view = viewMatrix;
        nearPlane = nearZ;
        //Os planos do recorte do DrawModel usam a linha w, que na ortográfica é 1: com clipNear 0 e farPlane alto, só
        //os 4 lados valem (o mapa fica todo entre o near e o far).
        clipNear = 0.0f;
        farPlane = 2.0f;
        fovY = 1.0f;
        Mtx_OrthoTilt(&projection, -halfWidth, halfWidth, -halfHeight, halfHeight, nearZ, farZ, true);
    }

    void Renderer::SetOffCenterCamera(const C3D_Mtx& viewMatrix, float left, float right, float bottom, float top,
        float nearZ, float farZ)
    {
        //A de SetCamera com as linhas x e y trocadas pelas do frustum fora do centro. Sem a tela deitada, x_ndc = sx x / z
        //+ ox e y_ndc = sy y / z + oy; o Mtx_PerspTilt põe y_ndc na linha 0 e x_ndc na 1, com os sinais dele (k0, k1).
        float tanHalfY = 0.5f * (top - bottom);
        SetCamera(viewMatrix, 2.0f * std::atan(tanHalfY), nearZ, farZ);
        C3D_Mtx p;
        Mtx_PerspTilt(&p, 1.0f, C3D_AspectRatioTop, clipNear, farZ, true);
        float k0 = p.r[0].y * std::tan(0.5f), k1 = p.r[1].x * std::tan(0.5f) * C3D_AspectRatioTop;
        float sx = 2.0f / (right - left), ox = -(right + left) / (right - left);
        float sy = 2.0f / (top - bottom), oy = -(top + bottom) / (top - bottom);
        p.r[0] = FVec4_New(0.0f, k0 * sy, k0 * oy, 0.0f);
        p.r[1] = FVec4_New(k1 * sx, 0.0f, k1 * ox, 0.0f);
        projection = p;
        //O 3D: o mesmo cisalhamento de SetCamera (o olho de lado, paralaxe zero a `screen`).
        if (iod > 0.0f)
        {
            float e = eye == 0 ? -0.5f * iod : 0.5f * iod;
            C3D_Mtx k;
            Mtx_Identity(&k);
            k.r[0].z = e / screen;
            k.r[0].w = -e;
            Mtx_Multiply(&projection, &p, &k);
        }
    }

    float Renderer::PlaneShift(float distance, float tanHalfX, float depthOfView, float depthLevel) const
    {
        //SetCamera: x' = x - e + e z / screen no espaço da vista; dividido por z e pela meia largura (tangente), em
        //pixels da meia tela (200).
        float separation = StereoSeparation(depthOfView, depthLevel);
        if (separation <= 0.0f)
            return 0.0f;
        float e = eye == 0 ? -0.5f * separation : 0.5f * separation;
        return (-e + e * distance / depthLevel) / (distance * tanHalfX) * 200.0f;
    }

    void Renderer::DrawSky(C3D_Tex& sky, float u0)
    {
        if (boundProgram != 2)
        {
            C3D_BindProgram(&skyProgram);
            C3D_AttrInfo* attr = C3D_GetAttrInfo();
            AttrInfo_Init(attr);
            AttrInfo_AddLoader(attr, 0, GPU_FLOAT, 3);
            AttrInfo_AddLoader(attr, 1, GPU_FLOAT, 2);
            boundProgram = 2;
        }
        C3D_BufInfo* buf = C3D_GetBufInfo();
        BufInfo_Init(buf);
        BufInfo_Add(buf, skyVertices, 5 * sizeof(float), 2, 0x10);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, locSkyProjection, &skyProjection);
        //No 3D, um ponto no infinito sai deslocado iod / (2 x tela) na tangente horizontal (SetCamera): para a esquerda
        //no olho esquerdo. Em pixels da tela (200 = meia largura) e daí em u do plano do céu (SkyWindow texels em 400 pixels).
        if (iod > 0.0f)
        {
            float halfWidth = std::tan(fovY * 0.5f) * C3D_AspectRatioTop;
            float pixels = iod / (2.0f * screen) / halfWidth * 200.0f;
            u0 += (eye == 0 ? pixels : -pixels) * (SkyWindow / 400.0f) / 1024.0f;
        }
        C3D_FVUnifSet(GPU_VERTEX_SHADER, locSkyScroll, u0, 0.0f, 0.0f, 0.0f);
        C3D_TexBind(0, &sky);
        ReplaceTexEnv();
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
        C3D_CullFace(GPU_CULL_NONE);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
        C3D_DrawArrays(GPU_TRIANGLE_FAN, 0, 4);
        drawCalls++;
        triangles += 2;
    }

    void Renderer::DrawModel(const Model& model, C3D_Tex& palette, const C3D_Mtx& modelMatrix, bool transparentPass,
        float depthBias, bool mirrored)
    {
        if (boundProgram != 1)
        {
            C3D_BindProgram(&paletteProgram);
            C3D_AttrInfo* attr = C3D_GetAttrInfo();
            AttrInfo_Init(attr);
            AttrInfo_AddLoader(attr, 0, GPU_FLOAT, 3);   //posição
            AttrInfo_AddLoader(attr, 1, GPU_FLOAT, 3);   //normal
            AttrInfo_AddLoader(attr, 2, GPU_FLOAT, 1);   //índice de paleta
            boundProgram = 1;
        }
        C3D_Mtx modelView;
        Mtx_Multiply(&modelView, &view, &modelMatrix);

        //Frustum culling por grupo: a caixa min/max do .vrm contra os
        //planos do recorte, tirados das linhas de projeção · modelView (|x| <= w, |y| <= w, near <= w <= far; w = a
        //profundidade na vista). Cada plano: centro · plano + |plano| · meia caixa < 0 = a caixa toda fora.
        C3D_Mtx mvp;
        Mtx_Multiply(&mvp, &projection, &modelView);
        C3D_FVec px = mvp.r[0], py = mvp.r[1], pw = mvp.r[3];
        const C3D_FVec planes[6] = {
            FVec4_New(pw.x + px.x, pw.y + px.y, pw.z + px.z, pw.w + px.w),
            FVec4_New(pw.x - px.x, pw.y - px.y, pw.z - px.z, pw.w - px.w),
            FVec4_New(pw.x + py.x, pw.y + py.y, pw.z + py.z, pw.w + py.w),
            FVec4_New(pw.x - py.x, pw.y - py.y, pw.z - py.z, pw.w - py.w),
            FVec4_New(pw.x, pw.y, pw.z, pw.w - clipNear),
            FVec4_New(-pw.x, -pw.y, -pw.z, farPlane - pw.w),
        };
        bool visible[64];
        int groupCount = (int)model.groups.size(), shown = 0;
        for (int i = 0; i < groupCount; i++)
        {
            bool in = true;
            if (i < 64)
            {
                const ModelGroup& g = model.groups[i];
                float cx = 0.5f * (g.min[0] + g.max[0]), cy = 0.5f * (g.min[1] + g.max[1]), cz = 0.5f * (g.min[2] + g.max[2]);
                float ex = 0.5f * (g.max[0] - g.min[0]), ey = 0.5f * (g.max[1] - g.min[1]), ez = 0.5f * (g.max[2] - g.min[2]);
                for (const C3D_FVec& p : planes)
                    if (p.x * cx + p.y * cy + p.z * cz + p.w + std::fabs(p.x) * ex + std::fabs(p.y) * ey + std::fabs(p.z) * ez < 0.0f)
                    {
                        in = false;
                        break;
                    }
                visible[i] = in;
            }
            if (in)
                shown++;
            else
                culled++;
        }
        if (shown == 0)
            return;

        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, locProjection, &projection);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, locModelView, &modelView);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, locMaterial, transparentPass ? PaletteTransparentV : PaletteOpaqueV, 0, 0, 0);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, locBias, depthBias, nearPlane, depthBias != 0.0f ? 1.0f : 0.0f, 0);
        //A origem do objeto na vista (o recuo do viés por objeto): a coluna de translação de vista · modelo, ou da raiz.
        C3D_FVec origin = FVec4_New(modelView.r[0].w, modelView.r[1].w, modelView.r[2].w, 0.0f);
        if (biasRoot)
        {
            C3D_FVec t = FVec4_New(biasRoot->r[0].w, biasRoot->r[1].w, biasRoot->r[2].w, 1.0f);
            origin = FVec4_New(FVec4_Dot(view.r[0], t), FVec4_Dot(view.r[1], t), FVec4_Dot(view.r[2], t), 0.0f);
        }
        C3D_FVUnifSet(GPU_VERTEX_SHADER, locBiasOrigin, origin.x, origin.y, origin.z, 0);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, locLight, light.x, light.y, light.z, 0);
        C3D_TexBind(0, &palette);
        ReplaceTexEnv();
        //Culling: frente = horária vista de frente no espaço canhoto (Docs/03_Data.md).
        C3D_CullFace(mirrored ? GPU_CULL_FRONT_CCW : GPU_CULL_BACK_CCW);
        if (transparentPass)
        {
            C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR);
            C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
        }
        else
        {
            C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
            C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
        }
        for (int i = 0; i < groupCount; i++)
        {
            if (i < 64 && !visible[i])
                continue;
            const ModelGroup& g = model.groups[i];
            for (int m = 0; m < MaterialCount; m++)
            {
                bool transparent = m == MaterialTransparent;
                if (transparent != transparentPass || g.indexCount[m] == 0)
                    continue;
                C3D_BufInfo* buf = C3D_GetBufInfo();
                BufInfo_Init(buf);
                BufInfo_Add(buf, model.vertices + g.firstVertex, sizeof(ModelVertex), 3, 0x210);
                C3D_DrawElements(GPU_TRIANGLES, g.indexCount[m], C3D_UNSIGNED_SHORT, model.indices + g.firstIndex[m]);
                drawCalls++;
                triangles += g.indexCount[m] / 3;
            }
        }
    }

    void EulerRotation(C3D_Mtx& out, float xDeg, float yDeg, float zDeg)
    {
        const float k = (float)M_PI / 180.0f;
        C3D_Mtx rx, ry, rz, t;
        Mtx_Identity(&rx);
        Mtx_Identity(&ry);
        Mtx_Identity(&rz);
        float c = std::cos(xDeg * k), s = std::sin(xDeg * k);
        rx.r[1].y = c; rx.r[1].z = -s;
        rx.r[2].y = s; rx.r[2].z = c;
        c = std::cos(yDeg * k); s = std::sin(yDeg * k);
        ry.r[0].x = c; ry.r[0].z = s;
        ry.r[2].x = -s; ry.r[2].z = c;
        c = std::cos(zDeg * k); s = std::sin(zDeg * k);
        rz.r[0].x = c; rz.r[0].y = -s;
        rz.r[1].x = s; rz.r[1].y = c;
        Mtx_Multiply(&t, &rx, &rz);
        Mtx_Multiply(&out, &ry, &t);
    }

    void ViewMatrix(C3D_Mtx& out, const C3D_Mtx& rotation, const C3D_FVec& position)
    {
        Mtx_Identity(&out);
        for (int i = 0; i < 3; i++)
        {
            //linha i da transposta = coluna i da rotação
            float ax = rotation.r[0].c[3 - i];
            float ay = rotation.r[1].c[3 - i];
            float az = rotation.r[2].c[3 - i];
            out.r[i].x = ax;
            out.r[i].y = ay;
            out.r[i].z = az;
            out.r[i].w = -(ax * position.x + ay * position.y + az * position.z);
        }
    }
}
