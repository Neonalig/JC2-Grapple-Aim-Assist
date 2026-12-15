#include "../src/Plugin.cpp"

__declspec(naked) const BYTE* __cdecl InvokeResolverLoad(const BYTE*)
{
    __asm {
        push ebx
        push esi
        mov esi, [esp + 12]
        call ResolverLoad
        mov eax, ebx
        pop esi
        pop ebx
        ret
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

    resolverSensor = alternateAim;
    result = InvokeResolverLoad(entryAddress);
    if (result != alternateAim || Read<const BYTE*>(entryAddress, 0x184) != stockAim)
        return 6;
    resolverSensor = nullptr;
    if (ResolverAim(entryAddress) != stockAim)
        return 7;
    return 0;
}
