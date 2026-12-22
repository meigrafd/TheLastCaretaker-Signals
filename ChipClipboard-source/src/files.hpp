// Windows' own "Save as" and "Open" windows, on a thread of their own: the
// game, and the others in it, go on meanwhile. One at a time.
//
//   ChipFileSave(text, name, title) -> true; nil, "busy" | why
//   ChipFileOpen(title)             -> true; nil, "busy" | why
//   ChipFileResult() -> "open"                 the window is still there
//                       "cancelled"
//                       "saved", path
//                       "opened", path, text
//                       "failed", why
//                       nothing                there was none
//       A result is told once.
//
// The file is written and read here: Lua's io takes no path with letters
// outside the system's code page. Text is UTF-8.
#pragma once

#include <atomic>
#include <memory>
#include <string>

#include <Windows.h>
#include <process.h>
#include <shlobj_core.h>
#include <shobjidl.h>

#include "text.hpp"

namespace chip::files
{
    // Far more than a program needs; what is larger is no such file.
    constexpr LONGLONG FILE_MAX = 16 << 20;

    struct Job
    {
        bool save = false;
        std::wstring name, title;
        HWND owner = nullptr;
        HMODULE self = nullptr;
        std::string text; // to be written, or what was read
        std::string path, result;
        std::atomic<bool> done = false;
    };
    inline std::shared_ptr<Job> g_job;

    struct Handle
    {
        HANDLE h;
        ~Handle()
        {
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        }
    };

    inline std::string trouble(const char* what, DWORD code) { return std::string(what) + ", Windows error " + std::to_string(code); }

