// The test's UE4SS.dll: the real LuaMadeSimple, the base class of C++ mods and,
// of the game, one chip with its program laid out as in the game's own dump.
// Its text conversion follows the engine's rules as far as a program needs
// them (quotes and escapes, enums by name, Name[0]= for fixed arrays, unknown
// or half-read text is refused); that the game's own does so is not proven here.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <exception>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include <Windows.h>

#include <LuaMadeSimple/LuaMadeSimple.hpp>

#define RC_ABI_LUA_DECLARED
#define RC_API __declspec(dllexport)
#include "../src/ue4ss_abi.hpp"

namespace RC
{
    CppUserModBase::CppUserModBase() = default;
    CppUserModBase::~CppUserModBase() = default;
    auto CppUserModBase::on_update() -> void {}
    auto CppUserModBase::on_unreal_init() -> void {}
    auto CppUserModBase::on_ui_init() -> void {}
    auto CppUserModBase::on_program_start() -> void {}
    auto CppUserModBase::on_lua_start(StringViewType, Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void {}
    auto CppUserModBase::on_lua_start(Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void {}
    auto CppUserModBase::on_lua_stop(StringViewType, Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void {}
    auto CppUserModBase::on_lua_stop(Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void {}
    auto CppUserModBase::on_dll_load(StringViewType) -> void {}
    auto CppUserModBase::render_tab() -> void {}
    auto CppUserModBase::on_lua_start(StringViewType, Lua&, Lua&, Lua&, Lua*) -> void {}
    auto CppUserModBase::on_lua_start(Lua&, Lua&, Lua&, Lua*) -> void {}
    auto CppUserModBase::on_lua_stop(StringViewType, Lua&, Lua&, Lua&, Lua*) -> void {}
    auto CppUserModBase::on_lua_stop(Lua&, Lua&, Lua&, Lua*) -> void {}
    auto CppUserModBase::on_cpp_mods_loaded() -> void {}
} // namespace RC

namespace RC::Unreal
{
    enum class K { Int, Byte, Enum, Bool, Float, Address, Name, Str, Struct, Array };
    struct Shape;
    struct Field
    {
        FField* next = nullptr;
        std::wstring name;
        K k = K::Int;
        int32_t offset = 0, size = 0, dim = 1;
        uint64_t flags = 0;
        const std::vector<const wchar_t*>* names = nullptr; // an enum's
        TObjectPtr<UScriptStruct> st{nullptr};
        FProperty* inner = nullptr;
    };
    struct Shape // a struct or a function
    {
        std::vector<Field> fields;
        FField* first = nullptr;
        UStruct* super = nullptr;
        int32_t size = 0;
        uint16_t parms = 0;
    };
    struct Array { unsigned char* data; int32_t num, max; };

    Field* of(const void* p) { return static_cast<Field*>(const_cast<void*>(p)); }
    Shape* shape(const Field* f) { return reinterpret_cast<Shape*>(f->st.ptr); }

    int g_blocks = 0, g_objects = 0; // the game's memory in use; values made

    void make(const Field* f, unsigned char* at)
    {
        if (f->k == K::Struct)
            for (auto& x : shape(f)->fields)
                for (int i = 0; i < x.dim; ++i) make(&x, at + x.offset + i * x.size);
        else std::memset(at, 0, static_cast<size_t>(f->size));
    }
    void unmake(const Field* f, unsigned char* at)
    {
        if (f->k == K::Struct)
        {
            for (auto& x : shape(f)->fields)
                for (int i = 0; i < x.dim; ++i) unmake(&x, at + x.offset + i * x.size);
            return;
        }
        if (f->k != K::Str && f->k != K::Array) return;
        auto* a = reinterpret_cast<Array*>(at);
        if (f->k == K::Array)
            for (int i = 0; i < a->num; ++i) unmake(of(f->inner), a->data + i * of(f->inner)->size);
        FMemory::Free(a->data);
        *a = {};
    }
    // Names are kept in a table, as the engine's.
    std::vector<std::wstring> g_names{L"None"};
    int32_t name_of(const std::wstring& s)
    {
        for (size_t i = 0; i < g_names.size(); ++i)
            if (g_names[i] == s) return static_cast<int32_t>(i);
        g_names.push_back(s);
        return static_cast<int32_t>(g_names.size()) - 1;
    }
    void set_str(Array* a, const std::wstring& s)
    {
        a->num = a->max = static_cast<int32_t>(s.size()) + 1;
        a->data = static_cast<unsigned char*>(FMemory::Malloc(static_cast<size_t>(a->num) * 2, 0));
        std::memcpy(a->data, s.c_str(), static_cast<size_t>(a->num) * 2);
    }

    std::wstring quoted(const std::wstring& s)
    {
        std::wstring o = L"\"";
        for (const wchar_t c : s)
        {
            if (c == L'\n') o += L"\\n";
            else if (c == L'\r') o += L"\\r";
            else if (c == L'\t') o += L"\\t";
            else
            {
                if (c == L'"' || c == L'\\' || c == L'\'') o += L'\\';
                o += c;
            }
        }
        return o + L'"';
    }
    bool same(const Field* f, const unsigned char* a, const unsigned char* zero)
    {
        std::vector<unsigned char> none(static_cast<size_t>(f->size), 0);
        (void)zero;
        return std::memcmp(a, none.data(), none.size()) == 0;
    }
    std::wstring out(const Field* f, const unsigned char* at, const unsigned char* dflt, bool within)
    {
        wchar_t b[64];
        int32_t n = 0;
        switch (f->k)
        {
        case K::Int: std::memcpy(&n, at, 4); return std::to_wstring(n);
        case K::Byte: return std::to_wstring(*at);
        case K::Enum: return *at < f->names->size() ? (*f->names)[*at] : L"INVALID";
        case K::Bool: return *at ? L"True" : L"False";
        case K::Float: { float v; std::memcpy(&v, at, 4); std::swprintf(b, 64, L"%f", v); return b; }
        case K::Address: { uint64_t v; std::memcpy(&v, at, 8); return std::to_wstring(v); }
        case K::Name: std::memcpy(&n, at, 4); return within ? quoted(g_names[static_cast<size_t>(n)]) : g_names[static_cast<size_t>(n)];
        case K::Str:
        {
            const auto* a = reinterpret_cast<const Array*>(at);
            const std::wstring s = a->num ? reinterpret_cast<const wchar_t*>(a->data) : L"";
            return within ? quoted(s) : s;
        }
        case K::Struct:
        {
            std::wstring o = L"(";
            for (auto& x : shape(f)->fields)
                for (int i = 0; i < x.dim; ++i)
                {
                    const auto* v = at + x.offset + i * x.size;
                    // Only as its own default it is written whatever it holds.
                    if (at != dflt && same(&x, v, nullptr)) continue;
                    if (o.size() > 1) o += L',';
                    o += x.name;
                    if (x.dim > 1) o += L"[" + std::to_wstring(i) + L"]";
                    o += L"=" + out(&x, v, at == dflt ? v : nullptr, true);
                }
            return o + L")";
        }
        case K::Array:
        {
            const auto* a = reinterpret_cast<const Array*>(at);
            if (!a->num) return L"";
            std::wstring o = L"(";
            for (int i = 0; i < a->num; ++i) o += (i ? L"," : L"") + out(of(f->inner), a->data + i * of(f->inner)->size, nullptr, true);
            return o + L")";
        }
        }
        return L"";
    }

    std::wstring word(const wchar_t*& t)
    {
        std::wstring s;
        while (std::iswalnum(*t) || *t == L'_' || *t == L'-' || *t == L'+' || *t == L'.' || *t == L':') s += *t++;
        return s;
    }
    bool string_in(const wchar_t*& t, std::wstring& s)
    {
        if (*t++ != L'"') return false;
        while (*t && *t != L'"')
        {
            if (*t != L'\\') { s += *t++; continue; }
            ++t;
            const wchar_t c = *t++;
            s += c == L'n' ? L'\n' : c == L'r' ? L'\r' : c == L't' ? L'\t' : c;
        }
        return *t++ == L'"';
    }
    bool in(const Field* f, const wchar_t*& t, unsigned char* at, bool within)
    {
        std::wstring s;
        switch (f->k)
        {
        case K::Int: case K::Byte: case K::Address: case K::Float:
        {
            s = word(t);
            wchar_t* end = nullptr;
            if (f->k == K::Float)
            {
                const float v = std::wcstof(s.c_str(), &end);
                std::memcpy(at, &v, 4);
            }
            else
            {
                const auto v = std::wcstoll(s.c_str(), &end, 10);
                std::memcpy(at, &v, static_cast<size_t>(f->size));
            }
            return !s.empty() && *end == 0;
        }
        case K::Enum:
            s = word(t);
            for (size_t i = 0; i < f->names->size(); ++i)
                if (s == (*f->names)[i]) return *at = static_cast<unsigned char>(i), true;
            return false;
        case K::Bool:
            s = word(t);
            *at = s == L"True" || s == L"1";
            return s == L"True" || s == L"False" || s == L"1" || s == L"0";
        case K::Name: case K::Str:
            if (!within) { s = t; t += s.size(); }
            else if (!string_in(t, s)) return false;
            if (f->k == K::Name) { const int32_t n = name_of(s); std::memcpy(at, &n, 4); }
            else { unmake(f, at); set_str(reinterpret_cast<Array*>(at), s); }
            return true;
        case K::Struct:
            if (*t++ != L'(') return false;
            while (*t != L')')
            {
                s = word(t);
                int i = 0;
                if (*t == L'[') { i = static_cast<int>(std::wcstol(t + 1, nullptr, 10)); while (*t && *t++ != L']') {} }
                if (*t++ != L'=') return false;
                const Field* x = nullptr;
                for (auto& y : shape(f)->fields)
                    if (_wcsicmp(y.name.c_str(), s.c_str()) == 0) x = &y;
                if (!x || i < 0 || i >= x->dim || !in(x, t, at + x->offset + i * x->size, true)) return false;
                if (*t == L',') ++t;
                else if (*t != L')') return false;
            }
            return ++t, true;
        case K::Array:
        {
            auto* a = reinterpret_cast<Array*>(at);
            unmake(f, at);
            if (*t++ != L'(') return false;
            const Field* e = of(f->inner);
            while (*t != L')')
            {
                auto* more = static_cast<unsigned char*>(FMemory::Malloc(static_cast<size_t>((a->num + 1) * e->size), 0));
                if (a->num) std::memcpy(more, a->data, static_cast<size_t>(a->num * e->size));
                FMemory::Free(a->data);
                a->data = more;
                make(e, more + a->num * e->size);
                a->max = ++a->num;
                if (!in(e, t, more + (a->num - 1) * e->size, true)) return false;
                if (*t == L',') ++t;
                else if (*t != L')') return false;
            }
            return ++t, true;
        }
        }
        return false;
    }

    // --- the exported members
    auto FField::GetName() -> std::wstring { return of(this)->name; }
    auto FField::GetNext() -> FField*& { return of(this)->next; }
    auto FField::GetClassPrivate() -> FFieldClass*&
    {
        static FFieldClass* c;
        return c = reinterpret_cast<FFieldClass*>(this); // the field stands for its class
    }
    auto FFieldClass::GetCastFlags() const -> uint64_t
    {
        const K k = of(this)->k;
        return k == K::Struct ? 0x100000 : k == K::Array ? 0x200000 : 1;
    }
    auto FProperty::GetOffset_Internal() -> int32_t& { return of(this)->offset; }
    auto FProperty::GetElementSize() -> int32_t& { return of(this)->size; }
    auto FProperty::GetArrayDim() -> int32_t& { return of(this)->dim; }
    auto FProperty::HasAnyPropertyFlags(uint64_t flags) const -> bool { return (of(this)->flags & flags) != 0; }
    auto FProperty::InitializeValue(void* dest) const -> void { ++g_objects; make(of(this), static_cast<unsigned char*>(dest)); }
    auto FProperty::DestroyValue(void* dest) const -> void { --g_objects; unmake(of(this), static_cast<unsigned char*>(dest)); }
    auto FProperty::ExportTextItem_Direct(FString& o, const void* v, const void* d, UObject*, int32_t, UObject*) const -> void
    {
        Array a{};
        set_str(&a, out(of(this), static_cast<const unsigned char*>(v), static_cast<const unsigned char*>(d), false));
        std::memcpy(&o, &a, sizeof a);
    }
    auto FProperty::ImportText_Direct(const wchar_t* t, void* v, UObject*, int32_t, FOutputDevice* errors) const -> const wchar_t*
    {
        if (in(of(this), t, static_cast<unsigned char*>(v), false)) return t;
        std::printf("stopped at: %.60ls\n", t);
        using Say = void (*)(void*, const wchar_t*, int, const void*);
        (*reinterpret_cast<Say**>(errors))[1](errors, L"not taken", 2, nullptr);
        return nullptr;
    }
    auto FStructProperty::GetStruct() -> TObjectPtr<UScriptStruct>& { return of(this)->st; }
    auto FArrayProperty::GetInner() -> FProperty*& { return of(this)->inner; }
    auto UStruct::GetChildProperties() -> FField*& { return reinterpret_cast<Shape*>(this)->first; }
    auto UStruct::GetSuperStruct() -> UStruct*& { return reinterpret_cast<Shape*>(this)->super; }
    auto UFunction::GetParmsSize() -> uint16_t& { return reinterpret_cast<Shape*>(this)->parms; }
    auto FMemory::Malloc(size_t count, uint32_t) -> void* { ++g_blocks; return std::malloc(count); }
    auto FMemory::Free(void* p) -> void { if (p) { --g_blocks; std::free(p); } }

    // --- the chip
    Shape* with(std::vector<Field> fields, int32_t size)
    {
        auto* s = new Shape;
        s->fields = std::move(fields);
        for (size_t i = 0; i < s->fields.size(); ++i)
            s->fields[i].next = i + 1 < s->fields.size() ? reinterpret_cast<FField*>(&s->fields[i + 1]) : nullptr;
        s->first = s->fields.empty() ? nullptr : reinterpret_cast<FField*>(s->fields.data());
        s->size = size;
        s->parms = static_cast<uint16_t>(size);
        return s;
    }
    Field fl(const wchar_t* n, K k, int32_t at, int32_t dim = 1)
    {
        Field f;
        f.name = n; f.k = k; f.offset = at; f.dim = dim;
        f.size = k == K::Byte || k == K::Enum || k == K::Bool ? 1 : k == K::Int || k == K::Float ? 4 : k == K::Str || k == K::Array ? 16 : 8;
        return f;
    }
    Field en(const wchar_t* n, int32_t at, const std::vector<const wchar_t*>& names) { auto f = fl(n, K::Enum, at); f.names = &names; return f; }
    Field st(const wchar_t* n, int32_t at, Shape* s, int32_t dim = 1)
    {
        auto f = fl(n, K::Struct, at, dim);
        f.st.ptr = reinterpret_cast<UScriptStruct*>(s); f.size = s->size;
        return f;
    }
    Field ar(const wchar_t* n, int32_t at, Field inner) { auto f = fl(n, K::Array, at); f.inner = reinterpret_cast<FProperty*>(new Field(inner)); return f; }

    const std::vector<const wchar_t*> KINDS{L"Formula", L"If", L"Else", L"End", L"Sequence", L"Repeat", L"Set", L"Pulse", L"Wait", L"WaitUntil"};
    const std::vector<const wchar_t*> OPS{L"Add", L"Subtract", L"Multiply", L"Divide", L"Min", L"Max", L"Average", L"Invert", L"Negate", L"Absolute",
        L"Greater", L"Less", L"Equal", L"And", L"Or", L"Xor", L"Not", L"Nand", L"Nor", L"Delay", L"OnDelay", L"OffDelay", L"Pulse", L"Toggle", L"Latch",
        L"Blink", L"Counter", L"Pass", L"Pid", L"Gate", L"Modulo", L"Power", L"Floor", L"Round", L"SquareRoot", L"Integrate", L"Select", L"Register",
        L"Changed", L"UpDownCounter", L"Clamp", L"MapRange", L"Sine", L"Cosine", L"AngleOf", L"AngleDifference", L"MakeVector", L"VectorPart", L"Length", L"Random"};
    const std::vector<const wchar_t*> SOURCES{L"None", L"Input", L"Row", L"Value", L"Constant"};
    const std::vector<const wchar_t*> MODES{L"Held", L"Fire"};

    struct Chip { int32_t index; bool alive; Array ears; int32_t max[3]; int32_t sockets[2]; alignas(8) unsigned char program[0x58]; };
    Shape *g_program, *g_chip, *g_set;
    std::vector<Chip*> g_chips;

    void describe()
    {
        auto* src = with({en(L"Kind", 0, SOURCES), fl(L"ID", K::Int, 4), fl(L"Constant", K::Float, 8), fl(L"bOnOff", K::Bool, 12)}, 16);
        auto* inp = with({fl(L"ID", K::Int, 0), fl(L"Port", K::Int, 4), fl(L"Key", K::Name, 8), fl(L"SourceModuleAddress", K::Address, 0x10), fl(L"Name", K::Str, 0x18)}, 0x28);
        auto* row = with({fl(L"ID", K::Int, 0), en(L"Kind", 4, KINDS), en(L"Operation", 5, OPS), fl(L"Flags", K::Byte, 6), st(L"Sources", 8, src, 3),
            fl(L"Params", K::Float, 0x38, 3), fl(L"ValueId", K::Int, 0x44), fl(L"Name", K::Str, 0x48)}, 0x58);
        auto* val = with({fl(L"ID", K::Int, 0), fl(L"Name", K::Str, 8)}, 0x18);
        auto* o = with({fl(L"ID", K::Int, 0), fl(L"Port", K::Int, 4), fl(L"OutputKey", K::Name, 8), fl(L"TargetModuleAddress", K::Address, 0x10),
            en(L"Mode", 0x18, MODES), st(L"Source", 0x1c, src), st(L"Trigger", 0x2c, src), fl(L"bReleaseWhenUnset", K::Bool, 0x3c),
            st(L"OverrideCondition", 0x40, src), st(L"OverrideValue", 0x50, src)}, 0x60);
        g_program = with({ar(L"Inputs", 0, st(L"Inputs", 0, inp)), ar(L"Rows", 0x10, st(L"Rows", 0, row)), ar(L"Values", 0x20, st(L"Values", 0, val)),
            ar(L"Outputs", 0x30, st(L"Outputs", 0, o)), ar(L"PortHints", 0x40, fl(L"PortHints", K::Str, 0)), fl(L"NextId", K::Int, 0x50)}, 0x58);
        g_chip = with({fl(L"OnChipStateChanged", K::Str, offsetof(Chip, ears)), st(L"Program", offsetof(Chip, program), g_program)}, sizeof(Chip));
        auto a = st(L"InProgram", 0, g_program); a.flags = 0x80 | 0x100 | 0x2; // const&
        auto b = fl(L"bResetState", K::Bool, 0x58); b.flags = 0x80;
        auto r = fl(L"ReturnValue", K::Bool, 0x59); r.flags = 0x80 | 0x100 | 0x400;
        g_set = with({a, b, r}, 0x5a);
    }

    FWeakObjectPtr::FWeakObjectPtr(const UObject* o) : ObjectIndex(-1), ObjectSerialNumber(0)
    {
        for (auto* c : g_chips) if (reinterpret_cast<const UObject*>(c) == o) ObjectIndex = c->index;
    }
    auto FWeakObjectPtr::Get() const -> UObject*
    {
        if (ObjectIndex < 0) return nullptr;
        auto* c = g_chips[static_cast<size_t>(ObjectIndex)];
        return c->alive ? reinterpret_cast<UObject*>(c) : nullptr;
    }
    auto UObject::GetPropertyByNameInChain(const wchar_t* name) -> FProperty*
    {
        for (auto& f : g_chip->fields) if (f.name == name) return reinterpret_cast<FProperty*>(&f);
        return nullptr;
    }
    auto UObject::GetFunctionByNameInChain(const wchar_t* name) -> UFunction*
    {
        return std::wcscmp(name, L"SetProgram") == 0 ? reinterpret_cast<UFunction*>(g_set) : nullptr;
    }
    // As the game's: room for it, then its own copy.
    auto UObject::ProcessEvent(UFunction*, void* params) -> void
    {
        auto* c = reinterpret_cast<Chip*>(this);
        auto* p = static_cast<unsigned char*>(params);
        const auto* lists = reinterpret_cast<Array*>(p);
        if (lists[0].num > c->max[0] || lists[3].num > c->max[1]) return;
        const Field whole = st(L"Program", 0, g_program);
        const std::wstring text = out(&whole, p, p, false);
        unmake(&whole, c->program);
        const wchar_t* t = text.c_str();
        // Empty lists come out as nothing; read them back as "()".
        std::wstring fixed;
        for (; *t; ++t) { fixed += *t; if (*t == L'=' && (t[1] == L',' || t[1] == L')')) fixed += L"()"; }
        t = fixed.c_str();
        if (!in(&whole, t, c->program, false)) throw std::runtime_error("the fake cannot copy");
        p[0x59] = 1;
    }
} // namespace RC::Unreal

using namespace RC;
using namespace RC::Unreal;

// FakeChip(inputs, outputs, cells) -> its address
static int fake_chip(const LuaMadeSimple::Lua& lua)
{
    auto* c = new Chip{};
    c->index = static_cast<int32_t>(g_chips.size());
    c->alive = true;
    for (auto& m : c->max) m = static_cast<int32_t>(lua.get_integer());
    g_chips.push_back(c);
    lua.set_integer(reinterpret_cast<int64_t>(c));
    return 1;
}
static int fake_kill(const LuaMadeSimple::Lua& lua) { reinterpret_cast<Chip*>(lua.get_integer())->alive = false; return 0; }
static int fake_ears(const LuaMadeSimple::Lua& lua)
{
    auto* c = reinterpret_cast<Chip*>(lua.get_integer());
    const std::string s(lua.get_string());
    FMemory::Free(c->ears.data);
    set_str(&c->ears, std::wstring(s.begin(), s.end()));
    return 0;
}
static int fake_used(const LuaMadeSimple::Lua& lua) { lua.set_integer(g_blocks); lua.set_integer(g_objects); return 2; }

static int fake_sleep(const LuaMadeSimple::Lua& lua) { Sleep(static_cast<DWORD>(lua.get_integer())); return 0; }

static std::wstring wide(std::string_view s)
{
    std::wstring w(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}
// The visible box a file's name is typed into.
static HWND name_box(HWND window)
{
    HWND found = nullptr;
    EnumChildWindows(window, [](HWND h, LPARAM p) -> BOOL {
        wchar_t c[32]{};
        GetClassNameW(h, c, 32);
        if (std::wcscmp(c, L"Edit") != 0 || !IsWindowVisible(h) || GetDlgCtrlID(h) == 0) return TRUE;
        wchar_t parent[32]{};
        GetClassNameW(GetParent(h), parent, 32);
        if (std::wcscmp(parent, L"ComboBox") != 0) return TRUE;
        *reinterpret_cast<HWND*>(p) = h;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
// FakeWindow(title, the name it has to offer, the path to type; none: cancel)
static int fake_window(const LuaMadeSimple::Lua& lua)
{
    const auto title = wide(lua.get_string()), offered = wide(lua.get_string());
    const bool cancel = !lua.is_string();
    const auto path = cancel ? std::wstring() : wide(lua.get_string());
    for (int i = 0; i < 200; ++i, Sleep(50))
    {
        const HWND w = FindWindowW(L"#32770", title.c_str());
        const HWND box = w && IsWindowVisible(w) ? name_box(w) : nullptr;
        if (!box) continue;
        wchar_t has[256]{};
        SendMessageW(box, WM_GETTEXT, 256, reinterpret_cast<LPARAM>(has));
        if (offered != has && offered + L".txt" != has) continue; // not filled yet
        Sleep(200);
        if (!cancel) SendMessageW(box, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(path.c_str()));
        PostMessageW(w, WM_COMMAND, cancel ? IDCANCEL : IDOK, 0);
        return 0;
    }
    throw std::runtime_error("no window of that title and name");
}

extern "C" __declspec(dllexport) int run_host(const wchar_t* dll, const char* script)
{
    const auto module = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) return std::printf("main.dll not loaded: error %lu\n", GetLastError()), 1;
    const auto start = reinterpret_cast<CppUserModBase* (*)()>(GetProcAddress(module, "start_mod"));
    const auto stop = reinterpret_cast<void (*)(CppUserModBase*)>(GetProcAddress(module, "uninstall_mod"));
    if (!start || !stop) return std::printf("start_mod or uninstall_mod missing\n"), 1;
    describe();
    int result = 0;
    auto* mod = start();
    try
    {
        auto& lua = LuaMadeSimple::new_state();
        lua.open_all_libs();
        lua.register_function("FakeChip", &fake_chip);
        lua.register_function("FakeKill", &fake_kill);
        lua.register_function("FakeEars", &fake_ears);
        lua.register_function("FakeUsed", &fake_used);
        lua.register_function("FakeSleep", &fake_sleep);
        lua.register_function("FakeWindow", &fake_window);
        mod->on_update();
        mod->on_unreal_init();
        mod->on_lua_start(L"CoopSync", lua, lua, lua, &lua);
        if (lua_getglobal(lua.get_lua_state(), "ChipTextGet") != LUA_TNIL) throw std::runtime_error("registered for a foreign mod");
        lua_pop(lua.get_lua_state(), 1);
        mod->on_lua_start(L"ChipClipboard", lua, lua, lua, &lua);
        mod->on_lua_start(lua, lua, lua, &lua);
        mod->on_cpp_mods_loaded();
        lua.execute_file(script);
        mod->on_lua_stop(L"ChipClipboard", lua, lua, lua, &lua);
    }
    catch (std::exception& e)
    {
        std::printf("%s\n", e.what());
        result = 1;
    }
    std::fflush(stdout);
    stop(mod);
    return result;
}
