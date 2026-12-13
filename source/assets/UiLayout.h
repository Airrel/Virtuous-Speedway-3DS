//Os layouts da UI (Docs/05_UI.md): romfs:/ui/<nome>.txt, gerados pelo tools/pack_ui.py a partir dos UI/<nome>.json
//do extrator (posições, sprites e listas de números das telas). Uma linha por valor: caminho com pontos e a lista de
//números.
#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace vrassets
{
    class UiLayout
    {
    public:
        //Lê o arquivo inteiro. Falso se não existir.
        bool Load(const char* path);

        //Os números de um caminho ("sprites.header"); vazio se não houver.
        const std::vector<int>& Get(const std::string& key) const;
        //Os mesmos números sem truncar.
        const std::vector<float>& GetReal(const std::string& key) const;
        //Um número só (o primeiro da lista), ou fallback.
        int Value(const std::string& key, int fallback = 0) const;
        bool Has(const std::string& key) const { return values.count(key) != 0; }

    private:
        std::unordered_map<std::string, std::vector<int>> values;
        std::unordered_map<std::string, std::vector<float>> reals;
    };
}
