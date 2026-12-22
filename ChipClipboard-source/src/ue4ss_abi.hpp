// The part of UE4SS v4.0.0 (30afe5ff) this mod uses, declared by hand so the
// build needs no UE4SS source tree. Names and signatures are checked by the
// linker against ue4ss.def, and that file against the real UE4SS.dll by
// build.py. The order of the virtual functions is NOT checked by the linker:
// it must stay the one of UE4SS/include/Mod/CppUserModBase.hpp (test.py compares).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#ifndef RC_API
#define RC_API __declspec(dllimport)
#endif

namespace RC
{
#ifndef RC_ABI_LUA_DECLARED // the test brings the real class
    namespace LuaMadeSimple
    {
        // Only ever used by reference: its layout is not needed.
        class Lua
        {
          public:
            using LuaFunction = int (*)(const Lua&);

            RC_API auto register_function(const std::string& name, const LuaFunction&) const -> void;
            [[nodiscard]] RC_API auto is_string(int32_t force_index = 1) const -> bool;
            // Reads up to the first zero byte and takes the value off the stack.
            [[nodiscard]] RC_API auto get_string(int32_t force_index = 1) const -> std::string_view;
            [[nodiscard]] RC_API auto is_number(int32_t force_index = 1) const -> bool;
            [[nodiscard]] RC_API auto get_number(int32_t force_index = 1) const -> double;
            [[nodiscard]] RC_API auto is_integer(int32_t force_index = 1) const -> bool;
            [[nodiscard]] RC_API auto get_integer(int32_t force_index = 1) const -> int64_t;
            [[nodiscard]] RC_API auto get_bool(int32_t force_index = 1) const -> bool;
            RC_API auto set_integer(int64_t value) const -> void;
            RC_API auto set_string(const char* str, size_t len) const -> void;
            RC_API auto set_number(double number) const -> void;
            RC_API auto set_bool(bool value) const -> void;
            RC_API auto set_nil() const -> void;
            RC_API auto get_stack_size() const -> int32_t;
            RC_API auto discard_value(int32_t force_index = 1) const -> void;
        };
    } // namespace LuaMadeSimple
#endif

    namespace GUI
    {
        class GUITab;
    }

    using Lua = LuaMadeSimple::Lua;
    using StringViewType = std::wstring_view;

    class CppUserModBase
    {
      protected:
        std::vector<std::shared_ptr<GUI::GUITab>> GUITabs{};

      public:
        std::wstring ModName{};
        std::wstring ModVersion{};
        std::wstring ModDescription{};
        std::wstring ModAuthors{};
        std::wstring ModIntendedSDKVersion{};

        RC_API CppUserModBase();
        RC_API virtual ~CppUserModBase();

        RC_API virtual auto on_update() -> void;
        RC_API virtual auto on_unreal_init() -> void;
        RC_API virtual auto on_ui_init() -> void;
        RC_API virtual auto on_program_start() -> void;
        RC_API virtual auto on_lua_start(StringViewType, Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void;
        RC_API virtual auto on_lua_start(Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void;
        RC_API virtual auto on_lua_stop(StringViewType, Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void;
        RC_API virtual auto on_lua_stop(Lua&, Lua&, Lua&, std::vector<Lua*>&) -> void;
        RC_API virtual auto on_dll_load(StringViewType) -> void;
        RC_API virtual auto render_tab() -> void;
        RC_API virtual auto on_lua_start(StringViewType, Lua&, Lua&, Lua&, Lua*) -> void;
        RC_API virtual auto on_lua_start(Lua&, Lua&, Lua&, Lua*) -> void;
        RC_API virtual auto on_lua_stop(StringViewType, Lua&, Lua&, Lua&, Lua*) -> void;
        RC_API virtual auto on_lua_stop(Lua&, Lua&, Lua&, Lua*) -> void;
        RC_API virtual auto on_cpp_mods_loaded() -> void;
    };
} // namespace RC

// The Unreal objects of UE4SS (deps/first/Unreal), only as far as text.hpp uses
// them: no data members, so nothing here depends on their layout, except the
// weak pointer, kept in room larger than it needs. All are exported members;
// the linker checks every name.
namespace RC::Unreal
{
    class UClass;
    class UFunction;
    class UObject;
    class FProperty;
    struct FWeakObjectPtr;
    namespace chip_access
    {
        struct Fields; // text.hpp: walks a struct's and a function's fields
    }

    class UObjectBase
    {
    };

    class UObjectBaseUtility : public UObjectBase
    {
    };

    class UObject : public UObjectBaseUtility
    {
      public:
        RC_API auto GetFunctionByNameInChain(const wchar_t* name) -> UFunction*;
        RC_API auto ProcessEvent(UFunction* function, void* params) -> void;
        RC_API auto GetPropertyByNameInChain(const wchar_t* name) -> FProperty*;
    };

    class FFieldClass
    {
      public:
        RC_API auto GetCastFlags() const -> uint64_t;
    };

    class FField
    {
      public:
        RC_API auto GetName() -> std::wstring;

      private:
        RC_API auto GetNext() -> FField*&;
        RC_API auto GetClassPrivate() -> FFieldClass*&;
        friend struct chip_access::Fields;
    };

    // The engine's string: an array of characters with the closing zero, in
    // memory of the game's allocator.
    class FString
    {
      public:
        wchar_t* data;
        int32_t num;
        int32_t max;
    };
    class FOutputDevice;

    class FProperty : public FField
    {
      public:
        RC_API auto GetOffset_Internal() -> int32_t&;
        RC_API auto GetElementSize() -> int32_t&;
        RC_API auto GetArrayDim() -> int32_t&;
        RC_API auto HasAnyPropertyFlags(uint64_t flags) const -> bool;
        RC_API auto InitializeValue(void* dest) const -> void;
        RC_API auto DestroyValue(void* dest) const -> void;
        RC_API auto ExportTextItem_Direct(FString& out, const void* value, const void* default_value, UObject* parent, int32_t port_flags,
                                          UObject* root) const -> void;
        RC_API auto ImportText_Direct(const wchar_t* text, void* value, UObject* owner, int32_t port_flags, FOutputDevice* errors) const
                -> const wchar_t*;
    };

    class UField : public UObject
    {
    };

    class UStruct : public UField
    {
      public:
        RC_API auto GetChildProperties() -> FField*&;
        RC_API auto GetSuperStruct() -> UStruct*&;
    };

    class UScriptStruct : public UStruct
    {
    };
    template <typename T>
    class TObjectPtr
    {
      public:
        T* ptr;
    };
    class FStructProperty : public FProperty
    {
      public:
        RC_API auto GetStruct() -> TObjectPtr<UScriptStruct>&;
    };
    class FArrayProperty : public FProperty
    {
      public:
        RC_API auto GetInner() -> FProperty*&;
    };

    // The game's allocator: what the game frees, or has filled, goes through it.
    struct FMemory
    {
        RC_API static auto Malloc(size_t count, uint32_t alignment) -> void*;
        RC_API static auto Free(void* original) -> void;
    };

    class UFunction : public UStruct
    {
      public:
        RC_API auto GetParmsSize() -> uint16_t&;
    };

    struct FWeakObjectPtr
    {
        int32_t ObjectIndex;
        int32_t ObjectSerialNumber;
        RC_API FWeakObjectPtr(const UObject* object);
        RC_API auto Get() const -> UObject*;
    };

} // namespace RC::Unreal
