#include "ModelFile.h"
#include <cstdio>
#include <cstring>

namespace vrassets
{
    namespace
    {
        const u16 Version = 1;

        struct Header
        {
            char magic[4];
            u16 version, groupCount;
            u32 vertexCount, indexCount;
        };
        static_assert(sizeof(Header) == 16, "cabeçalho do .vrm");
        static_assert(sizeof(ModelGroup) == 88, "grupo do .vrm");
        static_assert(sizeof(ModelVertex) == 28, "vértice do .vrm");

        bool ReadExact(FILE* f, void* to, size_t n) { return std::fread(to, 1, n, f) == n; }
    }

    bool Model::Load(const char* path)
    {
        Free();
        FILE* f = std::fopen(path, "rb");
        if (!f)
            return false;
        Header h;
        bool ok = ReadExact(f, &h, sizeof h) && std::memcmp(h.magic, "VRMD", 4) == 0 && h.version == Version;
        if (ok)
        {
            groups.resize(h.groupCount);
            ok = ReadExact(f, groups.data(), groups.size() * sizeof(ModelGroup));
        }
        if (ok)
        {
            vertexCount = h.vertexCount;
            indexCount = h.indexCount;
            vertices = (ModelVertex*)linearAlloc(vertexCount * sizeof(ModelVertex));
            indices = (u16*)linearAlloc(indexCount * sizeof(u16) + 2);
            ok = vertices && indices && ReadExact(f, vertices, vertexCount * sizeof(ModelVertex))
                && ReadExact(f, indices, indexCount * sizeof(u16));
        }
        std::fclose(f);
        if (!ok)
            Free();
        return ok;
    }

    void Model::Free()
    {
        if (vertices)
            linearFree(vertices);
        if (indices)
            linearFree(indices);
        vertices = nullptr;
        indices = nullptr;
        vertexCount = indexCount = 0;
        groups.clear();
    }

    const ModelGroup* Model::Find(const char* name) const
    {
        for (const ModelGroup& g : groups)
            if (std::strcmp(g.name, name) == 0)
                return &g;
        return nullptr;
    }
}
