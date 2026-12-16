#include "../src/Plugin.cpp"

namespace
{
__declspec(naked) const BYTE* __cdecl InvokeResolverLoad(const BYTE*)
{
    __asm {
        push ebx
        push esi
        mov esi, [esp + 12]
        call ResolverLoad
        nop
        mov eax, ebx
        pop esi
        pop ebx
        ret
    }
}

DWORD WINAPI WaitForPatchTest(LPVOID event)
{
    WaitForSingleObject(event, INFINITE);
    return 0;
}

bool TestPatchRestore()
{
    auto* memory = static_cast<BYTE*>(VirtualAlloc(nullptr, kImageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!memory)
        return false;
    const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    const HANDLE worker = event ? CreateThread(nullptr, 0, &WaitForPatchTest, event, 0, nullptr) : nullptr;
    bool passed = false;
    if (worker)
    {
        image = memory;
        Patch patches[]{{kPreferredBase + 16, memory + 128, 0xe8, {0x8b, 0x86, 0x34, 0x0a, 0, 0}, 6}};
        const auto original = patches[0].expected;
        const auto replacement = Replacement(patches[0]);
        std::memcpy(memory + 16, original.data(), original.size());
        passed = WriteGameplayPatches(patches, true) && std::memcmp(memory + 16, replacement.data(), replacement.size()) == 0 &&
                 WriteGameplayPatches(patches, false) && std::memcmp(memory + 16, original.data(), original.size()) == 0;
        memory[16] = 0xcc;
        passed = passed && !WriteGameplayPatches(patches, true) && memory[16] == 0xcc;
        for (const auto& patch : GameplayPatches())
            std::memcpy(Address(patch.va), patch.expected.data(), patch.size);
        constexpr BYTE sensorLoad[]{0x8b, 0x96, 0x34, 0x0a, 0, 0};
        std::memcpy(Address(0x61dabb), sensorLoad, sizeof(sensorLoad));
        for (int cycle = 0; cycle < 2; ++cycle)
        {
            passed = passed && SetGameplayHooks(true) && *Address(0x61d71f) == 0xe8 &&
                     std::memcmp(Address(0x61dabb), sensorLoad, sizeof(sensorLoad)) == 0 &&
                     SetGameplayHooks(false) && *Address(0x61d71f) == 0x8b;
        }
        auto** start = reinterpret_cast<void**>(Address(kFireStartSlot));
        auto** tick = reinterpret_cast<void**>(Address(kFireUpdateSlot));
        *start = Address(kFireStart);
        *tick = memory;
        passed = passed && !AttachFireCallbacks() && *start == Address(kFireStart);
        *tick = Address(kFireUpdate);
        passed = passed && AttachFireCallbacks() && *start == reinterpret_cast<void*>(&StartFire) &&
                 *tick == reinterpret_cast<void*>(&UpdateFire) && nextFireStart == Address(kFireStart) &&
                 nextFire == Address(kFireUpdate) && AttachFireCallbacks();
        image = nullptr;
        SetEvent(event);
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
    }
    if (event)
        CloseHandle(event);
    VirtualFree(memory, 0, MEM_RELEASE);
    return passed;
}
}

int main()
{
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
        nop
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
        nop
        mov result, esi
    }
    if (result != alternateAim || Read<const BYTE*>(ownerAddress, kCharacterAim) != stockAim)
        return 2;

    frame.sensor = stockAim;
    reticleSensor = alternateAim;
    __asm {
        mov esi, entryAddress
        call ReticleLoad
        nop
        mov result, esi
    }
    if (result != alternateAim || Read<const BYTE*>(entryAddress, 0x184) != stockAim || !reticleRead)
        return 3;

    if (InvokeResolverLoad(entryAddress) != stockAim)
        return 9;
    resolverSensor = alternateAim;
    if (InvokeResolverLoad(entryAddress) != alternateAim || Read<const BYTE*>(entryAddress, 0x184) != stockAim)
        return 10;
    resolverSensor = nullptr;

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
    if (!WindowTransition(WM_ACTIVATEAPP, FALSE) || !WindowTransition(WM_ACTIVATE, WA_INACTIVE) ||
        !WindowTransition(WM_SIZE, SIZE_MINIMIZED) || !WindowTransition(WM_SIZE, SIZE_RESTORED) ||
        WindowTransition(WM_ACTIVATEAPP, TRUE) || WindowTransition(WM_PAINT, 0))
        return 7;
    if (!TestPatchRestore())
        return 8;

    return 0;
}
