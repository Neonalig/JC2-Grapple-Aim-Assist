#include "../src/Plugin.cpp"
#include <string>

namespace
{
constexpr DWORD kImageSize = 0x10d2000;
}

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

bool __fastcall AvailabilityResult(void* action, void*, const void* character)
{
    if (action == character)
        TrackPlayer(availability.owner, availability.device + 1);
    return action != nullptr;
}

bool __fastcall NativeTick(void*, void*, const void*, void*, float)
{
    return false;
}

bool TestSwimLaunch()
{
    Write(Address(0x1196f34), 0, 0x86u);
    Write(Address(0x1196bbc), 0, 0x87u);
    Write(Address(0x1196c4c), 0, 0x88u);
    Write(Address(0x11965b4), 0, 0x89u);
    Write(Address(0x11969b8), 0, 0x8au);
    Write(Address(0x1196c34), 0, 0x8bu);
    BYTE device[0x220]{};
    if (SwimTarget(device, 0x88))
        return false;
    Write(device, 0x44, 3u);
    if (!SwimTarget(device, 0x86) || !SwimTarget(device, 0x87) || !SwimTarget(device, 0x88) ||
        SwimTarget(device, 0x8b) || SwimTarget(device, 0x22) || SwimTarget(device, 0))
        return false;
    Write(device, 0x128, &device[0]);
    if (SwimTarget(device, 0x88))
        return false;
    BYTE action[0x50]{}, player{};
    Availability shot{&player, device};
    shot.stockAction = action;
    shot.fired = 100;
    action[0x31] = 1;
    Write(action, 0x38, 4u);
    if (!shot.StockCue(action, &player) || shot.StockCue(action + 1, &player) || shot.StockCue(action, device))
        return false;
    action[0x33] = 1;
    if (shot.StockCue(action, &player))
        return false;
    action[0x33] = 0;
    shot.resolved = 180;
    if (shot.StockCue(action, &player))
        return false;
    shot.resolved = 0;
    Write(action, 0x38, 10u);
    if (shot.StockCue(action, &player))
        return false;
    Write(action, 0x38, 4u);
    shot.fired = 0;
    if (shot.StockCue(action, &player))
        return false;
    // A 46 m shot lost the device target during a turn, then reacquired it at 359 ms.
    return SwimCue(Swimming(0x8a), false, 15, false) == TurnCue::Wait &&
           SwimCue(Swimming(0x89), true, 240, true) == TurnCue::Wait &&
           SwimCue(Swimming(0x88), true, 359, true) == TurnCue::Native &&
           SwimCue(Swimming(0x88), true, 359, false) == TurnCue::Cancel &&
           SwimCue(Swimming(0x89), true, 450, true) == TurnCue::Cancel &&
           SwimCue(Swimming(0x88), true, 451, true) == TurnCue::Cancel &&
           SwimCue(Swimming(0x8b), true, 20, true) == TurnCue::Cancel &&
           SwimCue(Swimming(0x22), false, 20, true) == TurnCue::Native;
}

bool TestGrappleTrace()
{
    GrappleTrace trace;
    return !trace.Sample(100, 1, 0, 0, 0, 0) &&
           trace.Sample(200, 1, 0, 0, 0, 1) &&
           !trace.Sample(215, 1, 0, 0, 0, 1) &&
           trace.Sample(230, 1, 0, 0, 0, 0) &&
           trace.Sample(3200, 1, 0, 0, 0, 0) &&
           trace.Sample(3215, 1, 0, 0, 0, 2) &&
           trace.Sample(3230, 1, 0, 0x143, 0, 0) &&
           trace.Sample(3245, 1, 0, 0x143, 0, 1) &&
           !trace.Sample(3260, 2, 0, 0, 0, 0) &&
           trace.Sample(3275, 2, 2, 0, 0, 0) &&
           !trace.Sample(9275, 2, 0, 0, 0, 0);
}

bool TestFlightPath()
{
    Write(Address(0x11965c8), 0, 0x143u);
    Availability sample{};
    for (const unsigned state : {0x22u, 0x22u, 0x143u, 0x26u, 0x2bu, 0x2au})
        RecordFlightState(sample, state);
    char text[128];
    DescribeFlightPath(sample, text, sizeof(text));
    if (sample.flightSteps != 5 || std::strcmp(text, " Movement 00000022 > 00000143 > 00000026 > 0000002B (+1). "
                                                     "Rico entered S_FALL_TO_SKYDIVE after the launch.") != 0)
        return false;
    Availability launched{};
    RecordFlightState(launched, 0x143u);
    RecordFlightState(launched, 0x22u);
    DescribeFlightPath(launched, text, sizeof(text));
    return std::strcmp(text, " Movement 00000143 > 00000022.") == 0;
}

