#include "Json.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace vrassets
{
    namespace
    {
        const int MaxDepth = 32;

        struct Parser
        {
            const char* p;
            const char* end;

            void Skip()
            {
                while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
                    p++;
            }

            bool Literal(const char* word)
            {
                size_t n = std::strlen(word);
                if ((size_t)(end - p) < n || std::strncmp(p, word, n) != 0)
                    return false;
                p += n;
                return true;
            }

            //\uXXXX vira UTF-8 (o save só tem ASCII, mas um texto escapado não pode quebrar a leitura).
            static void Utf8(std::string& s, unsigned c)
            {
                if (c < 0x80)
                    s.push_back((char)c);
                else if (c < 0x800)
                {
                    s.push_back((char)(0xC0 | c >> 6));
                    s.push_back((char)(0x80 | (c & 0x3F)));
                }
                else
                {
                    s.push_back((char)(0xE0 | c >> 12));
                    s.push_back((char)(0x80 | (c >> 6 & 0x3F)));
                    s.push_back((char)(0x80 | (c & 0x3F)));
                }
            }

            bool String(std::string& s)
            {
                if (p >= end || *p != '"')
                    return false;
                p++;
                while (p < end && *p != '"')
                {
                    char c = *p++;
                    if (c != '\\')
                    {
                        s.push_back(c);
                        continue;
                    }
                    if (p >= end)
                        return false;
                    c = *p++;
                    switch (c)
                    {
                        case 'n': s.push_back('\n'); break;
                        case 't': s.push_back('\t'); break;
                        case 'r': s.push_back('\r'); break;
                        case 'b': s.push_back('\b'); break;
                        case 'f': s.push_back('\f'); break;
                        case 'u':
                        {
                            if (end - p < 4)
                                return false;
                            char hex[5] = { p[0], p[1], p[2], p[3], 0 };
                            p += 4;
                            Utf8(s, (unsigned)std::strtoul(hex, nullptr, 16));
                            break;
                        }
                        default: s.push_back(c); break;     //\" \\ \/
                    }
                }
                if (p >= end)
                    return false;
                p++;
                return true;
            }

            bool Value(JsonValue& v, int depth)
            {
                if (depth > MaxDepth)
                    return false;
                Skip();
                if (p >= end)
                    return false;
                char c = *p;
                if (c == '{')
                {
                    v.type = JsonValue::Type::Object;
                    p++;
                    Skip();
                    if (p < end && *p == '}')
                    {
                        p++;
                        return true;
                    }
                    while (true)
                    {
                        Skip();
                        std::pair<std::string, JsonValue> m;
                        if (!String(m.first))
                            return false;
                        Skip();
                        if (p >= end || *p != ':')
                            return false;
                        p++;
                        if (!Value(m.second, depth + 1))
                            return false;
                        v.members.push_back(std::move(m));
                        Skip();
                        if (p < end && *p == ',')
                        {
                            p++;
                            continue;
                        }
                        if (p < end && *p == '}')
                        {
                            p++;
                            return true;
                        }
                        return false;
                    }
                }
                if (c == '[')
                {
                    v.type = JsonValue::Type::Array;
                    p++;
                    Skip();
                    if (p < end && *p == ']')
                    {
                        p++;
                        return true;
                    }
                    while (true)
                    {
                        JsonValue item;
                        if (!Value(item, depth + 1))
                            return false;
                        v.items.push_back(std::move(item));
                        Skip();
                        if (p < end && *p == ',')
                        {
                            p++;
                            continue;
                        }
                        if (p < end && *p == ']')
                        {
                            p++;
                            return true;
                        }
                        return false;
                    }
                }
                if (c == '"')
                {
                    v.type = JsonValue::Type::String;
                    return String(v.text);
                }
                if (Literal("true"))
                {
                    v.type = JsonValue::Type::Bool;
                    v.boolean = true;
                    return true;
                }
                if (Literal("false"))
                {
                    v.type = JsonValue::Type::Bool;
                    return true;
                }
                if (Literal("null"))
                    return true;
                //Número: copiado para um buffer terminado em zero (o texto não termina no número).
                char number[40];
                int n = 0;
                while (p < end && n < 39 && (std::strchr("+-0123456789.eE", *p) != nullptr))
                    number[n++] = *p++;
                number[n] = 0;
                if (n == 0)
                    return false;
                char* stop = nullptr;
                v.number = std::strtod(number, &stop);
                if (stop != number + n)
                    return false;
                v.type = JsonValue::Type::Number;
                return true;
            }
        };
    }

    const JsonValue* JsonValue::Find(const char* key) const
    {
        if (type != Type::Object)
            return nullptr;
        for (const auto& m : members)
            if (m.first == key)
                return &m.second;
        return nullptr;
    }

    int JsonValue::IntAt(const char* key, int fallback) const
    {
        const JsonValue* v = Find(key);
        return v ? v->Int(fallback) : fallback;
    }

    std::string JsonValue::TextAt(const char* key) const
    {
        const JsonValue* v = Find(key);
        return v && v->type == Type::String ? v->text : std::string();
    }

    std::vector<int> JsonValue::IntsAt(const char* key) const
    {
        std::vector<int> out;
        const JsonValue* v = Find(key);
        if (v && v->type == Type::Array)
            for (const JsonValue& item : v->items)
                out.push_back(item.Int());
        return out;
    }

    bool ParseJson(const std::string& source, JsonValue& out)
    {
        out = JsonValue();
        Parser parser{ source.data(), source.data() + source.size() };
        if (!parser.Value(out, 0))
            return false;
        parser.Skip();
        return parser.p == parser.end;
    }

    //JsonWriter

    void JsonWriter::Key(const char* key)
    {
        if (!first.empty())
        {
            if (!first.back())
                out.push_back(',');
            first.back() = false;
        }
        if (key)
        {
            Escaped(key);
            out.push_back(':');
        }
    }

    void JsonWriter::Escaped(const std::string& value)
    {
        out.push_back('"');
        for (char c : value)
        {
            if (c == '"' || c == '\\')
            {
                out.push_back('\\');
                out.push_back(c);
            }
            else if ((unsigned char)c < 0x20)
            {
                char hex[8];
                std::snprintf(hex, sizeof hex, "\\u%04x", (unsigned char)c);
                out += hex;
            }
            else
                out.push_back(c);
        }
        out.push_back('"');
    }

    void JsonWriter::BeginObject()
    {
        BeginObject(nullptr);
    }

    void JsonWriter::BeginObject(const char* key)
    {
        Key(key);
        out.push_back('{');
        first.push_back(true);
    }

    void JsonWriter::EndObject()
    {
        out.push_back('}');
        first.pop_back();
    }

    void JsonWriter::BeginArray(const char* key)
    {
        Key(key);
        out.push_back('[');
        first.push_back(true);
    }

    void JsonWriter::EndArray()
    {
        out.push_back(']');
        first.pop_back();
    }

    void JsonWriter::Int(const char* key, int value)
    {
        Key(key);
        char number[16];
        std::snprintf(number, sizeof number, "%d", value);
        out += number;
    }

    void JsonWriter::Text(const char* key, const std::string& value)
    {
        Key(key);
        Escaped(value);
    }

    void JsonWriter::Ints(const char* key, const std::vector<int>& values)
    {
        BeginArray(key);
        for (int v : values)
            Int(nullptr, v);
        EndArray();
    }
}
