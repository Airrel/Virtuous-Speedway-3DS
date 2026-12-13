#include "SpriteBatch.h"
#include "sprite_shbin.h"

namespace vrrender
{
    bool SpriteBatch::Init()
    {
        dvlb = DVLB_ParseFile((u32*)sprite_shbin, sprite_shbin_size);
        if (!dvlb)
            return false;
        shaderProgramInit(&program);
        shaderProgramSetVsh(&program, &dvlb->DVLE[0]);
        locProjection = shaderInstanceGetUniformLocation(program.vertexShader, "projection");
        //Telas em pixels, y = 0 em cima (as telas do 3DS são deitadas: OrthoTilt).
        Mtx_OrthoTilt(&projectionTop, 0.0f, 400.0f, 240.0f, 0.0f, 0.0f, 1.0f, true);
        Mtx_OrthoTilt(&projectionBottom, 0.0f, 320.0f, 240.0f, 0.0f, 0.0f, 1.0f, true);
        vertices = (Vertex*)linearAlloc(sizeof(Vertex) * MaxVertices);
        return vertices != nullptr;
    }

    void SpriteBatch::Exit()
    {
        if (vertices)
            linearFree(vertices);
        vertices = nullptr;
        shaderProgramFree(&program);
        if (dvlb)
            DVLB_Free(dvlb);
        dvlb = nullptr;
    }

    void SpriteBatch::Begin(int screenWidth)
    {
        C3D_BindProgram(&program);
        C3D_AttrInfo* attr = C3D_GetAttrInfo();
        AttrInfo_Init(attr);
        AttrInfo_AddLoader(attr, 0, GPU_FLOAT, 2);           //posição
        AttrInfo_AddLoader(attr, 1, GPU_FLOAT, 2);           //texcoord
        AttrInfo_AddLoader(attr, 2, GPU_UNSIGNED_BYTE, 4);   //cor
        C3D_BufInfo* buf = C3D_GetBufInfo();
        BufInfo_Init(buf);
        BufInfo_Add(buf, vertices, sizeof(Vertex), 3, 0x210);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, locProjection, screenWidth == 320 ? &projectionBottom : &projectionTop);
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
        C3D_CullFace(GPU_CULL_NONE);
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
            GPU_ONE_MINUS_SRC_ALPHA);
        first = used;
        texture = nullptr;
        started = true;
        offsetX = 0.0f;
    }

    void SpriteBatch::Use(C3D_Tex* tex)
    {
        if (tex != texture && used > first)
            Flush();
        texture = tex;
    }

    void SpriteBatch::Flush()
    {
        int count = used - first;
        if (!started || count <= 0)
            return;
        C3D_TexEnv* env = C3D_GetTexEnv(0);
        C3D_TexEnvInit(env);
        if (texture)
        {
            C3D_TexBind(0, texture);
            C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
        }
        else
        {
            C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
            C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
        }
        GSPGPU_FlushDataCache(vertices + first, sizeof(Vertex) * count);
        C3D_DrawArrays(GPU_TRIANGLES, first, count);
        drawCalls++;
        first = used;
    }

    void SpriteBatch::Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u32 color)
    {
        if (used + 6 > MaxVertices)
            return;
        u8 r = color >> 24, g = color >> 16, b = color >> 8, a = color;
        x0 += offsetX;
        x1 += offsetX;
        const Vertex q[6] = {
            { x0, y0, u0, v0, r, g, b, a }, { x0, y1, u0, v1, r, g, b, a }, { x1, y1, u1, v1, r, g, b, a },
            { x1, y1, u1, v1, r, g, b, a }, { x1, y0, u1, v0, r, g, b, a }, { x0, y0, u0, v0, r, g, b, a },
        };
        for (const Vertex& v : q)
            vertices[used++] = v;
    }

    void SpriteBatch::Image(C3D_Tex& tex, int u, int v, int width, int height, int x, int y, u32 color)
    {
        float w = tex.width, h = tex.height;
        Area(tex, x, y, x + width, y + height, u / w, 1.0f - v / h, (u + width) / w, 1.0f - (v + height) / h, color);
    }

    void SpriteBatch::Area(C3D_Tex& tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
        u32 color)
    {
        Use(&tex);
        Quad(x0, y0, x1, y1, u0, v0, u1, v1, color);
    }

    void SpriteBatch::Polygon(C3D_Tex& tex, const float* xy, float u, float v, u32 color)
    {
        Use(&tex);
        if (used + 6 > MaxVertices)
            return;
        u8 r = color >> 24, g = color >> 16, b = color >> 8, a = color;
        const int order[6] = { 0, 1, 2, 2, 3, 0 };
        for (int k : order)
            vertices[used++] = { xy[k * 2] + offsetX, xy[k * 2 + 1], u, v, r, g, b, a };
    }

    void SpriteBatch::Fill(float x0, float y0, float x1, float y1, u32 color)
    {
        Use(nullptr);
        Quad(x0, y0, x1, y1, 0.0f, 0.0f, 0.0f, 0.0f, color);
    }
}
