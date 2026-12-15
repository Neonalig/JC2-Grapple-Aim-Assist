#include "../src/Plugin.cpp"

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
    return 0;
}
