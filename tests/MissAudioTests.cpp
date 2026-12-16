#include "../src/MissAudio.h"

#include <Windows.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>

bool CheckMix()
{
    // JC2's offline FMOD writer uses a 68-byte header, 48 kHz stereo PCM16 and 1024-frame blocks.
    std::ifstream input("miss-test.wav", std::ios::binary);
    for (const int start : {0, 28 * 1024})
    {
        const auto audible = [&](int fromMs, int toMs) {
            input.seekg(68 + 4 * (start + 48 * fromMs));
            for (int i = 0; i < 96 * (toMs - fromMs); ++i)
            {
                short sample{};
                input.read(reinterpret_cast<char*>(&sample), sizeof(sample));
                if (std::abs(sample) > 512)
                    return true;
            }
            return false;
        };
        if (!audible(0, 60) || !audible(130, 145) || !audible(224, 250) || audible(270, 450) || !input)
            return false;
    }
    return true;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3)
        return 1;
    const auto module = LoadLibraryW(argv[1]);
    if (!module)
        return 2;
    using Create = int(WINAPI*)(void**);
    using Output = int(WINAPI*)(void*, int);
    using Init = int(WINAPI*)(void*, int, unsigned, const char*);
    using Call = int(WINAPI*)(void*);
    const auto create = reinterpret_cast<Create>(GetProcAddress(module, "FMOD_System_Create"));
    const auto output = reinterpret_cast<Output>(GetProcAddress(module, "FMOD_System_SetOutput"));
    const auto init = reinterpret_cast<Init>(GetProcAddress(module, "FMOD_System_Init"));
    const auto update = reinterpret_cast<Call>(GetProcAddress(module, "FMOD_System_Update"));
    const auto release = reinterpret_cast<Call>(GetProcAddress(module, "FMOD_System_Release"));
    void* system{};
    constexpr int wavWriterNRT = 5;
    if (!create || !output || !init || !update || !release || create(&system) ||
        output(system, wavWriterNRT) || init(system, 32, 0, "miss-test.wav"))
        return 3;
    const auto log = [](const char* line) { std::puts(line); };
    bool success = !grapple::PlayMiss(system, L"missing-archive", log);
    for (int i = 0; i < 2; ++i)
    {
        success = success && grapple::PlayMiss(system, argv[2], log);
        for (int tick = 0; tick < 28; ++tick)
            if (update(system))
                success = false;
    }
    release(system);
    return success && CheckMix() ? 0 : 4;
}