bool TestAvailability(BYTE* memory)
{
    const LaunchOrigin free{}, attached{memory, 0}, wall{memory, 1}, hanging{nullptr, 2};
    if (!free.Accepts(1) || !free.Accepts(4) || free.Accepts(5) || attached.Available() ||
        !wall.Available() || !wall.Accepts(5) || !hanging.Accepts(5) || wall.Accepts(8) ||
        wall.Accepts(9) || wall.Accepts(4) || attached.Accepts(1) || wall == hanging || free == hanging)
        return false;

    auto** slot = reinterpret_cast<void**>(Address(kCanFireSlot));
    *slot = memory;
    if (!AttachAvailability() || reinterpret_cast<void*>(nextCanFire.load()) != memory)
        return false;
    *slot = Address(kCanFire);
    if (!AttachAvailability() || !AttachAvailability() ||
        *slot != reinterpret_cast<void*>(&ObserveAvailability))
        return false;
    nextCanFire.store(reinterpret_cast<CanFire>(&AvailabilityResult));
    const auto* owner = memory + 0x800;
    const auto* device = memory + 0x1000;
    const auto* character = owner + 0xf0;
    focusEpoch = 2;
    TrackPlayer(owner, device);
    if (CheckAvailability() || !ObserveAvailability(memory, nullptr, character + 1) || CheckAvailability())
        return false;
    if (!ObserveAvailability(memory, nullptr, character) || !CanAssist(owner, device) ||
        CanAssist(owner, device + 1) || !CheckAvailability())
        return false;
    if (availability.Ready(availability.confirmed + grapple::kShotMilliseconds + 1))
        return false;
    focusEpoch = 4;
    if (CheckAvailability())
        return false;
    TrackPlayer(owner, device);
    ObserveAvailability(memory, nullptr, character);
    ObserveAvailability(memory + 0x8f0, nullptr, character);
    if (CheckAvailability() || availability.device != device + 1)
        return false;
    TrackPlayer(owner, device);
    ObserveAvailability(memory, nullptr, character);
    resetBeforeRearming = false;
    gameplayHooks = SetGameplayHooks(true);
    fireEnabled = true;
    pending = {memory, Shot{owner, device, {}, GetTickCount64(), 4}, GetTickCount64()};
    availability.lastGrapple = GetTickCount64();
    frame.owner = owner;
    hudSnagged = true;
    if (ObserveAvailability(nullptr, nullptr, character) || CheckAvailability() || !gameplayHooks ||
        CanAssist(owner, device) || !pending.action || frame.owner || hudSnagged)
        return false;
    ClearPending(pending);

    // Fire updates continue after the retained target resolves, including on stock shots.
    nextFire = reinterpret_cast<void*>(&NativeTick);
    BYTE action[0x40]{};
    action[0x31] = 1;
    Write(action, 0x38, 10u);
    const auto now = GetTickCount64();
    availability.fired = now - 750;
    availability.flightUntil = availability.fired + 1800;
    if (!ObserveAvailability(action, nullptr, character) || action[0x33] ||
        availability.HookLost(availability.fired + 250) ||
        availability.HookLost(availability.flightUntil - 1) || !availability.HookLost(availability.flightUntil))
        return false;
    availability.resolved = now - 399;
    if (availability.HookLost(now) || !availability.HookLost(now + 1))
        return false;
    availability.lastHookStep = now;
    if (availability.HookLost(now + 1))
        return false;
    availability.lastHookStep = 0;
    availability.resolved = now - 400;
    clickOnMiss = true;
    if (!ObserveAvailability(action, nullptr, character) || !action[0x33] || availability.fired ||
        availability.flightUntil || !queuedClick.exchange(0))
        return false;
    action[0x33] = 0;
    availability.fired = now - 750;
    availability.flightUntil = availability.fired + 1800;
    availability.lastHookStep = now - 250;
    if (availability.HookLost(now - 1) || !ObserveAvailability(action, nullptr, character) ||
        !action[0x33] || availability.fired)
        return false;
    action[0x33] = 0;
    availability.fired = now - 750;
    TrackPlayer(owner, device, true);
    if (availability.fired || !ObserveAvailability(action, nullptr, character) || action[0x33])
        return false;
    Write(action, 0x38, 0u);
    ObserveAvailability(nullptr, nullptr, character);
    const auto* reference = character;
    for (unsigned tick = 0; tick < 120; ++tick)
    {
        availability.lastGrapple = 0;
        UpdateFire(action, nullptr, &reference, nullptr, 0.016f);
        if (CheckAvailability() || !gameplayHooks || CanAssist(owner, device))
            return false;
    }
    nextFire = nullptr;

    // Replay a launch at 0 ms, a missing availability result at 469 ms and impact at 625 ms.
    const auto launch = GetTickCount64() - 469;
    availability.lastGrapple = launch;
    availability.flightUntil = launch + jc2::GrappleRange{}.FlightTimeout();
    if (CheckAvailability() || CanAssist(owner, device) || !gameplayHooks ||
        !availability.InProgress(launch + 625) || availability.InProgress(availability.flightUntil))
        return false;
    TrackPlayer(owner, device, true);
    if (availability.flightUntil)
        return false;

    // During a reel JC2 alternates between allowing and declining another grapple.
    for (unsigned tick = 0; tick < 120; ++tick)
    {
        availability.lastGrapple = 0;
        TrackPlayer(owner, device, true);
        const bool allowed = tick % 3 == 0;
        ObserveAvailability(allowed ? memory : nullptr, nullptr, character);
        if (CheckAvailability() != allowed || CanAssist(owner, device) != allowed ||
            !gameplayHooks || *Address(0x61d71f) != 0xe8)
            return false;
    }
    TrackPlayer(owner, device);
    if (CheckAvailability() || !gameplayHooks)
        return false;
    // An unavailable grapple must never retain aim during cooldown.
    for (const auto gap : {250u, 253u, 259u, 350u})
    {
        TrackPlayer(owner, device, true);
        ObserveAvailability(nullptr, nullptr, character);
        availability.lastGrapple -= grapple::kShotMilliseconds + gap;
        pending = {memory, Shot{owner, device, {}, GetTickCount64(), 4}, GetTickCount64()};
        if (CheckAvailability() || !gameplayHooks || CanAssist(owner, device) || pending.action ||
            *Address(0x61d71f) != 0xe8)
            return false;
        if (!ObserveAvailability(memory, nullptr, character) || !CheckAvailability() || !gameplayHooks)
            return false;
    }
    // Availability alone can drop for several seconds during live movement.
    // The HUD transition below handles suspension when a beacon takes control.
    for (const auto elapsed : {501u, 2125u})
    {
        availability.lastGrapple = GetTickCount64() - elapsed;
        if (ObserveAvailability(nullptr, nullptr, character) || CheckAvailability() || !gameplayHooks ||
            !fireEnabled || CanAssist(owner, device) || *Address(0x61d71f) != 0xe8)
            return false;
        if (!ObserveAvailability(memory, nullptr, character) || !CheckAvailability())
            return false;
    }
    TrackPlayer(owner, device, true);
    ObserveAvailability(nullptr, nullptr, character);
    availability.lastGrapple -= grapple::kShotMilliseconds + 200;
    if (CheckAvailability() || !gameplayHooks)
        return false;
    const jc2::GameplayState leavingHud{4, 2, 0, false, true};
    return !CheckGameplay(leavingHud) && !gameplayHooks && !fireEnabled &&
           !availability.lastGrapple && *Address(0x61d71f) == 0x8b;
}

