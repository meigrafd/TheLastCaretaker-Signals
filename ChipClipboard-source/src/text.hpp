// Values of the game as text and back, by the game's own conversion
// (FProperty::ExportText / ImportText, the form of its config files).
//
//   ChipTextGet(object, "Program") -> text; nil, why
//       Every field of every entry of the struct's lists is written out. (The
//       game's own export of a whole list leaves out what is at its default.)
//   ChipTextCall(object, "Function", text, ...) -> true [, text, ...]; nil, why
//       The function called with its inputs given as text in their order. Text
//       the game does not take: the function is not called.
//
// Runs inside the Lua call, on the game thread. Values are made and taken apart
// by the property itself, in memory of the game's allocator.
#pragma once

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#include "ue4ss_abi.hpp"

namespace RC::Unreal::chip_access
{
    struct Fields
    {
        static FField* next(FField* f) { return f->GetNext(); }
        static FFieldClass* cls(FField* f) { return f->GetClassPrivate(); }
    };
} // namespace RC::Unreal::chip_access

namespace chip::text
{
    using namespace RC::Unreal;

    constexpr uint64_t CPF_ConstParm = 0x2, CPF_Parm = 0x80, CPF_OutParm = 0x100, CPF_ReturnParm = 0x400; // ObjectMacros.h
    constexpr uint64_t CASTCLASS_FStructProperty = 0x100000, CASTCLASS_FArrayProperty = 0x200000;
    constexpr int VALUE_MAX = 1 << 20;

