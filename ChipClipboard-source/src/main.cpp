// The C++ half of the mod: what UE4SS' Lua cannot do by itself.
//   ChipTextGet, ChipTextCall -> text.hpp: a chip's program as text and back
//       (Lua cannot read the fixed arrays in a row, Sources[3] and Params[3])
//   ChipFileSave, ChipFileOpen, ChipFileResult -> files.hpp: a program in a file
//   ChipClipGet()     -> the clipboard's text; nil, why
//   ChipClipSet(text) -> true; nil, why
// It hooks nothing; a thread runs only while a file window is open. No
// exception may leave it.
#include <exception>
#include <string>

#include <Windows.h>

#include "files.hpp"
#include "text.hpp"
#include "ue4ss_abi.hpp"

using RC::Lua;

namespace
{
    constexpr auto LUA_MOD = L"ChipClipboard";

    // Another program may hold the clipboard for a moment.
    bool open_clipboard()
    {
        for (int i = 0; i < 10; ++i)
        {
            if (OpenClipboard(nullptr)) return true;
            Sleep(5);
        }
        return false;
    }

    int clip_get(const Lua& lua)
    {
        if (!open_clipboard()) return chip::text::refuse(lua, "busy");
        std::string out;
        bool any = false;
        if (const HANDLE h = GetClipboardData(CF_UNICODETEXT))
            if (const auto* w = static_cast<const wchar_t*>(GlobalLock(h)))
            {
                const size_t room = GlobalSize(h) / sizeof(wchar_t);
                size_t n = 0;
                while (n < room && w[n]) ++n;
                out = chip::text::narrow(w, n);
                any = true;
                GlobalUnlock(h);
            }
        CloseClipboard();
        if (!any) return chip::text::refuse(lua, "no text");
        lua.set_string(out.data(), out.size());
        return 1;
    }

    int clip_set(const Lua& lua)
    {
        if (!lua.is_string()) return chip::text::refuse(lua, "no text");
        const std::wstring w = chip::text::widen(chip::text::text_arg(lua));
        const size_t bytes = (w.size() + 1) * sizeof(wchar_t);
        const HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
        void* const at = h ? GlobalLock(h) : nullptr;
        if (!at) return chip::text::refuse(lua, "no memory");
        std::memcpy(at, w.c_str(), bytes);
        GlobalUnlock(h);
        bool ok = false;
        if (open_clipboard())
        {
            // Given to Windows only when it took it.
            ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, h) != nullptr;
            CloseClipboard();
        }
        if (!ok)
        {
            GlobalFree(h);
            return chip::text::refuse(lua, "busy");
        }
        lua.set_bool(true);
        return 1;
    }

    class ChipClipboard final : public RC::CppUserModBase
    {
      public:
        ChipClipboard()
        {
            ModName = L"ChipClipboardNative";
            ModVersion = L"1.0";
        }

        using CppUserModBase::on_lua_start;
        // Called before the Lua half's main.lua runs.
        auto on_lua_start(RC::StringViewType mod, Lua& lua, Lua&, Lua&, Lua*) -> void override
        {
            if (mod != LUA_MOD) return;
            chip::text::register_all(lua);
            chip::files::register_all(lua);
            lua.register_function("ChipClipGet", &clip_get);
            lua.register_function("ChipClipSet", &clip_set);
        }
    };
} // namespace

extern "C" __declspec(dllexport) RC::CppUserModBase* start_mod()
{
    return new ChipClipboard();
}

extern "C" __declspec(dllexport) void uninstall_mod(RC::CppUserModBase* mod)
{
    delete mod;
}