void __fastcall StockAir(void*, void*, void*, BYTE*, Point* output)
{
    *output = {0, 4, -5};
}

bool TestStepPhysics()
{
    for (auto& air : airSlots)
        Write(Address(air.slot), 0, Address(air.native));
    // Another mod's callback in a slot is chained like the stock one.
    Write(Address(airSlots[2].slot), 0, image);
    if (!AttachStepPhysics() || !AttachStepPhysics() ||
        reinterpret_cast<BYTE*>(airSlots[2].next.load()) != image ||
        reinterpret_cast<BYTE*>(airSlots[0].next.load()) != Address(airSlots[0].native))
        return false;
    std::array<BYTE, 0xb0> input{};
    Write(input.data(), 0x88, 1.0f / 60);
    Point output{};
    focusEpoch.store(2);
    step = {image, image + 1, {}, GetTickCount64(), 2};
    for (auto& air : airSlots)
    {
        air.next.store(reinterpret_cast<AirUpdate>(&StockAir));
        const auto update = Read<AirUpdate>(Address(air.slot));
        PublishStep({0, 1, 5}, GetTickCount64());
        update(image, image, input.data(), &output);
        if (output.z != -5)
            return false;
        update(image, image + 1, input.data(), &output);
        if (output.z != 5 || output.y != 1)
            return false;
        PublishStep({0, 1, 5}, GetTickCount64() - 150);
        update(image, image + 1, input.data(), &output);
        if (output.z != -5)
            return false;
    }
    StopStep();
    return true;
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
        HookTiming timing;
        Patch patches[]{{kPreferredBase + 16, memory + 128, 0xe8, {0x8b, 0x86, 0x34, 0x0a, 0, 0}, 6}};
        const auto original = patches[0].expected;
        const auto replacement = jc2::Replacement(image, patches[0]);
        std::memcpy(memory + 16, original.data(), original.size());
        passed = TestStepPhysics() && WriteGameplayPatches(patches, true, timing) && std::memcmp(memory + 16, replacement.data(), replacement.size()) == 0 &&
                 WriteGameplayPatches(patches, false, timing) && std::memcmp(memory + 16, original.data(), original.size()) == 0;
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
        auto* hud = memory + 0x200;
        auto* input = memory + 0x400;
        auto* clock = memory + 0x600;
        Write(memory, 0xD8FC20, hud);
        Write(memory, 0xD96074, input);
        Write(memory, 0xD8FD24, clock);
        Write(hud, 0x1A4, 4u);
        Write(hud, 0x1A0, 15u);
        Write(clock, 0x18, 0.016f);
        passed = passed && jc2::ReadGameplayState(image).Active();
        gameplayThread = GetCurrentThreadId();
        gameplayWindow = reinterpret_cast<HWND>(memory);
        for (unsigned scenario = 0; scenario < 4; ++scenario)
        {
            resetBeforeRearming = false;
            gameplayHooks = SetGameplayHooks(true);
            fireEnabled = true;
            queuedClick = 42;
            hudSnagged = true;
            Write(clock, 0x18, 0.0f);
            passed = passed && !CheckGameplay(jc2::ReadGameplayState(image)) && gameplayHooks;
            Write(clock, 0x18, 0.016f);
            Write(hud, 0x1A0, scenario == 0 ? 2u : 15u);
            Write(hud, 0x1A4, scenario == 1 ? 2u : 4u);
            Write(input, 0x164, scenario == 2 ? 3u : 0u);
            clock[8] = scenario == 3;
            passed = passed && WatchGameplayWindow(nullptr) && !gameplayHooks &&
                     !fireEnabled && !queuedClick && !hudSnagged && *Address(0x61d71f) == 0x8b;
            Write(hud, 0x1A0, 15u);
            Write(hud, 0x1A4, 4u);
            Write(input, 0x164, 0u);
            clock[8] = 0;
            passed = passed && CheckGameplay(jc2::ReadGameplayState(image));
        }
        focusEpoch = 2;
        gameplayHooks = SetGameplayHooks(true);
        MSG transition{reinterpret_cast<HWND>(hud), WM_NCDESTROY};
        passed = passed && WatchGameplayWindow(&transition) && gameplayWindow && gameplayHooks;
        transition.hwnd = gameplayWindow;
        transition.message = WM_KEYDOWN;
        passed = passed && WatchGameplayWindow(&transition) && gameplayHooks && focusEpoch == 2;
        transition.message = WM_DISPLAYCHANGE;
        passed = passed && WatchGameplayWindow(&transition) && !gameplayHooks && focusEpoch == 3 &&
                 *Address(0x61d71f) == 0x8b;
        transition.message = WM_NCDESTROY;
        passed = passed && WatchGameplayWindow(&transition) && !gameplayWindow && WatchGameplayWindow(nullptr);
        gameplayThread = 0;
        gameplayHooks = SetGameplayHooks(true);
        resetBeforeRearming = true;
        rearmAfter = 0;
        passed = passed && gameplayHooks && !CheckGameplay(jc2::ReadGameplayState(image)) && !gameplayHooks;
        gameplayHooks = SetGameplayHooks(true);
        passed = passed && gameplayHooks && PauseAssist() && heldByScheduler && !gameplayHooks &&
                 !fireEnabled && ResumeAssist() && !heldByScheduler && !gameplayHooks;
        passed = passed && TestSwimLaunch() && TestGrappleTrace() && TestAvailability(memory) && TestFlightPath();
        auto** start = reinterpret_cast<void**>(Address(kFireStartSlot));
        auto** tick = reinterpret_cast<void**>(Address(kFireUpdateSlot));
        *start = Address(kFireStart);
        *tick = memory;
        passed = passed && AttachFireCallbacks() && nextFire == memory &&
                 *start == reinterpret_cast<void*>(&StartFire);
        nextFire = nullptr;
        *start = Address(kFireStart);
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

int ProfileHooks(unsigned workers)
{
    image = static_cast<BYTE*>(VirtualAlloc(nullptr, kImageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!event || !image)
        return 1;
    for (const auto& patch : GameplayPatches())
        std::memcpy(Address(patch.va), patch.expected.data(), patch.size);
    std::vector<HANDLE> threads;
    for (unsigned i = 0; i < workers; ++i)
    {
        auto thread = CreateThread(nullptr, 0, WaitForPatchTest, event, 0, nullptr);
        if (!thread)
            return 1;
        threads.push_back(thread);
    }
    std::puts("threads,install,total,snapshot,enumerate,pause,contexts,write,resume");
    for (int i = 0; i < 40; ++i)
    {
        HookTiming timing;
        const bool enable = i % 2 == 0;
        const auto start = HookTiming::Clock::now();
        if (!SetGameplayHooks(enable, &timing) || timing.threads < workers)
            return 2;
        const std::chrono::duration<double, std::milli> total = HookTiming::Clock::now() - start;
        std::printf("%zu,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", timing.threads, enable, total.count(),
                    timing.snapshot, timing.enumerate, timing.pause, timing.contexts, timing.write, timing.resume);
    }
    SetEvent(event);
    for (const auto thread : threads)
    {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
    CloseHandle(event);
    VirtualFree(image, 0, MEM_RELEASE);
    return 0;
}

int main(int argc, char** argv)
{
    for (float distance : {93.7f, 107.f, 114.f, 120.f})
    {
        const float squared = distance * distance;
        if (CheckWireLength(squared, 8100, 80, 120) != 8100 ||
            CheckWireLength(squared, 8100, 80, 80) != squared ||
            CheckWireLength(squared, 400, 80, 120) != squared)
            return 30;
    }
    if (CheckWireLength(14641, 8100, 80, 120) != 14641 || CheckWireLength(100, 8100, 80, 120) != 100)
        return 31;
    if (argc == 3 && std::strcmp(argv[1], "--profile") == 0)
        return ProfileHooks(std::stoul(argv[2]));
    if (argc == 2)
    {
        HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return 32;
        HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE, 0, 0, nullptr);
        CloseHandle(file);
        if (!mapping)
            return 33;
        image = static_cast<BYTE*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
        CloseHandle(mapping);
        if (!image)
            return 34;
        bool matches = true;
        for (const auto& patch : GameplayPatches())
            if (std::memcmp(Address(patch.va), patch.expected.data(), patch.size))
            {
                std::printf("Unexpected code at %08lX\n", patch.va);
                matches = false;
            }
        UnmapViewOfFile(image);
        image = nullptr;
        if (!matches)
            return 35;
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

    DWORD zero = 1;
    __asm {
        mov esi, stockAim
        call UpperBodyPoint
        pop zero
        mov result, esi
    }
    if (zero || result != alternateAim + kAimPoint)
        return 11;
    shotAim = nullptr;
    __asm {
        mov esi, stockAim
        call UpperBodyPoint
        pop zero
        mov result, esi
    }
    if (zero || result != stockAim + kAimPoint)
        return 12;

    std::array<BYTE, 0x240> grapple{}, settings{}, live{}, actions{};
    Write(owner.data(), 0x484, actions.data());
    Write(actions.data(), 0x54, grapple.data());
    Write(grapple.data(), 0x224, settings.data());
    Write(grapple.data(), 0xe0, live.data());
    Write(settings.data(), 0x18c, 75.0f);
    Write(live.data(), 0xa0, 75.0f);
    rangeMultiplier = 5;
    ApplyRange(ownerAddress);
    ApplyRange(ownerAddress);
    if (Read<float>(live.data(), 0xa0) != 375.0f ||
        jc2::PlayerGrappleRange(ownerAddress).FlightTimeout() != 6000 ||
        jc2::PlayerGrappleRange(nullptr).FlightTimeout() != 1200)
        return 13;
    Write(live.data(), 0xa0, 475.0f);
    ApplyRange(ownerAddress);
    if (Read<float>(live.data(), 0xa0) != 475.0f)
        return 14;
    Write(live.data(), 0xa0, 375.0f);
    rangeMultiplier = 2;
    ApplyRange(ownerAddress);
    if (Read<float>(live.data(), 0xa0) != 150.0f)
        return 15;
    rangeMultiplier = 1;
    ApplyRange(ownerAddress);
    if (Read<float>(live.data(), 0xa0) != 75.0f)
        return 16;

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
