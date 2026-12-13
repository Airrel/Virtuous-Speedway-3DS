//string.Format do C# (como no Mono que rodava a reimplementação anterior em C#) no que o SimTest usa, para a saída do
//SimTest em C++ ser igual byte a byte à do SimTest em C# (os traces golden):
//  {n}, {n,largura} (negativa = à esquerda), {n:X}, {n:X2}, {n:D2}, {n:F1}, {n:F2}
//  X de um número negativo sai no tamanho do tipo (short -1 = FFFF, como no C#);
//  F arredonda como o Mono: primeiro 15 dígitos significativos (double) ou 7 (float), depois a casa
//  pedida, com 5 para longe do zero; bool sai True/False.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace csfmt
{
    struct Arg
    {
        enum Kind { Signed, Unsigned, Double, Float, Text, Bool } kind;
        int64_t i = 0;
        uint64_t u = 0;
        double d = 0;
        std::string s;
        int bytes = 4;
    };

    //Inteiros de qualquer tipo (no ARM o int32_t é long, no PC é int): o tamanho vem do tipo.
    template <class T, typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, bool>::value, int>::type = 0>
    inline Arg A(T v)
    {
        Arg a{std::is_signed<T>::value ? Arg::Signed : Arg::Unsigned};
        if (std::is_signed<T>::value) a.i = (int64_t)v; else a.u = (uint64_t)v;
        a.bytes = (int)sizeof(T);
        return a;
    }
    inline Arg A(bool v) { Arg a{Arg::Bool}; a.i = v; return a; }
    inline Arg A(double v) { Arg a{Arg::Double}; a.d = v; return a; }
    inline Arg A(float v) { Arg a{Arg::Float}; a.d = v; return a; }
    inline Arg A(const char* v) { Arg a{Arg::Text}; a.s = v; return a; }
    inline Arg A(const std::string& v) { Arg a{Arg::Text}; a.s = v; return a; }

    //Número com casas fixas, arredondado como o NumberFormatter do Mono.
    inline std::string Fixed(double v, int decimals, int precision)
    {
        if (v == 0)
            return decimals ? "0." + std::string(decimals, '0') : "0";
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.*e", precision - 1, v);
        bool negative = buf[0] == '-';
        const char* p = buf + (negative ? 1 : 0);
        std::string digits;
        for (; *p && *p != 'e'; p++)
            if (*p != '.')
                digits += *p;
        int exponent = std::atoi(p + 1);
        while (digits.size() > 1 && digits.back() == '0')
            digits.pop_back();
        //o número é 0.d1d2... x 10^(exponent + 1)
        int point = exponent + 1;
        int keep = point + decimals;  //dígitos significativos que ficam
        if (keep < 0)
            digits = "0", point = 1;
        else if (keep < (int)digits.size())
        {
            bool up = digits[keep] >= '5';
            digits.resize(keep);
            if (up)
            {
                int k = keep - 1;
                while (k >= 0 && digits[k] == '9')
                    digits[k--] = '0';
                if (k < 0)
                {
                    digits.insert(digits.begin(), '1');
                    point++;
                }
                else
                    digits[k]++;
            }
            if (digits.empty())
                digits = "0", point = 1;
        }
        std::string intPart, frac;
        for (int k = 0; k < point; k++)
            intPart += k < (int)digits.size() ? digits[k] : '0';
        if (intPart.empty())
            intPart = "0";
        for (int k = 0; k < decimals; k++)
        {
            int idx = point + k;
            frac += idx >= 0 && idx < (int)digits.size() ? digits[idx] : '0';
        }
        bool zero = intPart.find_first_not_of('0') == std::string::npos && frac.find_first_not_of('0') == std::string::npos;
        std::string r = (negative && !zero ? "-" : "") + intPart;
        if (decimals)
            r += "." + frac;
        return r;
    }

    inline std::string One(const Arg& a, const std::string& spec)
    {
        char kind = spec.empty() ? 0 : spec[0];
        int digits = spec.size() > 1 ? std::atoi(spec.c_str() + 1) : -1;
        char buf[64];
        switch (a.kind)
        {
            case Arg::Bool:
                return a.i ? "True" : "False";
            case Arg::Text:
                return a.s;
            case Arg::Double:
            case Arg::Float:
            {
                int precision = a.kind == Arg::Double ? 15 : 7;
                if (kind == 'F' || kind == 'f')
                    return Fixed(a.d, digits < 0 ? 2 : digits, precision);
                std::snprintf(buf, sizeof buf, "%.*g", precision, a.d);
                return buf;
            }
            default:
                break;
        }
        if (kind == 'X' || kind == 'x')
        {
            uint64_t v = a.kind == Arg::Signed ? (uint64_t)a.i : a.u;
            if (a.bytes < 8)
                v &= (1ULL << (a.bytes * 8)) - 1;
            std::snprintf(buf, sizeof buf, kind == 'X' ? "%llX" : "%llx", (unsigned long long)v);
            std::string s = buf;
            while ((int)s.size() < digits)
                s = "0" + s;
            return s;
        }
        bool negative = a.kind == Arg::Signed && a.i < 0;
        uint64_t mag = a.kind == Arg::Signed ? (uint64_t)(negative ? -a.i : a.i) : a.u;
        std::snprintf(buf, sizeof buf, "%llu", (unsigned long long)mag);
        std::string s = buf;
        if (kind == 'D' || kind == 'd')
            while ((int)s.size() < digits)
                s = "0" + s;
        return (negative ? "-" : "") + s;
    }

    inline std::string Format(const char* fmt, const std::vector<Arg>& args)
    {
        std::string out;
        for (const char* p = fmt; *p; p++)
        {
            if (*p == '{' && p[1] == '{') { out += '{'; p++; continue; }
            if (*p == '}' && p[1] == '}') { out += '}'; p++; continue; }
            if (*p != '{') { out += *p; continue; }
            const char* end = std::strchr(p, '}');
            std::string item(p + 1, end);
            p = end;
            std::string spec;
            size_t colon = item.find(':');
            if (colon != std::string::npos)
            {
                spec = item.substr(colon + 1);
                item = item.substr(0, colon);
            }
            int width = 0;
            size_t comma = item.find(',');
            if (comma != std::string::npos)
            {
                width = std::atoi(item.c_str() + comma + 1);
                item = item.substr(0, comma);
            }
            std::string s = One(args.at(std::atoi(item.c_str())), spec);
            int pad = (width < 0 ? -width : width) - (int)s.size();
            if (pad > 0)
                s = width < 0 ? s + std::string(pad, ' ') : std::string(pad, ' ') + s;
            out += s;
        }
        return out;
    }

    template <class... T> inline std::string F(const char* fmt, const T&... v)
    {
        return Format(fmt, std::vector<Arg>{A(v)...});
    }
}