    inline std::string write(const wchar_t* path, const std::string& text)
    {
        const Handle f{CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
        if (f.h == INVALID_HANDLE_VALUE) return trouble("the file cannot be made", GetLastError());
        DWORD n = 0;
        if (!WriteFile(f.h, text.data(), static_cast<DWORD>(text.size()), &n, nullptr) || n != text.size())
            return trouble("the file cannot be written", GetLastError());
        return {};
    }

    inline std::string read(const wchar_t* path, std::string& text)
    {
        const Handle f{CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
        if (f.h == INVALID_HANDLE_VALUE) return trouble("the file cannot be opened", GetLastError());
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(f.h, &size)) return trouble("the file cannot be read", GetLastError());
        if (size.QuadPart > FILE_MAX) return text.clear(), std::string(); // no program: told as such
        text.resize(static_cast<size_t>(size.QuadPart));
        DWORD n = 0;
        if (!ReadFile(f.h, text.data(), static_cast<DWORD>(text.size()), &n, nullptr)) return trouble("the file cannot be read", GetLastError());
        text.resize(n);
        // An editor may have saved it with a mark, or in 16 bits.
        if (text.starts_with("\xEF\xBB\xBF")) text.erase(0, 3);
        else if (text.starts_with("\xFF\xFE"))
        {
            const std::wstring w(reinterpret_cast<const wchar_t*>(text.data()) + 1, text.size() / 2 - 1);
            text = chip::text::narrow(w.data(), w.size());
        }
        return {};
    }

    // The window; what became of it, and the path.
    inline std::string ask(const Job& job, std::wstring& path)
    {
        IFileDialog* d = nullptr;
        HRESULT hr = CoCreateInstance(job.save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d));
        if (FAILED(hr)) return trouble("no window", static_cast<DWORD>(hr));
        const COMDLG_FILTERSPEC kinds[] = {{L"*.txt", L"*.txt"}, {L"*.*", L"*.*"}};
        FILEOPENDIALOGOPTIONS o = 0;
        d->GetOptions(&o);
        // The game's own working folder has to stay what it is.
        d->SetOptions(o | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | (job.save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST));
        d->SetFileTypes(2, kinds);
        d->SetDefaultExtension(L"txt");
        d->SetTitle(job.title.c_str());
        if (job.save) d->SetFileName(job.name.c_str());
        // The first time in "Documents"; after that Windows remembers the folder.
        IShellItem* folder = nullptr;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))))
        {
            d->SetDefaultFolder(folder);
            folder->Release();
        }
        hr = d->Show(job.owner);
        std::string result = hr == HRESULT_FROM_WIN32(ERROR_CANCELLED) ? "cancelled" : FAILED(hr) ? trouble("no window", static_cast<DWORD>(hr)) : "";
        IShellItem* item = nullptr;
        if (result.empty() && SUCCEEDED(hr = d->GetResult(&item)))
        {
            PWSTR p = nullptr;
            if (SUCCEEDED(hr = item->GetDisplayName(SIGDN_FILESYSPATH, &p)))
            {
                path = p;
                CoTaskMemFree(p);
            }
            item->Release();
        }
        if (result.empty() && FAILED(hr)) result = trouble("no path", static_cast<DWORD>(hr));
        d->Release();
        return result;
    }

    inline void work(Job& job)
    {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        try
        {
            std::wstring path;
            std::string bad = ask(job, path);
            if (bad.empty()) bad = job.save ? write(path.c_str(), job.text) : read(path.c_str(), job.text);
            job.path = chip::text::narrow(path.data(), path.size());
            if (bad == "cancelled") job.result = bad;
            else if (bad.empty()) job.result = job.save ? "saved" : "opened";
            else
            {
                job.result = "failed";
                job.path = bad;
            }
        }
        catch (...)
        {
            job.result = "failed"; // no memory
        }
        if (SUCCEEDED(com)) CoUninitialize();
        job.done = true;
    }

    inline unsigned __stdcall run(void* given)
    {
        HMODULE self = nullptr;
        {
            const std::unique_ptr<std::shared_ptr<Job>> job(static_cast<std::shared_ptr<Job>*>(given));
            self = (*job)->self;
            work(**job);
        }
        FreeLibraryAndExitThread(self, 0);
    }

    inline int start(const RC::Lua& lua, std::shared_ptr<Job> job)
    {
        if (g_job && !g_job->done) return chip::text::refuse(lua, "busy");
        // In front of the game, which takes no clicks meanwhile.
        const HWND front = GetForegroundWindow();
        DWORD process = 0;
        if (front) GetWindowThreadProcessId(front, &process);
        if (process == GetCurrentProcessId()) job->owner = front;
        // The DLL stays loaded for as long as the thread runs, also when UE4SS
        // reloads its mods.
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&run), &job->self))
            return chip::text::refuse(lua, trouble("no module", GetLastError()));
        auto given = std::make_unique<std::shared_ptr<Job>>(job);
        const auto thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, &run, given.get(), 0, nullptr));
        if (!thread)
        {
            FreeLibrary(job->self);
            return chip::text::refuse(lua, "no thread");
        }
        given.release();
        CloseHandle(thread);
        g_job = std::move(job);
        lua.set_bool(true);
        return 1;
    }

    inline int save(const RC::Lua& lua)
    {
        auto job = std::make_shared<Job>();
        job->save = true;
        job->text = chip::text::text_arg(lua);
        job->name = chip::text::widen(chip::text::text_arg(lua));
        job->title = chip::text::widen(chip::text::text_arg(lua));
        return start(lua, std::move(job));
    }

    inline int open(const RC::Lua& lua)
    {
        auto job = std::make_shared<Job>();
        job->title = chip::text::widen(chip::text::text_arg(lua));
        return start(lua, std::move(job));
    }

    inline int result(const RC::Lua& lua)
    {
        if (!g_job) return 0;
        if (!g_job->done)
        {
            lua.set_string("open", 4);
            return 1;
        }
        const auto job = std::move(g_job);
        g_job.reset();
        lua.set_string(job->result.data(), job->result.size());
        lua.set_string(job->path.data(), job->path.size());
        if (job->result != "opened") return 2;
        lua.set_string(job->text.data(), job->text.size());
        return 3;
    }

    inline void register_all(const RC::Lua& lua)
    {
        lua.register_function("ChipFileSave", &save);
        lua.register_function("ChipFileOpen", &open);
        lua.register_function("ChipFileResult", &result);
    }
} // namespace chip::files
