#include "../src/MissAudio.h"
#include "JC2Audio.h"

#include <Windows.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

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
        if (!audible(0, 60) || audible(120, 450) || !input)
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
    constexpr float expected[]{0.11f, 0.17f};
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
        for (unsigned j = 0; j < 2; ++j)
            if (std::abs(gain - expected[j]) < 0.001f)
                found |= 1u << j;
    }
    return found == 3;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 4 || !LoadLibraryW(argv[1]))
        return 1;
    const auto module = LoadLibraryW(argv[2]);
    const auto eventModule = LoadLibraryW((std::filesystem::path(argv[2]).parent_path() / "fmod_event.dll").c_str());
    if (!module || !eventModule)
        return 2;
    struct LoadInfo { unsigned size, defaults[2], length; };
    using Load = int(WINAPI*)(void*, const void*, LoadInfo*, void**);
    using Create = int(WINAPI*)(void**);
    using Output = int(WINAPI*)(void*, int);
    using Init = int(WINAPI*)(void*, int, unsigned, void*, unsigned);
    using Call = int(WINAPI*)(void*);
    const auto create = reinterpret_cast<Create>(GetProcAddress(eventModule, "_FMOD_EventSystem_Create@4"));
    const auto output = reinterpret_cast<Output>(GetProcAddress(module, "FMOD_System_SetOutput"));
    const auto init = reinterpret_cast<Init>(GetProcAddress(eventModule, "_FMOD_EventSystem_Init@20"));
    const auto load = reinterpret_cast<Load>(GetProcAddress(eventModule, "_FMOD_EventSystem_Load@16"));
    const auto update = reinterpret_cast<Call>(GetProcAddress(module, "FMOD_System_Update"));
    const auto release = reinterpret_cast<Call>(GetProcAddress(eventModule, "_FMOD_EventSystem_Release@4"));
    void* events{};
    char path[] = "miss-test.wav";
    constexpr int wavWriterNRT = 5;
    if (!create || !output || !init || !load || !update || !release || create(&events) ||
        output(jc2::EventMixer(events), wavWriterNRT) || init(events, 32, 0, path, 0))
        return 3;

    std::ifstream archive{std::filesystem::path(argv[3]), std::ios::binary};
    LoadInfo info{sizeof(LoadInfo), {}, 19464};
    std::vector<char> projectData(info.length);
    void* project{};
    if (!archive.seekg(0x68e800).read(projectData.data(), info.length) ||
        load(events, projectData.data(), &info, &project))
        return 4;
    auto* system = jc2::EventMixer(events);
    const auto log = [](const char* line) { std::puts(line); };
    bool success = !grapple::PlayMiss(events, L"missing-archive", log);
    for (int i = 0; i < 2; ++i)
    {
        success = success && grapple::PlayMiss(events, argv[3], log);
        if (i == 0)
            success = success && CheckChannels(module, system);
        for (int tick = 0; tick < 28; ++tick)
            if (update(system))
                success = false;
    }
    release(events);
    return success && CheckMix() ? 0 : 5;
}
