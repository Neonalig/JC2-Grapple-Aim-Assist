#include "MissAudio.h"

#include <Windows.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace grapple
{
namespace
{
struct Layer
{
    const char* name;
    DWORD bank, header, offset, bytes;
    unsigned skipFrames, startMs, lengthMs;
    float gain;
};

// Stock FSB4 entries in weapons_common and parachute. Skip the encoder lead-in.
constexpr Layer layers[]{
    {"Dry_Fire.wav", 0x35df800, 9632, 1290336, 1824, 2736, 0, 130, 0.57f},
    {"grappling_detatch_01.wav", 0x4b0c000, 2688, 491968, 3968, 1045, 18, 205, 0.29f},
    {"Klick_04.wav", 0x35df800, 3516, 453504, 4192, 1094, 146, 115, 0.49f},
};

struct SoundInfo
{
    unsigned size = sizeof(SoundInfo);
    unsigned length{};
    unsigned options[25]{};
};
static_assert(sizeof(SoundInfo) == 108);

struct Api
{
    int (WINAPI* create)(void*, const char*, unsigned, SoundInfo*, void**);
    int (WINAPI* subSound)(void*, int, void**);
    int (WINAPI* release)(void*);
    int (WINAPI* play)(void*, int, void*, int, void**);
    int (WINAPI* clock)(void*, unsigned*, unsigned*);
    int (WINAPI* format)(void*, int*, int*, int*, int*, int*, int*);
    int (WINAPI* volume)(void*, float);
    int (WINAPI* position)(void*, unsigned, unsigned);
    int (WINAPI* delay)(void*, unsigned, unsigned, unsigned);
    int (WINAPI* pause)(void*, int);
    int (WINAPI* stop)(void*);

    bool Ready() const
    {
        return create && subSound && release && play && clock && format && volume && position && delay && pause && stop;
    }
};

Api Resolve()
{
    const auto module = GetModuleHandleW(L"fmodex.dll");
    if (!module)
        return {};
    return {
        reinterpret_cast<decltype(Api::create)>(GetProcAddress(module, "FMOD_System_CreateSound")),
        reinterpret_cast<decltype(Api::subSound)>(GetProcAddress(module, "FMOD_Sound_GetSubSound")),
        reinterpret_cast<decltype(Api::release)>(GetProcAddress(module, "FMOD_Sound_Release")),
        reinterpret_cast<decltype(Api::play)>(GetProcAddress(module, "FMOD_System_PlaySound")),
        reinterpret_cast<decltype(Api::clock)>(GetProcAddress(module, "FMOD_System_GetDSPClock")),
        reinterpret_cast<decltype(Api::format)>(GetProcAddress(module, "FMOD_System_GetSoftwareFormat")),
        reinterpret_cast<decltype(Api::volume)>(GetProcAddress(module, "FMOD_Channel_SetVolume")),
        reinterpret_cast<decltype(Api::position)>(GetProcAddress(module, "FMOD_Channel_SetPosition")),
        reinterpret_cast<decltype(Api::delay)>(GetProcAddress(module, "FMOD_Channel_SetDelay")),
        reinterpret_cast<decltype(Api::pause)>(GetProcAddress(module, "FMOD_Channel_SetPaused")),
        reinterpret_cast<decltype(Api::stop)>(GetProcAddress(module, "FMOD_Channel_Stop")),
    };
}

bool ReadAt(HANDLE file, DWORD offset, void* data, DWORD size)
{
    DWORD read{};
    return SetFilePointer(file, offset, nullptr, FILE_BEGIN) == offset &&
           ReadFile(file, data, size, &read, nullptr) && read == size;
}

bool Load(const Api& api, void* system, HANDLE archive, const Layer& layer, void** sound)
{
    // Give FMOD a single-entry bank so it doesn't decompress every effect in both banks.
    std::array<char, 128 + 4192> data{};
    if (layer.bytes > data.size() - 128 || !ReadAt(archive, layer.bank, data.data(), 48) ||
        std::memcmp(data.data(), "FSB4", 4) ||
        !ReadAt(archive, layer.bank + layer.header, data.data() + 48, 80) ||
        std::memcmp(data.data() + 48, "\x50\0", 2) ||
        std::strncmp(data.data() + 50, layer.name, 30) ||
        std::memcmp(data.data() + 84, &layer.bytes, 4) ||
        !ReadAt(archive, layer.bank + layer.offset, data.data() + 128, layer.bytes))
        return false;
    const DWORD sizes[]{1, 80, layer.bytes};
    std::memcpy(data.data() + 4, sizes, sizeof(sizes));
    SoundInfo info;
    info.length = 128 + layer.bytes;
    constexpr unsigned memorySoftware2D = 0x800 | 0x40 | 0x08 | 0x01;
    return api.create(system, data.data(), memorySoftware2D, &info, sound) == 0 && *sound;
}

using Voices = std::array<void*, std::size(layers)>;

bool Schedule(const Api& api, void* system, const Voices& sounds, Voices& channels, void (*log)(const char*))
{
    const auto failed = [&](int result, const char* operation) {
        if (!result)
            return false;
        char message[128];
        std::snprintf(message, sizeof(message), "FMOD %s failed with error %d.", operation, result);
        log(message);
        return true;
    };
    int rate{};
    if (failed(api.format(system, &rate, nullptr, nullptr, nullptr, nullptr, nullptr), "format") || rate <= 0)
        return false;
    constexpr unsigned pcmFrames = 2;
    for (size_t i = 0; i < channels.size(); ++i)
    {
        auto& channel = channels[i];
        void* sample{};
        if (failed(api.subSound(sounds[i], 0, &sample), "subsound") || !sample ||
            failed(api.play(system, -1, sample, 1, &channel), "play") || !channel ||
            failed(api.volume(channel, layers[i].gain), "volume") ||
            failed(api.position(channel, layers[i].skipFrames, pcmFrames), "position"))
            return false;
    }
    unsigned hi{}, lo{};
    if (failed(api.clock(system, &hi, &lo), "clock"))
        return false;
    const auto clock = (std::uint64_t{hi} << 32) | lo;
    const auto delay = [&](void* channel, unsigned type, unsigned ms) {
        const auto tick = clock + (std::uint64_t(ms) * rate + 500) / 1000;
        return failed(api.delay(channel, type, static_cast<unsigned>(tick >> 32), static_cast<unsigned>(tick)), "delay");
    };
    constexpr unsigned start = 1, end = 2;
    for (size_t i = 0; i < channels.size(); ++i)
    {
        const auto& layer = layers[i];
        if ((layer.startMs && delay(channels[i], start, layer.startMs)) ||
            delay(channels[i], end, layer.startMs + layer.lengthMs) || failed(api.pause(channels[i], 0), "unpause"))
            return false;
    }
    return true;
}
}

bool PlayMiss(void* system, const wchar_t* archive, void (*log)(const char*))
{
    static void* loadedSystem{};
    static Voices sounds{};
    const auto api = Resolve();
    if (!system || !api.Ready())
        return false;
    if (system != loadedSystem)
    {
        const HANDLE file = CreateFileW(archive, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        Voices loaded{};
        for (size_t i = 0; i < loaded.size(); ++i)
        {
            if (!Load(api, system, file, layers[i], &loaded[i]))
            {
                CloseHandle(file);
                for (auto* sound : loaded)
                    if (sound)
                        api.release(sound);
                char message[128];
                std::snprintf(message, sizeof(message), "Could not load %s from pc0.arc.", layers[i].name);
                log(message);
                return false;
            }
        }
        CloseHandle(file);
        // FMOD releases its samples with the system. Never touch handles from a previous system.
        sounds = loaded;
        loadedSystem = system;
        log("Loaded all three missed grapple effects from JC2.");
    }
    Voices channels{};
    if (Schedule(api, system, sounds, channels, log))
        return true;
    for (auto* channel : channels)
        if (channel)
            api.stop(channel);
    return false;
}
}
