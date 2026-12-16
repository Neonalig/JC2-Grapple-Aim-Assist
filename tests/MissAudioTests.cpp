#include "../src/MissAudio.h"
#include "JC2Audio.h"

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

bool CheckChannels(HMODULE module, void* system)
{
    using Channel = int(WINAPI*)(void*, int, void**);
    using Reverb = int(WINAPI*)(void*, int*);
    using Volume = int(WINAPI*)(void*, float*);
    const auto channel = reinterpret_cast<Channel>(GetProcAddress(module, "FMOD_System_GetChannel"));
    const auto reverb = reinterpret_cast<Reverb>(GetProcAddress(module, "FMOD_Channel_GetReverbProperties"));
    const auto volume = reinterpret_cast<Volume>(GetProcAddress(module, "FMOD_Channel_GetVolume"));
    if (!channel || !reverb || !volume)
        return false;
    constexpr float expected[]{0.285f, 0.145f, 0.245f};
    unsigned found{};
    for (int i = 0; i < 32; ++i)
    {
        void* voice{};
        int properties[19]{};
        float gain{};
        if (channel(system, i, &voice) || !voice)
            continue;
        if (reverb(voice, properties) || volume(voice, &gain))
            continue;
        std::printf("Layer %d room %d gain %.3f\n", i, properties[2], gain);
        if (properties[2] != -10000)
            return false;
        for (unsigned j = 0; j < 3; ++j)
            if (std::abs(gain - expected[j]) < 0.001f)
                found |= 1u << j;
    }
    return found == 7;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 4 || !LoadLibraryW(argv[1]))
        return 1;
    const auto module = LoadLibraryW(argv[2]);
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
        success = success && grapple::PlayMiss(system, argv[3], log);
        if (i == 0)
            success = success && CheckChannels(module, system);
        for (int tick = 0; tick < 28; ++tick)
            if (update(system))
                success = false;
    }
    release(system);
    return success && CheckMix() ? 0 : 4;
}
