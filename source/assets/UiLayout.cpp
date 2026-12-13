#include "UiLayout.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vrassets
{
    bool UiLayout::Load(const char* path)
    {
        values.clear();
        reals.clear();
        FILE* f = std::fopen(path, "r");
        if (!f)
            return false;
        //Linha inteira, de qualquer tamanho: a endVertices do RaceHud passa de 6000 caracteres, e um buffer fixo
        //cortaria a lista e leria o resto como outra "linha".
        std::string text;
        int c;
        while (true)
        {
            text.clear();
            while ((c = std::fgetc(f)) != EOF && c != '\n')
                text.push_back((char)c);
            if (text.empty() && c == EOF)
                break;
            char* line = &text[0];
            char* p = line;
            char* key = p;
            while (*p && *p != ' ' && *p != '\n' && *p != '\r')
                p++;
            if (p == key)
                continue;
            std::string name(key, p - key);
            std::vector<int>& list = values[name];
            std::vector<float>& realList = reals[name];
            //Os números como inteiros (truncados) e como reais (GetReal: as posições dos modelos e a luz dos menus). Texto
            //entre aspas é ignorado.
            while (*p)
            {
                while (*p == ' ')
                    p++;
                if (*p == '"' || *p == '\n' || *p == '\r' || *p == 0)
                    break;
                char* end = nullptr;
                double v = std::strtod(p, &end);
                if (end == p)
                    break;
                list.push_back((int)v);
                realList.push_back((float)v);
                p = end;
            }
        }
        std::fclose(f);
        return true;
    }

    const std::vector<int>& UiLayout::Get(const std::string& key) const
    {
        static const std::vector<int> empty;
        auto it = values.find(key);
        return it == values.end() ? empty : it->second;
    }

    const std::vector<float>& UiLayout::GetReal(const std::string& key) const
    {
        static const std::vector<float> empty;
        auto it = reals.find(key);
        return it == reals.end() ? empty : it->second;
    }

    int UiLayout::Value(const std::string& key, int fallback) const
    {
        const std::vector<int>& v = Get(key);
        return v.empty() ? fallback : v[0];
    }
}
