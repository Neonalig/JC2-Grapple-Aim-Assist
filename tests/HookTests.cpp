#include "../src/Plugin.cpp"

namespace
{
void RaiseTestFault()
{
    __try
    {
        const ULONG_PTR details[]{0, 0x1234};
        RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, ARRAYSIZE(details), details);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

bool TestNativeExit()
{
    wchar_t directory[MAX_PATH], log[MAX_PATH], executable[MAX_PATH];
    if (!GetTempPathW(ARRAYSIZE(directory), directory) || !GetTempFileNameW(directory, L"jca", 0, log))
        return false;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    wchar_t command[MAX_PATH * 2 + 40];
    bool passed = false;
    if (GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable)) &&
        swprintf_s(command, L"\"%ls\" --native-exit \"%ls\"", executable, log) > 0 &&
        CreateProcessW(executable, command, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child))
    {
        DWORD code{};
        if (WaitForSingleObject(child.hProcess, 5000) == WAIT_OBJECT_0 &&
            GetExitCodeProcess(child.hProcess, &code) && code == 0x8000dead)
        {
            FILE* file{};
            if (_wfopen_s(&file, log, L"rb") == 0)
            {
                char output[8192]{};
                std::fread(output, 1, sizeof(output) - 1, file);
                std::fclose(file);
                passed = std::strstr(output, "Native exit 0x8000DEAD") && std::strstr(output, "Exit stack") &&
                         std::strstr(output, "Recent first-chance exception 0xC0000005") &&
                         std::strstr(output, "stage diagnostic test");
                if (!passed)
                    std::fputs(output, stderr);
            }
        }
        else
        {
            TerminateProcess(child.hProcess, 1);
        }
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }
    DeleteFileW(log);
    return passed;
}
}

int wmain(int argc, wchar_t** argv)
{
    if (argc == 3 && std::wcscmp(argv[1], L"--native-exit") == 0)
    {
        void* volatile slot = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "ExitProcess"));
        diagnostics::Start(&slot, argv[2]);
        const diagnostics::Stage stage("diagnostic test");
        RaiseTestFault();
        reinterpret_cast<void(WINAPI*)(UINT)>(slot)(0x8000dead);
        return 8;
    }

    std::array<BYTE, 0xb00> owner{};
    std::array<BYTE, 0x200> entry{};
    Sensor stock{}, alternative{};
    BYTE* stockAim = stock.data();
    BYTE* alternateAim = alternative.data();
    Write(owner.data(), kCharacterAim, stockAim);
    Write(entry.data(), 0x184, stockAim);
    auto* ownerAddress = owner.data();
    auto* entryAddress = entry.data();
    const BYTE* result{};
    BYTE carry{};
    int restored{};
    constexpr int marker = 0x3f400000;
    __asm {
        mov esi, ownerAddress
        mov eax, marker
        movd xmm0, eax
        stc
        call ShotLoadEax
        setc carry
        mov result, eax
        movd restored, xmm0
    }
    if (result != stockAim || carry != 1 || restored != marker)
        return 1;

    shotOwner = ownerAddress;
    shotAim = alternateAim;
    __asm {
        mov esi, ownerAddress
        call ShotLoadEsi
        mov result, esi
    }
    if (result != alternateAim || Read<const BYTE*>(ownerAddress, kCharacterAim) != stockAim)
        return 2;

    frame.sensor = stockAim;
    reticleSensor = alternateAim;
    __asm {
        mov esi, entryAddress
        call ReticleLoad
        mov result, esi
    }
    if (result != alternateAim || Read<const BYTE*>(entryAddress, 0x184) != stockAim || !reticleRead)
        return 3;

    std::array<BYTE, 0x2c> lua{};
    std::array<LuaValue, 8> values{};
    std::array<LuaCall, 3> calls{};
    DWORD script[]{0x05014446, 0x06000105, 0x0603484b, 0x06010099, 0x05900189};
    const DWORD* pc = script + 4;
    values[5].type = 7;
    calls[1] = {values.data(), values.data() + values.size(), 2, nullptr, &pc, 0};
    calls[2].base = values.data() + 7;
    Write(lua.data(), 0x14, &calls[2]);
    Write(lua.data(), 0x28, calls.data());
    if (GrappleSprite(lua.data()) != &values[5])
        return 4;
    script[4] ^= 1;
    if (GrappleSprite(lua.data()))
        return 5;
    if (!TestNativeExit())
        return 6;

    return 0;
}
