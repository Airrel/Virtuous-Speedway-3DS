//JSON mínimo para o save (Docs/07_Flow.md): o bastante para ler e gravar o que o save usa (objetos, listas, números
//inteiros, textos, true/false/null). Sem exceções: um texto inválido só faz o ParseJson devolver false, e o
//SaveSystem decide o que fazer.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace vrassets
{
    struct JsonValue
    {
        enum class Type { Null, Bool, Number, String, Array, Object };
        Type type = Type::Null;
        double number = 0;
        bool boolean = false;
        std::string text;
        std::vector<JsonValue> items;                             //Array
        std::vector<std::pair<std::string, JsonValue>> members;   //Object, na ordem do arquivo

        //O membro key do objeto (nullptr se não houver ou não for objeto).
        const JsonValue* Find(const char* key) const;
        int Int(int fallback = 0) const { return type == Type::Number ? (int)(long long)number : fallback; }
        //O inteiro do membro key, ou fallback.
        int IntAt(const char* key, int fallback = 0) const;
        //O texto do membro key, ou vazio.
        std::string TextAt(const char* key) const;
        //A lista de inteiros do membro key (vazia se não houver).
        std::vector<int> IntsAt(const char* key) const;
    };

    bool ParseJson(const std::string& source, JsonValue& out);

    //A gravação: compacta (sem espaços), os campos na ordem em que são escritos.
    class JsonWriter
    {
    public:
        void BeginObject();
        void EndObject();
        void BeginArray(const char* key);
        void EndArray();
        //Um objeto como membro (key) ou como item de lista (key nullptr).
        void BeginObject(const char* key);
        void Int(const char* key, int value);
        void Text(const char* key, const std::string& value);
        void Ints(const char* key, const std::vector<int>& values);
        const std::string& Result() const { return out; }

    private:
        std::string out;
        std::vector<bool> first;                                  //por nível: o próximo é o primeiro
        void Key(const char* key);
        void Escaped(const std::string& value);
    };
}
