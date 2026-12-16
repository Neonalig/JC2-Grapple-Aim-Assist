#include "Diagnostics.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <cwchar>
#include <intrin.h>

namespace diagnostics
{
namespace
{
using Exit = void(WINAPI*)(UINT);
Exit nextExit;
const wchar_t* logPath;
void* pluginBase;
thread_local const char* stage;

struct Fault
{
    std::atomic<DWORD> sequence{}, time{}, thread{}, code{}, pc{}, address{};
    std::atomic<const char*> stage{};
};

std::array<Fault, 8> faults;
std::atomic<DWORD> faultCount{};

void Append(const char* message)
{
    const HANDLE file = CreateFileW(logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    char line[512];
    const int size = std::snprintf(line, sizeof(line), "[%llu] %s\r\n", GetTickCount64(), message);
    DWORD written{};
    if (size > 0 && static_cast<unsigned>(size) < sizeof(line))
        WriteFile(file, line, static_cast<DWORD>(size), &written, nullptr);
    CloseHandle(file);
}

void ModuleAddress(char* output, size_t size, DWORD address)
{
    MEMORY_BASIC_INFORMATION memory{};
    wchar_t path[MAX_PATH]{};
    const auto* pc = reinterpret_cast<const void*>(address);
    if (VirtualQuery(pc, &memory, sizeof(memory)) && memory.Type == MEM_IMAGE &&
        GetModuleFileNameW(static_cast<HMODULE>(memory.AllocationBase), path, ARRAYSIZE(path)) < ARRAYSIZE(path) && path[0])
    {
        const auto* separator = std::wcsrchr(path, L'\\');
        std::snprintf(output, size, "%ls+0x%08lX", separator ? separator + 1 : path,
                      address - reinterpret_cast<DWORD>(memory.AllocationBase));
    }
    else
    {
        std::snprintf(output, size, "0x%08lX", address);
    }
}

LONG CALLBACK ObserveFault(EXCEPTION_POINTERS* exception)
{
    const auto& record = *exception->ExceptionRecord;
    if (record.ExceptionCode != EXCEPTION_ACCESS_VIOLATION && record.ExceptionCode != EXCEPTION_IN_PAGE_ERROR &&
        record.ExceptionCode != EXCEPTION_ILLEGAL_INSTRUCTION && record.ExceptionCode != EXCEPTION_PRIV_INSTRUCTION)
        return EXCEPTION_CONTINUE_SEARCH;

    const DWORD sequence = faultCount.fetch_add(1) + 1;
    auto& fault = faults[(sequence - 1) % faults.size()];
    fault.sequence.store(0);
    fault.time.store(GetTickCount());
    fault.thread.store(GetCurrentThreadId());
    fault.code.store(record.ExceptionCode);
    fault.pc.store(reinterpret_cast<DWORD>(record.ExceptionAddress));
    fault.address.store(record.NumberParameters >= 2 ? record.ExceptionInformation[1] : 0);
    fault.stage.store(stage);
    fault.sequence.store(sequence);

    MEMORY_BASIC_INFORMATION memory{};
    if (VirtualQuery(record.ExceptionAddress, &memory, sizeof(memory)) && memory.AllocationBase == pluginBase)
    {
        char line[200];
        std::snprintf(line, sizeof(line), "Grapple exception 0x%08lX at ASI+0x%08lX, address 0x%08lX, stage %s.",
                      record.ExceptionCode, fault.pc.load() - reinterpret_cast<DWORD>(pluginBase),
                      fault.address.load(), stage ? stage : "outside grapple callback");
        Append(line);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void WINAPI RecordExit(UINT code)
{
    if (code)
    {
        char line[384], location[128];
        ModuleAddress(location, sizeof(location), reinterpret_cast<DWORD>(_ReturnAddress()));
        std::snprintf(line, sizeof(line), "Native exit 0x%08X from %s, PID %lu, thread %lu, stage %s.",
                      code, location, GetCurrentProcessId(), GetCurrentThreadId(), stage ? stage : "outside grapple callback");
        Append(line);
        void* stack[20]{};
        const auto count = CaptureStackBackTrace(1, ARRAYSIZE(stack), stack, nullptr);
        for (unsigned i = 0; i < count; ++i)
        {
            ModuleAddress(location, sizeof(location), reinterpret_cast<DWORD>(stack[i]));
            std::snprintf(line, sizeof(line), "Exit stack %u %s", i, location);
            Append(line);
        }
        const DWORD now = GetTickCount();
        const DWORD last = faultCount.load();
        for (DWORD i = 0; i < faults.size() && last > i; ++i)
        {
            const DWORD sequence = last - i;
            const auto& fault = faults[(sequence - 1) % faults.size()];
            const DWORD age = now - fault.time.load();
            if (fault.sequence.load() != sequence || age > 10000)
                continue;
            ModuleAddress(location, sizeof(location), fault.pc.load());
            const auto* phase = fault.stage.load();
            std::snprintf(line, sizeof(line), "Recent first-chance exception 0x%08lX at %s, address 0x%08lX, thread %lu, %lu ms before exit, stage %s.",
                          fault.code.load(), location, fault.address.load(), fault.thread.load(), age, phase ? phase : "outside grapple callback");
            if (fault.sequence.load() == sequence)
                Append(line);
        }
    }
    nextExit(code);
}
}

void Start(void* volatile* exitSlot, const wchar_t* path)
{
    logPath = path;
    MEMORY_BASIC_INFORMATION memory{};
    if (VirtualQuery(reinterpret_cast<const void*>(&ObserveFault), &memory, sizeof(memory)))
        pluginBase = memory.AllocationBase;
    const bool observing = AddVectoredExceptionHandler(0, &ObserveFault) != nullptr;

    const auto native = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "ExitProcess"));
    const auto composition = GetModuleHandleW(L"JC2AssetComposition.asi");
    const auto observer = composition ? reinterpret_cast<void*>(GetProcAddress(composition, "JC2RecordExit")) : nullptr;
    const auto expected = *exitSlot;
    DWORD protection{};
    bool armed = false;
    auto* page = const_cast<void**>(exitSlot);
    if (expected && (expected == native || expected == observer) &&
        VirtualProtect(page, sizeof(*exitSlot), PAGE_READWRITE, &protection))
    {
        nextExit = reinterpret_cast<Exit>(expected);
        armed = InterlockedCompareExchangePointer(exitSlot, reinterpret_cast<void*>(&RecordExit), expected) == expected;
        DWORD unused{};
        VirtualProtect(page, sizeof(*exitSlot), protection, &unused);
    }
    Append(armed ? "Native exit diagnostics armed." : "Native exit diagnostics could not be armed.");
    if (!observing)
        Append("Native exception diagnostics could not be armed.");
}

Stage::Stage(const char* name) : previous(stage) { stage = name; }
Stage::~Stage() { stage = previous; }
}
