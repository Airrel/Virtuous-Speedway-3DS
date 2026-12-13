//O que a simulação, traduzida da reimplementação anterior em C#, usa da biblioteca do C#.
//
//Aritmética: o C# estoura em silêncio (unchecked) e o 68000 também; o C++ só garante isso para os tipos
//sem sinal. O GCC do devkitARM compila com -fwrapv (estouro de int definido, como no C#) e o MSVC já se
//comporta assim. Conversão para tipo menor ((int16_t)x) corta os bits altos nos dois.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cs
{
    //Math.Max/Min/Abs do C#: os operandos sobem para int (ou para o maior dos tipos), como no C#.
    template <class A, class B> inline auto Max(A a, B b) -> decltype(a + b) { return a > b ? a : b; }
    template <class A, class B> inline auto Min(A a, B b) -> decltype(a + b) { return a < b ? a : b; }
    template <class A> inline auto Abs(A a) -> decltype(+a) { return a < 0 ? -a : +a; }

    //Array.Length
    template <class T> inline int len(const std::vector<T>& v) { return (int)v.size(); }

    //Um array do C# compartilhado com outro dono (o C# guarda a referência, não uma cópia):
    //RaceState.TimeAttack.Best aponta para o RecordBook.TimeAttack, Overlay.Records para o ranking
    //gravado. Atribuir um vector existente aponta para ele; atribuir um temporário guarda uma cópia própria.
    template <class T> struct Shared
    {
        std::vector<T>* ptr = nullptr;
        std::vector<T> own;

        Shared() = default;
        Shared(const Shared& o) : ptr(o.ptr == &o.own ? &own : o.ptr), own(o.own) {}
        Shared& operator=(const Shared& o)
        {
            own = o.own;
            ptr = o.ptr == &o.own ? &own : o.ptr;
            return *this;
        }
        Shared& operator=(std::vector<T>& v) { ptr = &v; return *this; }
        Shared& operator=(std::vector<T>&& v) { own = std::move(v); ptr = &own; return *this; }
        Shared& operator=(std::nullptr_t) { ptr = nullptr; own.clear(); return *this; }
        T& operator[](int i) { return (*ptr)[i]; }
        const T& operator[](int i) const { return (*ptr)[i]; }
        std::vector<T>& get() { return *ptr; }
        const std::vector<T>& get() const { return *ptr; }
        int size() const { return ptr ? (int)ptr->size() : 0; }
    };
    template <class T> inline int len(const Shared<T>& v) { return v.size(); }

    //Um array de objetos do C# (Car[]): cada posição é uma referência. RaceState.Cars[0] é o próprio
    //carro do jogador (o OpponentDriver.InitOpponents põe lá o Car que o chamador guarda); os
    //oponentes novos ficam com o array.
    template <class T> struct RefArray
    {
        std::vector<T*> items;
        std::vector<std::unique_ptr<T>> own;

        void Resize(int n) { items.assign(n, nullptr); own.clear(); }
        void Set(int i, T& x) { items[i] = &x; }
        void SetNew(int i, T&& x) { own.push_back(std::make_unique<T>(std::move(x))); items[i] = own.back().get(); }
        T& operator[](int i) { return *items[i]; }
        const T& operator[](int i) const { return *items[i]; }
        int size() const { return (int)items.size(); }
    };
    template <class T> inline int len(const RefArray<T>& v) { return v.size(); }

    //x == null: um array vazio faz o papel do null (a Sim nunca usa um array de tamanho 0 de verdade).
    template <class T> inline bool IsNull(const std::vector<T>& v) { return v.empty(); }
    template <class T> inline bool IsNull(const Shared<T>& v) { return v.ptr == nullptr; }
}

namespace vrsim
{
    using cs::len;
}
