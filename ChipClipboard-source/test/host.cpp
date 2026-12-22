// Runs a Lua file with main.dll loaded: host.exe <main.dll> <file.lua>
// With CHIP_FOLDER set it runs itself once more on a desktop of its own, so
// that the windows it opens are on nobody's screen.
#include <string>

#include <Windows.h>

extern "C" __declspec(dllimport) int run_host(const wchar_t* dll, const char* script);

static int unseen()
{
    wchar_t name[] = L"ChipClipboardTest";
    const HDESK desk = CreateDesktopW(name, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk) return 3;
    SetEnvironmentVariableW(L"CHIP_UNSEEN", L"1");
    std::wstring line = GetCommandLineW();
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.lpDesktop = name;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi{};
    DWORD code = 4;
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi))
    {
        if (WaitForSingleObject(pi.hProcess, 60000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 5);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseDesktop(desk);
    return static_cast<int>(code);
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3) return 2;
    if (GetEnvironmentVariableW(L"CHIP_FOLDER", nullptr, 0) && !GetEnvironmentVariableW(L"CHIP_UNSEEN", nullptr, 0)) return unseen();
    char script[MAX_PATH]{};
    WideCharToMultiByte(CP_UTF8, 0, argv[2], -1, script, MAX_PATH, nullptr, nullptr);
    return run_host(argv[1], script);
}