    inline std::wstring widen(const std::string_view s)
    {
        std::wstring out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size();)
        {
            const auto c = static_cast<unsigned char>(s[i]);
            const int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
            if (n == 0 || i + static_cast<size_t>(n) > s.size())
            {
                out.push_back(L'?');
                ++i;
                continue;
            }
            uint32_t u = n == 1 ? c : c & (0x7Fu >> n);
            for (int k = 1; k < n; ++k) u = (u << 6) | (static_cast<unsigned char>(s[i + static_cast<size_t>(k)]) & 0x3F);
            if (u >= 0x10000)
            {
                out.push_back(static_cast<wchar_t>(0xD800 + ((u - 0x10000) >> 10)));
                out.push_back(static_cast<wchar_t>(0xDC00 + ((u - 0x10000) & 0x3FF)));
            }
            else out.push_back(static_cast<wchar_t>(u));
            i += static_cast<size_t>(n);
        }
        return out;
    }

    inline std::string narrow(const wchar_t* w, size_t n)
    {
        std::string out;
        out.reserve(n);
        for (size_t i = 0; i < n; ++i)
        {
            uint32_t u = w[i];
            if (u >= 0xD800 && u < 0xDC00 && i + 1 < n && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000)
                u = 0x10000 + ((u - 0xD800) << 10) + (static_cast<uint32_t>(w[++i]) - 0xDC00);
            if (u < 0x80) out.push_back(static_cast<char>(u));
            else if (u < 0x800)
            {
                out.push_back(static_cast<char>(0xC0 | (u >> 6)));
                out.push_back(static_cast<char>(0x80 | (u & 0x3F)));
            }
            else if (u < 0x10000)
            {
                out.push_back(static_cast<char>(0xE0 | (u >> 12)));
                out.push_back(static_cast<char>(0x80 | ((u >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (u & 0x3F)));
            }
            else
            {
                out.push_back(static_cast<char>(0xF0 | (u >> 18)));
                out.push_back(static_cast<char>(0x80 | ((u >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((u >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (u & 0x3F)));
            }
        }
        return out;
    }

    // Where the game's import writes what it did not like. Every function of
    // the engine's FOutputDevice is answered with 0: their number and order
    // change between engine versions, and on x64 the caller cleans up.
    inline int g_complaints = 0;
    inline int64_t __stdcall quiet_call()
    {
        ++g_complaints;
        return 0;
    }
    struct Quiet
    {
        void* const* table;
        unsigned char room[56]{};
    };
    inline FOutputDevice* quiet()
    {
        static void* table[48];
        static Quiet q{nullptr};
        if (!q.table)
        {
            for (auto& f : table) f = reinterpret_cast<void*>(&quiet_call);
            q.table = table;
        }
        return reinterpret_cast<FOutputDevice*>(&q);
    }

    // A value of a property's type, its own memory.
    struct Value
    {
        const FProperty* p = nullptr;
        unsigned char* mem = nullptr;
        Value(FProperty* prop, int size) : p(prop)
        {
            mem = static_cast<unsigned char*>(FMemory::Malloc(static_cast<size_t>(size), 16));
            std::memset(mem, 0, static_cast<size_t>(size));
            p->InitializeValue(mem);
        }
        Value(const Value&) = delete;
        Value& operator=(const Value&) = delete;
        ~Value()
        {
            p->DestroyValue(mem);
            FMemory::Free(mem);
        }
    };

    // A string of the game, taken over and freed.
    inline std::string take(FString& s)
    {
        std::string out;
        if (s.data && s.num > 0)
        {
            size_t n = static_cast<size_t>(s.num);
            if (s.data[n - 1] == 0) --n;
            out = narrow(s.data, n);
        }
        if (s.data) FMemory::Free(s.data);
        s = FString{};
        return out;
    }

    inline std::string to_text(const FProperty* p, const void* value, UObject* owner)
    {
        FString s{};
        // Given as its own default every field is written, also those at zero:
        // a type whose default is not zero would read them back wrong.
        p->ExportTextItem_Direct(s, value, value, owner, 0, nullptr);
        return take(s);
    }

    inline bool from_text(const FProperty* p, void* value, const std::string& text, UObject* owner)
    {
        const std::wstring w = widen(text);
        const wchar_t* end = p->ImportText_Direct(w.c_str(), value, owner, 0, quiet());
        if (!end) return false;
        // Left over: the game read a part of it only.
        while (*end == L' ') ++end;
        return *end == 0;
    }

    inline int size_of(FProperty* p)
    {
        const int dim = p->GetArrayDim(), each = p->GetElementSize();
        return dim == 1 && each > 0 && each <= VALUE_MAX ? each : 0;
    }

    // An object whose address Lua has just read, if the game still lists it.
    inline UObject* object_at(int64_t address)
    {
        if (address < 0x10000) return nullptr;
        alignas(16) unsigned char room[64]{}; // larger than FWeakObjectPtr needs
        const auto* weak = new (room) FWeakObjectPtr(reinterpret_cast<const UObject*>(address));
        UObject* o = weak->Get();
        return o == reinterpret_cast<UObject*>(address) ? o : nullptr;
    }

    inline uint64_t kind(FField* f)
    {
        auto* cls = chip_access::Fields::cls(f);
        return cls ? cls->GetCastFlags() : 0;
    }

    // The engine's array: elements, how many, room for how many.
    struct RawArray
    {
        unsigned char* data;
        int32_t num;
        int32_t max;
    };

    // A struct as text with every entry of its lists written in full.
    inline std::string struct_text(FStructProperty* p, unsigned char* at, UObject* owner)
    {
        std::string out = "(";
        for (UStruct* st = p->GetStruct().ptr; st; st = st->GetSuperStruct())
            for (FField* x = st->GetChildProperties(); x; x = chip_access::Fields::next(x))
            {
                auto* f = static_cast<FProperty*>(x);
                const int size = size_of(f);
                if (size == 0) continue; // a fixed array: none at this level
                const std::wstring name = x->GetName();
                if (out.size() > 1) out += ',';
                out += narrow(name.data(), name.size()) + '=';
                unsigned char* const value = at + f->GetOffset_Internal();
                if ((kind(x) & CASTCLASS_FArrayProperty) == 0)
                {
                    out += to_text(f, value, owner);
                    continue;
                }
                FProperty* const inner = static_cast<FArrayProperty*>(f)->GetInner();
                const auto* list = reinterpret_cast<const RawArray*>(value);
                const int each = inner ? size_of(inner) : 0;
                out += '(';
                for (int32_t i = 0; each > 0 && list->data && i < list->num; ++i)
                {
                    if (i) out += ',';
                    out += to_text(inner, list->data + static_cast<ptrdiff_t>(i) * each, owner);
                }
                out += ')';
            }
        return out + ')';
    }

    inline int refuse(const RC::Lua& lua, const std::string& why)
    {
        lua.set_nil();
        lua.set_string(why.data(), why.size());
        return 2;
    }

    inline std::string text_arg(const RC::Lua& lua) { return lua.is_string() ? std::string(lua.get_string()) : std::string(); }

    inline int get(const RC::Lua& lua)
    {
        const int64_t address = lua.is_integer() ? lua.get_integer() : 0;
        const std::string name = text_arg(lua);
        UObject* o = object_at(address);
        if (!o) return refuse(lua, "no object");
        FProperty* p = o->GetPropertyByNameInChain(widen(name).c_str());
        if (!p || size_of(p) == 0) return refuse(lua, "no such property");
        auto* at = reinterpret_cast<unsigned char*>(o) + p->GetOffset_Internal();
        const std::string out = (kind(p) & CASTCLASS_FStructProperty) ? struct_text(static_cast<FStructProperty*>(p), at, o) : to_text(p, at, o);
        lua.set_string(out.data(), out.size());
        return 1;
    }

    inline int call(const RC::Lua& lua)
    {
        const int64_t address = lua.is_integer() ? lua.get_integer() : 0;
        const std::string name = text_arg(lua);
        UObject* o = object_at(address);
        if (!o) return refuse(lua, "no object");
        UFunction* fn = o->GetFunctionByNameInChain(widen(name).c_str());
        if (!fn) return refuse(lua, "no function " + name);
        const size_t size = fn->GetParmsSize();

        struct Param
        {
            FProperty* p;
            int at;
            bool in;
        };
        std::vector<Param> params;
        for (FField* x = fn->GetChildProperties(); x; x = chip_access::Fields::next(x))
        {
            auto* p = static_cast<FProperty*>(x);
            if (!p->HasAnyPropertyFlags(CPF_Parm)) continue;
            const int at = p->GetOffset_Internal(), each = size_of(p);
            if (at < 0 || each == 0 || static_cast<size_t>(at) + static_cast<size_t>(each) > size) return refuse(lua, "a parameter of no known size");
            // "const X&" is marked as given out as well.
            const bool in = !p->HasAnyPropertyFlags(CPF_ReturnParm) && (!p->HasAnyPropertyFlags(CPF_OutParm) || p->HasAnyPropertyFlags(CPF_ConstParm));
            params.push_back({p, at, in});
        }
        std::vector<unsigned char> room(size + 32, 0);
        auto* mem = room.data() + (16 - reinterpret_cast<uintptr_t>(room.data()) % 16) % 16;
        for (const Param& p : params) p.p->InitializeValue(mem + p.at);
        std::string bad;
        for (const Param& p : params)
        {
            if (!p.in) continue;
            if (lua.is_string())
            {
                if (!from_text(p.p, mem + p.at, text_arg(lua), o) && bad.empty())
                {
                    const std::wstring n = p.p->FField::GetName();
                    bad = "the game does not take the text for " + narrow(n.data(), n.size());
                }
            }
            else if (lua.get_stack_size() > 0) lua.discard_value();
        }
        std::vector<std::string> outs;
        if (bad.empty())
        {
            o->ProcessEvent(fn, mem);
            for (const Param& p : params)
                if (!p.in) outs.push_back(to_text(p.p, mem + p.at, o));
        }
        for (const Param& p : params) p.p->DestroyValue(mem + p.at);
        if (!bad.empty()) return refuse(lua, bad);
        lua.set_bool(true);
        for (const auto& s : outs) lua.set_string(s.data(), s.size());
        return 1 + static_cast<int>(outs.size());
    }

    inline void register_all(const RC::Lua& lua)
    {
        lua.register_function("ChipTextGet", &get);
        lua.register_function("ChipTextCall", &call);
    }
} // namespace chip::text
