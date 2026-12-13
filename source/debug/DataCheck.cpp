#include "DataCheck.h"
#include "ModelFile.h"
#include "TextureFile.h"
#include "SoundFile.h"
#include <cstring>

using namespace vrassets;

namespace vrdebug
{
    namespace
    {
        u32 Fnv(const void* data, size_t n, u32 h = 2166136261u)
        {
            const u8* p = (const u8*)data;
            for (size_t i = 0; i < n; i++)
                h = (h ^ p[i]) * 16777619u;
            return h;
        }

        //Lê uma linha de um arquivo de lista do romfs; o primeiro campo é o caminho relativo.
        bool NextPath(FILE* list, char* path, size_t size)
        {
            char line[160];
            while (std::fgets(line, sizeof line, list))
            {
                char* end = line + std::strcspn(line, " \r\n");
                *end = 0;
                if (line[0])
                {
                    std::snprintf(path, size, "%s", line);
                    return true;
                }
            }
            return false;
        }
    }

    DataCheckResult CheckData(FILE* report)
    {
        DataCheckResult r;
        u64 start = svcGetSystemTick();
        char rel[160], path[200];

        FILE* list = std::fopen("romfs:/models/index.txt", "r");
        if (!list)
            r.failures++;
        while (list && NextPath(list, rel, sizeof rel))
        {
            std::snprintf(path, sizeof path, "romfs:/%s", rel);
            Model m;
            if (!m.Load(path))
            {
                r.failures++;
                if (report) std::fprintf(report, "model %s ERRO\r\n", rel);
                continue;
            }
            r.models++;
            r.modelBytes += m.vertexCount * sizeof(ModelVertex) + m.indexCount * sizeof(u16);
            if (report)
            {
                u32 h = Fnv(m.vertices, m.vertexCount * sizeof(ModelVertex));
                h = Fnv(m.indices, m.indexCount * sizeof(u16), h);
                std::fprintf(report, "model %s %u %lu %lu %08lX\r\n", rel, (unsigned)m.groups.size(),
                    (unsigned long)m.vertexCount, (unsigned long)m.indexCount, (unsigned long)h);
            }
        }
        if (list)
            std::fclose(list);

        list = std::fopen("romfs:/textures.txt", "r");
        if (!list)
            r.failures++;
        while (list && NextPath(list, rel, sizeof rel))
        {
            std::snprintf(path, sizeof path, "romfs:/%s", rel);
            C3D_Tex tex;
            if (!LoadTexture(path, tex))
            {
                r.failures++;
                if (report) std::fprintf(report, "texture %s ERRO\r\n", rel);
                continue;
            }
            r.textures++;
            r.textureBytes += tex.size;
            if (report)
                std::fprintf(report, "texture %s %d %u %u %lu %08lX\r\n", rel, (int)tex.fmt, (unsigned)tex.width,
                    (unsigned)tex.height, (unsigned long)tex.size, (unsigned long)Fnv(tex.data, tex.size));
            C3D_TexDelete(&tex);
        }
        if (list)
            std::fclose(list);
        list = std::fopen("romfs:/sound/index.txt", "r");
        if (!list)
            r.failures++;
        while (list && NextPath(list, rel, sizeof rel))
        {
            std::snprintf(path, sizeof path, "romfs:/%s", rel);
            Sound s;
            if (!s.Load(path))
            {
                r.failures++;
                if (report) std::fprintf(report, "sound %s ERRO\r\n", rel);
                continue;
            }
            r.sounds++;
            r.soundBytes += s.bytesPerChannel * s.channels;
            if (report)
            {
                u32 h = 2166136261u;
                for (int c = 0; c < s.channels; c++)
                    h = Fnv(s.channel[c].data, s.bytesPerChannel, h);
                std::fprintf(report, "sound %s %d %lu %lu %08lX\r\n", rel, s.channels, (unsigned long)s.rate,
                    (unsigned long)s.samples, (unsigned long)h);
            }
        }
        if (list)
            std::fclose(list);
        r.ticks = svcGetSystemTick() - start;
        return r;
    }
}
