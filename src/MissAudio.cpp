#include "MissAudio.h"
#include "JC2Audio.h"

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

constexpr float missGain = 0.5f;

bool ReadAt(HANDLE file, DWORD offset, void* data, DWORD size)
{
    DWORD read{};
    return SetFilePointer(file, offset, nullptr, FILE_BEGIN) == offset &&
           ReadFile(file, data, size, &read, nullptr) && read == size;
}

bool Load(const jc2::AudioV1& api, void* system, HANDLE archive, const Layer& layer, void** sound)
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
    return api.openMemory(system, data.data(), 128 + layer.bytes, false, sound) == 0 && *sound;
}

using Voices = std::array<void*, std::size(layers)>;

bool Schedule(const jc2::AudioV1& api, void* system, const Voices& sounds, Voices& channels, void (*log)(const char*))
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
            failed(api.playDry(system, sample, layers[i].gain * missGain, &channel), "dry playback") || !channel ||
            failed(api.setPosition(channel, layers[i].skipFrames, pcmFrames), "position"))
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
            delay(channels[i], end, layer.startMs + layer.lengthMs) || failed(api.setPaused(channels[i], 0), "unpause"))
            return false;
    }
    return true;
}
}

bool PlayMiss(void* system, const wchar_t* archive, void (*log)(const char*))
{
    static void* loadedSystem{};
    static Voices sounds{};
    const auto* provider = jc2::GetAudio();
    if (!system || !provider)
        return false;
    const auto& api = *provider;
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
