//Modelos convertidos pelo tools/convert_models.py (.vrm, formato em Docs/03_Data.md): vértices e índices em memória
//linear, prontos para virar vertex/index buffer do PICA200 (citro3d).
#pragma once
#include <3ds.h>
#include <vector>

namespace vrassets
{
    //As 3 submalhas de cada grupo, na ordem do formato (os usemtl do extrator).
    enum ModelMaterial { MaterialOpaque = 0, MaterialTransparent = 1, MaterialUnlit = 2, MaterialCount = 3 };

    //Um vértice: posição e normal da face no espaço do original (x do OBJ negado: x à direita, y para cima, z para a
    //frente), e o índice de paleta (u; + 256 = sem luz).
    struct ModelVertex
    {
        float x, y, z;
        float nx, ny, nz;
        float palette;
    };

    //Um grupo (`g` do OBJ: um bloco da pista ou uma peça do carro). Índices relativos ao primeiro vértice do grupo.
    struct ModelGroup
    {
        char name[32];
        float min[3], max[3];
        u32 firstVertex, vertexCount;
        u32 firstIndex[MaterialCount], indexCount[MaterialCount];
    };

    class Model
    {
    public:
        std::vector<ModelGroup> groups;
        ModelVertex* vertices = nullptr;   //memória linear
        u16* indices = nullptr;            //memória linear
        u32 vertexCount = 0, indexCount = 0;

        Model() = default;
        Model(const Model&) = delete;
        Model& operator=(const Model&) = delete;
        ~Model() { Free(); }

        //Lê o arquivo inteiro (romfs:/...). Falso se não existir ou o formato não bater.
        bool Load(const char* path);
        void Free();
        const ModelGroup* Find(const char* name) const;
    };
}
