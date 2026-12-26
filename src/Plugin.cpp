#include "JC2Settings.h"
#include "Aim.h"
#include "MissAudio.h"
#include "JC2Audio.h"
#include "JC2Grapple.h"
#include "JC2Gameplay.h"
#include "JC2Workers.h"
#include "JC2Startup.h"
#include "JC2Logging.h"
#include "JC2Callbacks.h"

#include <Windows.h>
#include "JC2GameplayPatches.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <limits>
#include <vector>

namespace
{
using grapple::Contact;
using grapple::Point;
using grapple::Ray;
using grapple::Transform;

constexpr DWORD kPreferredBase = 0x400000;
constexpr DWORD kAimUpdate = 0x7036d0;
constexpr DWORD kPlayerAimSlot = 0xe4cd68;
constexpr DWORD kPlayerAim = 0x5df870;
constexpr DWORD kCastRay = 0x9a9a50;
constexpr DWORD kGrappleReticle = 0x764c90;
constexpr DWORD kCanFire = 0x660720;
constexpr DWORD kCanFireSlot = 0xec3ae4;
constexpr DWORD kFireStart = 0x79dcb0;
constexpr DWORD kFireUpdate = 0x61d6b0;
constexpr DWORD kPlayerManager = 0x118fb24;
constexpr DWORD kCamera = 0x11900f8;
constexpr DWORD kGrappleDevice = 0xeba968;
constexpr DWORD kAimPoint = 0x44;
constexpr DWORD kAimColor = 0xa8;
constexpr DWORD kCharacterAim = 0xa34;
constexpr DWORD kFireStartSlot = 0xec3aec;
constexpr DWORD kFireUpdateSlot = 0xec3af0;
constexpr DWORD kGrapplingHook = 0xeba84c;
constexpr DWORD kHookCollision = 0x6e4146;
/// <remarks>The grapple action finish sets the hook range back to the stock range through this call.</remarks>
constexpr DWORD kFinishRange = 0x5fc077;
constexpr DWORD kSetHookRange = 0x7530f0;

struct RayHit
{
    const void* object{};
    Point normal{};
    float fraction{1.0f};
    std::array<std::uint32_t, 7> details{};
};
static_assert(offsetof(RayHit, fraction) == 0x10);

using Sensor = std::array<BYTE, 0x70>;

enum class TargetKind : unsigned { Geometry, Objects, Vehicles };

struct TargetLink
{
    const BYTE* object{};
    const void* control{};

    bool operator==(const TargetLink& other) const { return object == other.object && control == other.control; }
};

struct WeakTarget
{
    TargetLink link{};

    WeakTarget() = default;
    explicit WeakTarget(const TargetLink& other) { Assign(other); }
    WeakTarget(const WeakTarget& other) { Assign(other.link); }
    ~WeakTarget() { Assign({}); }
    WeakTarget& operator=(const WeakTarget& other)
    {
        Assign(other.link);
        return *this;
    }

    void Assign(const TargetLink& other);
};

struct Anchor
{
    Contact contact{};
    WeakTarget target;
    TargetKind kind{};
    unsigned mode{};
    unsigned color{};
    bool physicsBody{};
};

struct PhysicsAnchor
{
    WeakTarget body;
    WeakTarget linked;
    Contact local{};
    unsigned shape{~0u};
};

struct HudTarget
{
    struct ScreenPoint { float x, y; } screen{};
    unsigned color{};
    bool visible{};
    ULONGLONG time{};
    DWORD focus{};
};

struct LaunchOrigin
{
    const void* wire{};
    unsigned grip{};

    bool Available() const { return grip || !wire; }
    bool Accepts(unsigned mode) const { return grip ? mode == 5 : !wire && (mode == 1 || mode == 4); }
    bool operator==(const LaunchOrigin& other) const { return wire == other.wire && grip == other.grip; }
};

struct Shot
{
    const BYTE* owner{};
    const void* device{};
    Anchor anchor{};
    ULONGLONG time{};
    DWORD focus{};
    HudTarget hud{};
    PhysicsAnchor physics{};
    LaunchOrigin origin{};
    const char* reason{};
    float distance{-1.0f};
};

struct AimRay
{
    void* world{};
    Ray ray{};
    float start{}, limit{}, reach{};
    int mask{}, mode{};
    unsigned group{};
};

struct ExtendedHit
{
    Contact contact{};
    WeakTarget target;
    float fraction{};
    bool found{};
};

struct AimFrame
{
    const BYTE* owner{};
    const BYTE* sensor{};
    Anchor retained{};
    LaunchOrigin origin{};
    AimRay missedRay{};
    ExtendedHit extended;
    bool probing{};
    bool snapped{};
    float fov{};
    float speedSquared{};
    Point velocity{};
    grapple::LookMotion look{};
    ULONGLONG updatedAt{};
    DWORD focus{};
};

struct PendingShot
{
    const void* action{};
    Shot target{};
    ULONGLONG started{};
};

/// The retained shot whose hook is steered onto its point while in flight.
struct Homing
{
    Shot shot{};
    const void* hook{};
    ULONGLONG until{};
    float range{};
    float closest{-1.0f};
    bool steer{true};
};

BYTE* image;
void* nextFireStart;
void* nextFire;
using PlayerAim = void(__thiscall*)(void*);
std::atomic<PlayerAim> nextPlayerAim{};
std::atomic<DWORD> focusEpoch{1};
std::atomic<bool> hudSnagged{};
std::atomic<DWORD> gameplayThread{};
std::atomic<bool> fireEnabled{};
jc2::logging::Live pluginLog;
jc2::LiveSettings liveSettings{"jc2.grapple-aim-assist"};
std::atomic<bool> clickOnMiss{true};
std::atomic<bool> stepOver{true};
wchar_t audioArchive[MAX_PATH];
std::atomic<std::uint64_t> queuedClick{};
std::atomic<float> rangeMultiplier{1.5f};
/// <remarks>Maximum gap between collision steps after launch, in milliseconds.</remarks>
constexpr ULONGLONG kLostHookMs = 250;
constexpr ULONGLONG kFirstStepMs = 400;
std::atomic<float> generalScale{1.0f};
std::atomic<float> flickScale{1.0f};
std::array<std::atomic<bool>, 3> allowedTargets{{{true}, {true}, {true}}};
LONG initialized;
SRWLOCK shotLock = SRWLOCK_INIT;
Shot published;
Point riderVelocity;
PendingShot pending;
Homing homing;
std::atomic<bool> homingArmed{};
thread_local AimFrame frame;
thread_local const BYTE* reticleSensor;
thread_local const BYTE* shotOwner;
thread_local const void* shotDevice;
thread_local BYTE* shotAim;
thread_local const Shot* shotTarget;
thread_local const BYTE* resolverSensor;
thread_local bool shotResolved;
thread_local bool reticleRead;

BYTE* Address(DWORD va)
{
    return image + (va - kPreferredBase);
}

template<class T>
T Read(const void* object, unsigned offset = 0)
{
    T value;
    std::memcpy(&value, static_cast<const BYTE*>(object) + offset, sizeof(value));
    return value;
}

template<class T>
void Write(void* object, unsigned offset, const T& value)
{
    std::memcpy(static_cast<BYTE*>(object) + offset, &value, sizeof(value));
}

void AssignWeak(TargetLink* destination, const TargetLink& source)
{
    using Assign = void*(__thiscall*)(TargetLink*, const TargetLink*);
    reinterpret_cast<Assign>(Address(0x84f690))(destination, &source);
}

void WeakTarget::Assign(const TargetLink& other)
{
    if (link == other)
        return;
    AssignWeak(&link, other);
}

struct LiveTarget
{
    TargetLink strong{};

    explicit LiveTarget(const WeakTarget& target)
    {
        if (target.link.control)
        {
            using Lock = TargetLink*(__thiscall*)(const TargetLink*, TargetLink*);
            reinterpret_cast<Lock>(Address(0x6d4a10))(&target.link, &strong);
        }
    }
    ~LiveTarget()
    {
        if (strong.control)
        {
            using Release = void(__thiscall*)(TargetLink*);
            reinterpret_cast<Release>(Address(0x555bb0))(&strong);
        }
    }
    LiveTarget(const LiveTarget&) = delete;
    LiveTarget& operator=(const LiveTarget&) = delete;

    bool ReadTransform(Transform& transform) const
    {
        if (!strong.object)
            return false;
        using GetTransform = void(__thiscall*)(const BYTE*, Transform*);
        const auto* vtable = Read<const BYTE*>(strong.object);
        Read<GetTransform>(vtable, 0x48)(strong.object, &transform);
        return transform.Valid();
    }

    bool IsType(DWORD lookup) const
    {
        using TypeName = const void*(__cdecl*)();
        using IsType = bool(__thiscall*)(const BYTE*, const void*);
        const auto* vtable = Read<const BYTE*>(strong.object);
        return Read<IsType>(vtable, 8)(strong.object, reinterpret_cast<TypeName>(Address(lookup))());
    }
};

bool WorldContact(const Anchor& anchor, Contact& contact)
{
    contact = anchor.contact;
    if (anchor.kind == TargetKind::Geometry)
        return true;
    const LiveTarget live(anchor.target);
    Transform transform{};
    if (!live.ReadTransform(transform))
        return false;
    contact = transform.World(anchor.contact);
    return true;
}

const TargetLink* StockTarget(const BYTE* sensor)
{
    const auto* selected = Read<const TargetLink*>(sensor, 0x3c);
    return selected ? selected : Read<const void*>(sensor, 0x50)
        ? reinterpret_cast<const TargetLink*>(sensor + 0x54) : nullptr;
}

const TargetLink* RayTarget(const RayHit& hit)
{
    if (!hit.object)
        return nullptr;
    using GetTarget = const TargetLink*(__thiscall*)(const BYTE*);
    const auto* physics = static_cast<const BYTE*>(hit.object) + 4;
    const auto* vtable = Read<const BYTE*>(physics);
    return Read<GetTarget>(vtable, 0x30)(physics);
}

struct SensorTarget
{
    TargetLink link;
    DWORD reserved{};
    const Point* point;
};
static_assert(offsetof(SensorTarget, point) == 0x0c);

bool Logging()
{
    return pluginLog.Enabled();
}

void Log(const char* message)
{
    if (Logging())
    {
        const jc2::HandlerScope handler("GrappleAimAssist::Log");
        pluginLog.Write(message);
    }
}

const BYTE* LocalPlayer()
{
    const auto* manager = Read<const BYTE*>(Address(kPlayerManager));
    const auto* entry = manager ? Read<const BYTE*>(manager, 0x3570) : nullptr;
    const auto* owner = entry ? Read<const BYTE*>(entry, 0x48) : nullptr;
    return owner && Read<const BYTE*>(owner) == Address(0xeb881c) && Read<float>(owner, 0xe8) > 0
        ? owner : nullptr;
}

const BYTE* PlayerDevice(const BYTE* owner)
{
    if (!owner)
        return nullptr;
    const auto* actions = Read<const BYTE*>(owner, 0x484);
    const auto* device = actions ? Read<const BYTE*>(actions, 0xd0) : nullptr;
    return device && Read<const BYTE*>(device) == Address(kGrappleDevice) &&
           Read<const BYTE*>(device, 0x1f4) == owner ? device : nullptr;
}

unsigned MovementState(const BYTE* owner)
{

    using Movement = const unsigned*(__thiscall*)(const void*, unsigned);
    return *reinterpret_cast<Movement>(Address(0x7f5240))(owner, 0);
}

LaunchOrigin Origin(const BYTE* owner, const void* device)
{
    // JC2 selects mode 5 before checking for an existing wire in both grip states.
    const auto state = MovementState(owner);
    const bool gripping = state == Read<unsigned>(Address(0x11970bc)) ||
                          state == Read<unsigned>(Address(0x1196e08));
    return {Read<const void*>(device, 0x128), gripping ? state : 0};
}

struct Availability
{
    const BYTE* owner{};
    const BYTE* device{};
    ULONGLONG confirmed{};
    DWORD focus{};
    bool allowed{};
    ULONGLONG lastGrapple{}, flightUntil{};
    ULONGLONG launchTick{}, wireTick{};
    unsigned mode{}, active{}, cancelled{};
    /// <remarks>Tick of the last first shot, cleared once its wire forms or the shot is released.</remarks>
    ULONGLONG fired{}, resolved{}, lastHookStep{};
    const void* stockAction{};
    bool turning{};
    std::array<unsigned, 4> flightPath{};
    unsigned flightSteps{};

    bool StockCue(const void* action, const BYTE* player) const
    {
        return action && stockAction == action && owner == player && fired && !resolved && !lastHookStep &&
               Read<unsigned>(action, 0x38) == 4 && Read<BYTE>(action, 0x31) && !Read<BYTE>(action, 0x33);
    }

    bool HookLost(ULONGLONG now) const
    {
        if (!fired)
            return false;
        if (lastHookStep)
            return now >= lastHookStep + kLostHookMs;
        // Start the first-step deadline at the native launch cue, after the animation delay.
        return now >= flightUntil || (resolved && now >= resolved + kFirstStepMs);
    }

    // Firing, impact and reeling span different jobs. Keep the hooks resident
    // between them without granting permission to assist another shot.
    bool InProgress(ULONGLONG now) const
    {
        return focus == focusEpoch.load() && (now < flightUntil ||
               (lastGrapple && grapple::Fresh(now, lastGrapple, grapple::kShotMilliseconds)));
    }

    // A beacon can disable grappling before the HUD changes. Only a recent shot needs a grace period.
    bool Recovering(ULONGLONG now) const
    {
        constexpr ULONGLONG recovery = 400;
        return focus == focusEpoch.load() && lastGrapple &&
               (grapple::Fresh(now, lastGrapple, grapple::kShotMilliseconds + recovery) ||
                (flightUntil && grapple::Fresh(now, flightUntil, recovery)));
    }

    bool Ready(ULONGLONG now) const
    {
        return owner && device && allowed && !(focus & 1) && focus == focusEpoch.load() &&
               grapple::Fresh(now, confirmed, grapple::kShotMilliseconds);
    }
};

Availability availability;
std::atomic<unsigned> playerGeneration{};
using CanFire = bool(__thiscall*)(void*, const void*);
std::atomic<CanFire> nextCanFire{};

/// <summary>Records a movement state Rico passes through while a first grapple shot is in flight.</summary>
/// <remarks>Keeps the first four distinct states. flightSteps counts every change.</remarks>
void RecordFlightState(Availability& sample, unsigned movement)
{
    if (sample.flightSteps && sample.flightPath[(std::min)(sample.flightSteps, 4u) - 1] == movement)
        return;
    if (sample.flightSteps < sample.flightPath.size())
        sample.flightPath[sample.flightSteps] = movement;
    ++sample.flightSteps;
}

/// <summary>Writes the movement states of a lost shot and names a state change known to drop the hook.</summary>
void DescribeFlightPath(const Availability& sample, char* text, size_t size)
{
    int used = std::snprintf(text, size, " Movement");
    bool skydiveEntry = false;
    const auto fallToSkydive = Read<unsigned>(Address(0x11965c8));
    for (unsigned i = 0; i < (std::min)(sample.flightSteps, 4u) && used > 0 && size_t(used) < size; ++i)
    {
        used += std::snprintf(text + used, size - used, "%s%08X", i ? " > " : " ", sample.flightPath[i]);
        skydiveEntry |= i && sample.flightPath[i] == fallToSkydive;
    }
    if (used > 0 && size_t(used) < size && sample.flightSteps > 4)
        used += std::snprintf(text + used, size - used, " (+%u)", sample.flightSteps - 4);
    if (used > 0 && size_t(used) < size)
        std::snprintf(text + used, size - used, skydiveEntry ?
                      ". Rico entered S_FALL_TO_SKYDIVE after the launch." : ".");
}

void TrackPlayer(const BYTE* owner, const BYTE* device, bool activeWire = false, unsigned movement = 0)
{
    const char* event = nullptr;
    char path[96]{};
    ULONGLONG elapsed{};
    AcquireSRWLockExclusive(&shotLock);
    const auto now = GetTickCount64();
    const auto focus = focusEpoch.load();
    if (owner != availability.owner || device != availability.device || focus != availability.focus)
    {
        availability = {owner, device, 0, focus, false};
        ++playerGeneration;
    }
    if (availability.launchTick && movement)
        RecordFlightState(availability, movement);
    if (Logging() && availability.launchTick && (activeWire || now >= availability.flightUntil))
    {
        event = activeWire ? "First wire observed" : "No wire observed before flight timeout";
        if (!activeWire)
            DescribeFlightPath(availability, path, sizeof(path));
        elapsed = now - availability.launchTick;
        availability.launchTick = 0;
        availability.wireTick = activeWire ? now : 0;
    }
    else if (!activeWire && availability.wireTick)
    {
        event = "Wire disappeared";
        elapsed = now - availability.wireTick;
        availability.wireTick = 0;
    }
    if (activeWire && owner && device)
    {
        availability.flightUntil = 0;
        availability.fired = 0;
        availability.lastGrapple = now;
    }
    ReleaseSRWLockExclusive(&shotLock);
    if (event)
    {
        char message[224];
        std::snprintf(message, sizeof(message), "%s after %llu ms. Device target %u.%s", event, elapsed,
                      Read<unsigned>(device, 0x44), path);
        Log(message);
    }
}

bool __fastcall ObserveAvailability(void* action, void*, const void* character)
{
    const jc2::HandlerScope handler("GrappleAimAssist::ObserveAvailability");
    const auto native = nextCanFire.load();
    const auto generation = playerGeneration.load();
    const bool allowed = native(action, character);
    // JC2 queries every character on workers. Compare identities without following game pointers.
    AcquireSRWLockExclusive(&shotLock);
    const bool local = availability.owner && generation == playerGeneration.load() &&
                       character == availability.owner + 0xf0;
    ULONGLONG stuck{}, quiet{};
    if (local)
    {
        const auto now = GetTickCount64();
        // A hook lost in flight leaves mode 10 waiting out the full flight timeout, refusing every press.
        if (action && availability.fired && Read<unsigned>(action, 0x38) == 10 && Read<BYTE>(action, 0x31) &&
            !Read<BYTE>(action, 0x33))
        {
            if (availability.device && Read<const void*>(availability.device, 0x128))
                availability.fired = 0;
            else if (availability.HookLost(now))
            {
                Write(action, 0x33, BYTE{1});
                stuck = now - availability.fired;
                quiet = availability.lastHookStep ? now - availability.lastHookStep : 0;
                if (clickOnMiss && !quiet)
                    queuedClick.store((std::uint64_t{availability.focus} << 32) | GetTickCount());
                availability.launchTick = 0;
                availability.flightUntil = 0;
                availability.fired = 0;
            }
        }
        availability.allowed = allowed;
        availability.confirmed = now;
        if (Logging() && action)
        {
            availability.mode = Read<unsigned>(action, 0x38);
            availability.active = Read<BYTE>(action, 0x31) != 0;
            availability.cancelled = Read<BYTE>(action, 0x33) != 0;
        }
    }
    ReleaseSRWLockExclusive(&shotLock);
    if (stuck)
    {
        char message[160];
        std::snprintf(message, sizeof(message),
                      quiet ? "Released a lost grapple after %llu ms. Last hook step %llu ms ago."
                            : "Released a grapple after %llu ms without a hook step or wire.",
                      stuck, quiet);
        Log(message);
    }
    if (local && Logging())
    {
        const jc2::HandlerScope result(allowed ? "GrappleAimAssist::GrappleAllowed" :
                                                "GrappleAimAssist::GrappleDenied");
    }
    return allowed;
}

bool AttachAvailability()
{
    auto** slot = reinterpret_cast<void**>(Address(kCanFireSlot));
    auto* current = *slot;
    if (current == reinterpret_cast<void*>(&ObserveAvailability))
        return true;
    if (!current)
        return false;
    nextCanFire.store(reinterpret_cast<CanFire>(current));
    return jc2::ReplaceCallback(slot, current, reinterpret_cast<void*>(&ObserveAvailability));
}

bool CanAssist(const BYTE* owner, const void* device)
{
    AcquireSRWLockShared(&shotLock);
    const bool ready = availability.owner == owner && availability.device == device &&
                       availability.Ready(GetTickCount64());
    ReleaseSRWLockShared(&shotLock);
    return ready;
}

void Publish(const Shot& shot)
{
    AcquireSRWLockExclusive(&shotLock);
    published = shot;
    hudSnagged.store(shot.anchor.mode != 0);
    ReleaseSRWLockExclusive(&shotLock);
}

void ResetAim(bool keepLaunch = false)
{
    frame = {};
    AcquireSRWLockExclusive(&shotLock);
    published = {};
    if (!keepLaunch)
        pending = {};
    hudSnagged.store(false);
    ReleaseSRWLockExclusive(&shotLock);
}

bool OnGameplayThread()
{
    return gameplayThread.load() == GetCurrentThreadId();
}

bool InForeground()
{
    DWORD process{};
    const HWND foreground = GetForegroundWindow();
    if (foreground)
        GetWindowThreadProcessId(foreground, &process);
    RECT client{};
    return process == GetCurrentProcessId() && !IsIconic(foreground) && GetClientRect(foreground, &client) &&
           client.right > client.left && client.bottom > client.top;
}

struct GrappleTrace
{
    unsigned generation{}, phase{}, movement{}, mode{}, flags{};
    ULONGLONG until{}, last{};

    bool Sample(ULONGLONG now, unsigned player, unsigned input, unsigned state,
                unsigned actionMode, unsigned status)
    {
        if (generation != player)
        {
            *this = {};
            generation = player;
        }
        const bool changed = phase != input || movement != state || mode != actionMode || flags != status;
        phase = input;
        movement = state;
        mode = actionMode;
        flags = status;
        if ((status & 1) || input == 2 || input == 3)
            until = now + 6000;
        if (now >= until || (!changed && now - last < 1000))
            return false;
        last = now;
        return true;
    }
};

unsigned InputPhase(const BYTE* owner, unsigned action)
{
    const auto* manager = Read<const BYTE*>(Address(kPlayerManager));
    const auto* entry = manager ? Read<const BYTE*>(manager, 0x3570) : nullptr;
    const auto* devices = Read<const BYTE*>(Address(0x1196074));
    if (!entry || Read<const BYTE*>(entry, 0x48) != owner || !devices)
        return 8;
    const auto context = Read<unsigned>(devices, 0x164);
    const auto* controls = Read<const BYTE*>(entry, 0x188);
    auto* input = controls && context != 2 && context != 3 ? Read<void*>(controls, 4) : nullptr;
    using Input = const void*(__thiscall*)(void*, unsigned);
    const auto* state = input ? reinterpret_cast<Input>(Address(0x984140))(input, action) : nullptr;
    return state ? Read<BYTE>(state, 3) & 7u : 8;
}

void TraceGrapple(const BYTE* owner, const BYTE* device, bool gameplayHooks)
{
    static GrappleTrace trace;
    if (!InForeground())
    {
        trace = {};
        return;
    }
    const unsigned mouse = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    const auto phase = InputPhase(owner, 0x51);
    const auto now = GetTickCount64();
    if (!mouse && phase != 2 && phase != 3 && now >= trace.until)
    {
        trace = {};
        return;
    }
    AcquireSRWLockShared(&shotLock);
    const auto sample = availability;
    const auto generation = playerGeneration.load();
    ReleaseSRWLockShared(&shotLock);
    if (sample.owner != owner || sample.device != device)
        return;

    using InParachute = bool(__thiscall*)(const void*);
    const unsigned canopy = reinterpret_cast<InParachute>(Address(0x76fc30))(owner);
    const unsigned flight = Read<const void*>(device, 0x12c) != nullptr;
    const unsigned wire = Read<const void*>(device, 0x128) != nullptr;
    const auto movement = MovementState(owner);
    const unsigned allowed = !sample.confirmed ? 2u : unsigned(sample.allowed);
    const unsigned flags = mouse | canopy << 1 | flight << 2 | wire << 3 | allowed << 4 |
                           sample.active << 6 | sample.cancelled << 7 | unsigned(gameplayHooks) << 8;
    static unsigned previousPhase{};
    const bool pressed = phase == 2 && previousPhase != 2;
    previousPhase = phase;
    if (pressed && sample.confirmed && !sample.allowed && sample.active && sample.launchTick)
    {
        char denied[160];
        std::snprintf(denied, sizeof(denied),
                      "Grapple press denied: the shot fired %llu ms ago is still in flight (mode %u) with no wire.",
                      now - sample.launchTick, sample.mode);
        Log(denied);
    }
    if (!trace.Sample(now, generation, phase, movement, sample.mode, flags))
        return;

    char message[256];
    std::snprintf(message, sizeof(message),
        "Grapple input RMB %u phase %u movement %08X chute %u target %u flight %u wire %u reel %u "
        "assist %u. Last query %s age %llu ms mode %u active %u cancelled %u.",
        mouse, phase, movement, canopy, Read<unsigned>(device, 0x44), flight, wire,
        Read<unsigned>(device, 0x0c), unsigned(gameplayHooks),
        !sample.confirmed ? "unknown" : sample.allowed ? "allowed" : "denied",
        sample.confirmed && now >= sample.confirmed ? now - sample.confirmed : 0ULL,
        sample.mode, sample.active, sample.cancelled);
    Log(message);
}

void LogWindowFocus()
{
    const HWND window = GetForegroundWindow();
    RECT bounds{}, client{};
    DWORD process{};
    const DWORD thread = window ? GetWindowThreadProcessId(window, &process) : 0;
    if (process != GetCurrentProcessId() || !GetWindowRect(window, &bounds) || !GetClientRect(window, &client))
    {
        Log("Game window gained focus.");
        return;
    }
    char message[180];
    std::snprintf(message, sizeof(message),
                  "Game window gained focus. Window thread %lu, client %ldx%ld, origin %ld,%ld, style 0x%08lX.",
                  thread, client.right - client.left, client.bottom - client.top,
                  bounds.left, bounds.top, static_cast<DWORD>(GetWindowLongW(window, GWL_STYLE)));
    Log(message);
}

bool ActiveFocus(DWORD focus)
{
    return !(focus & 1) && focus == focusEpoch.load() && InForeground();
}

void WatchFocus(bool foreground)
{
    static ULONGLONG foregroundSince{};
    auto focus = focusEpoch.load();
    const auto now = GetTickCount64();
    if (!foreground)
    {
        foregroundSince = 0;
        if (!(focus & 1))
        {
            focusEpoch.store(++focus);
            Log(hudSnagged.load() ? "Lost focus with a retained grapple target." : "Lost focus with no retained grapple target.");
        }
    }
    else if (!foregroundSince)
    {
        foregroundSince = now;
        if (Logging())
            LogWindowFocus();
    }
    else if ((focus & 1) && now - foregroundSince >= 500)
    {
        focusEpoch.store(++focus);
        Log("Game window focus stabilized.");
    }
}

Sensor ProbeSensor(Contact contact, float fraction, const SensorTarget* target = nullptr)
{
    Sensor sensor{};
    Write(sensor.data(), 0x0c, contact.normal);
    Write(sensor.data(), 0x18, fraction);
    Write(sensor.data(), kAimPoint, contact.point);
    Write(sensor.data(), 0x3c, target);
    return sensor;
}

using Cast = bool(__thiscall*)(void*, const Ray*, float, float, RayHit*, void*, int, int, unsigned);

bool CastAimRay(void* world, Ray ray, float start, float limit, RayHit& hit, int mask, int mode, unsigned group)
{
    using Init = void*(__thiscall*)(void*, void*, void*, void*);
    using Filter = void(__thiscall*)(void*, unsigned);
    alignas(16) BYTE collector[0xa0]{};
    reinterpret_cast<Init>(Address(0x9acca0))(collector, nullptr, nullptr, nullptr);
    Write(collector, 0, Address(0xeb4d74));
    reinterpret_cast<Filter>(Address(0x5ef990))(collector, 1);
    hit.details.fill(~0u);
    hit.details[0] = hit.details[1] = 0;
    const auto cast = reinterpret_cast<Cast>(Address(kCastRay));
    return cast(world, &ray, start, limit, &hit, collector, mask, mode, group) &&
           hit.fraction >= 0.0f && hit.fraction < 1.0f;
}

struct StepSession
{
    const BYTE* owner{};
    const void* context{};
    grapple::StepPath path{};
    ULONGLONG start{};
    DWORD focus{};
};

StepSession step;
std::atomic<const void*> stepContext{};
SRWLOCK stepLock = SRWLOCK_INIT;
Point stepVelocity;
ULONGLONG stepSample;
DWORD stepFocus;

void PublishStep(Point velocity, ULONGLONG now)
{
    AcquireSRWLockExclusive(&stepLock);
    stepVelocity = velocity;
    stepSample = now;
    stepFocus = step.focus;
    stepContext.store(step.context);
    ReleaseSRWLockExclusive(&stepLock);
}

using AirUpdate = void(__thiscall*)(void*, void*, BYTE*, Point*);
struct AirSlot
{
    DWORD slot, native;
    std::atomic<AirUpdate> next{};
};

// The jump, airborne and flying states use the same output layout as Wingsuit.
AirSlot airSlots[]{{0xf26670, 0x9bfdc0}, {0xf2664c, 0x994c40}, {0xf27174, 0x9970c0}};

template<unsigned Index>
void __fastcall StepPhysics(void* self, void*, void* context, BYTE* input, Point* output)
{
    airSlots[Index].next.load()(self, context, input, output);
    if (!context || context != stepContext.load() || !output || !input)
        return;
    const float dt = Read<float>(input, 0x88);
    AcquireSRWLockShared(&stepLock);
    if (context == stepContext.load() && focusEpoch.load() == stepFocus &&
        dt > 0 && dt <= 0.1f && grapple::Fresh(GetTickCount64(), stepSample, 100))
        *output = stepVelocity;
    ReleaseSRWLockShared(&stepLock);
}

bool AttachStepPhysics()
{
    // Chain on first use, after the flight plugins have installed their callbacks.
    static bool attached;
    if (attached)
        return true;
    void* handlers[]{reinterpret_cast<void*>(&StepPhysics<0>), reinterpret_cast<void*>(&StepPhysics<1>),
                     reinterpret_cast<void*>(&StepPhysics<2>)};
    unsigned i = 0;
    for (; i < ARRAYSIZE(airSlots); ++i)
    {
        auto& air = airSlots[i];
        auto** slot = reinterpret_cast<void**>(Address(air.slot));
        auto* current = *slot;
        if (!current)
            break;
        air.next.store(reinterpret_cast<AirUpdate>(current));
        if (!jc2::ReplaceCallback(slot, current, handlers[i]))
            break;
    }
    attached = i == ARRAYSIZE(airSlots);
    if (!attached)
    {
        while (i > 0)
        {
            auto& air = airSlots[--i];
            jc2::ReplaceCallback(reinterpret_cast<void**>(Address(air.slot)), handlers[i],
                                 reinterpret_cast<void*>(air.next.load()));
        }
    }
    return attached;
}

void StopStep()
{
    stepContext.store(nullptr);
    step = {};
}

void TryStepOver(const BYTE* owner, const BYTE* device)
{
    static grapple::WallHold hold;
    static const void* reportedWire{};
    const auto* wire = Read<const BYTE*>(device, 0x128);
    if (!wire && !step.owner)
    {
        hold = {};
        reportedWire = nullptr;
        return;
    }
    const auto now = GetTickCount64();
    const auto state = MovementState(owner);
    const auto* physics = Read<const BYTE*>(owner, 0x230);
    const auto* context = physics ? Read<const void*>(physics, 0x84) : nullptr;
    const Point feet = Read<Point>(owner, 0x18c);
    const auto down = [owner](unsigned action) {
        const unsigned phase = InputPhase(owner, action);
        return phase == 2 || phase == 3;
    };
    if (step.owner)
    {
        Point velocity{};
        const bool jumping = state && (state == Read<unsigned>(Address(0x1196b10)) ||
            state == Read<unsigned>(Address(0x119651c)) || state == Read<unsigned>(Address(0x119670c)) ||
            state == Read<unsigned>(Address(0x11968b0)) || state == Read<unsigned>(Address(0x1197030)) ||
            (now - step.start < 100 && state == Read<unsigned>(Address(0x11970bc))));
        if (!wire && jumping && step.owner == owner && step.context == context && step.focus == focusEpoch.load() &&
            now - step.start < 850 && !down(0x51) && !down(0x47) && !down(0x1f) && step.path.Guide(feet, velocity))
            PublishStep(velocity, now);
        else
        {
            if (Logging())
            {
                const auto delta = step.path.landing - feet;
                char line[150];
                std::snprintf(line, sizeof(line), "Step Over ended after %llu ms. Movement %08X, remaining %.2f m, rise %.2f m.",
                              now - step.start, state, grapple::Dot(delta, step.path.forward), delta.y);
                Log(line);
            }
            StopStep();
        }
        return;
    }
    const bool wall = context && state && !Read<BYTE>(device, 0x28c) && !Read<BYTE>(device, 0x2ad) &&
                      !Read<const void*>(device, 0x12c) && state == Read<unsigned>(Address(0x11970bc));
    const bool forward = wall && down(0x1e) && !down(0x1f) && !down(0x51) && !down(0x47);
    if (!hold.Ready(forward ? wire : nullptr, now))
        return;
    const jc2::HandlerScope handler("GrappleAimAssist::TryStepOver");
    if (Read<const BYTE*>(wire) != Address(0xeba9c8) || !(Read<float>(wire, 0x10) > 0.0f))
        return;
    const auto* anchor = Read<const BYTE*>(wire, 0x24);
    if (!anchor || Read<const BYTE*>(wire, 0x28) != anchor + 2 * 0x5c ||
        Read<const void*>(anchor) || Read<const void*>(anchor, 0x24) || Read<const void*>(anchor, 0x58))
        return;
    auto* world = Read<void*>(Address(0x118fff4));
    if (!world)
        return;
    const auto cast = [world](Ray ray, float distance, Contact& contact) {
        RayHit hit{};
        if (!CastAimRay(world, ray, 0.0f, distance, hit, 0, 0, 0))
            return false;
        contact = {ray.origin + ray.direction * (distance * hit.fraction), hit.normal};
        return true;
    };
    grapple::StepPath path{};
    Point velocity{};
    auto normal = Read<Point>(anchor, 0x30);
    if (!(std::hypot(normal.x, normal.z) > 0.4f))
        normal = Read<Point>(owner, 0x17c);
    using ReadAnchor = Point*(__thiscall*)(const void*, Point*);
    Point impact{};
    reinterpret_cast<ReadAnchor>(Address(0x678000))(device, &impact);
    grapple::LedgeProbe probe;
    if (!grapple::ClearLedge(feet, impact, normal, cast, path, probe) || !path.Guide(feet, velocity))
    {
        if (Logging() && reportedWire != wire)
        {
            reportedWire = wire;
            char line[168];
            std::snprintf(line, sizeof(line), "Step Over blocked by %s. Wall %.2f m, roof rise %.2f m, slope Y %.2f.",
                          probe.blockedBy ? probe.blockedBy : "jump path", probe.wallDistance, probe.rise, probe.roofSlope);
            Log(line);
        }
        return;
    }
    const auto* jump = Address(0x1196d40);
    if (!Read<unsigned>(jump) || !AttachStepPhysics())
    {
        Log("Step Over needs the native wall jump and compatible flight callbacks.");
        return;
    }
    using Event = bool(__thiscall*)(const void*, const void*, unsigned);
    if (!reinterpret_cast<Event>(Address(0x73f7f0))(owner, jump, 0))
    {
        Log("JC2 declined the Step Over wall jump.");
        return;
    }
    // CReeledInJumpAction releases the wire separately after ACT_REELED_IN_JUMP.
    using Release = void(__thiscall*)(const void*);
    if (PlayerDevice(owner) != device)
        return;
    if (Read<const void*>(device, 0x128) == wire)
    {
        reinterpret_cast<Release>(Address(0x59aef0))(device);
        reinterpret_cast<Release>(Address(0x7504b0))(device);
    }
    step = {owner, context, path, now, focusEpoch.load()};
    PublishStep(velocity, now);
    Log("Step Over released the wall grip and started the roof jump.");
}

float ConfiguredRange(const BYTE* owner)
{
    return jc2::PlayerGrappleRange(owner).base * rangeMultiplier;
}

/// Returns whether the hook can still attach at point given Rico's motion during its flight.
bool InGrappleRange(const BYTE* owner, Point point)
{
    const auto range = jc2::PlayerGrappleRange(owner);
    const float live = range.live ? *range.live : ConfiguredRange(owner);
    return grapple::WithinRange(point - Read<Point>(owner, 0x18c), frame.velocity, live);
}

/// Continues the captured aim ray from its native limit to the configured grapple reach.
void FindExtendedHit()
{
    const auto& aim = frame.missedRay;
    RayHit hit{};
    {
        const jc2::HandlerScope raycast("GrappleAimAssist::ExtendedRaycast");
        if (!CastAimRay(aim.world, aim.ray, aim.limit, aim.reach, hit, aim.mask, aim.mode, aim.group))
            return;
    }
    const float distance = aim.limit + (aim.reach - aim.limit) * hit.fraction;
    const auto* target = RayTarget(hit);
    frame.extended.contact = {aim.ray.origin + aim.ray.direction * distance, hit.normal};
    frame.extended.target.Assign(target && target->control ? *target : TargetLink{});
    frame.extended.fraction = (distance - aim.start) / (aim.reach - aim.start);
    frame.extended.found = true;
}

bool __fastcall CaptureRay(void* world, void*, const Ray* ray, float start, float limit,
                          RayHit* centre, void* collector, int mask, int mode, unsigned group)
{
    const jc2::HandlerScope handler("GrappleAimAssist::CaptureRay");
    const auto cast = reinterpret_cast<Cast>(Address(kCastRay));
    const bool hit = cast(world, ray, start, limit, centre, collector, mask, mode, group);
    if (!frame.probing)
        return hit;

    frame.missedRay = {};
    frame.extended = {};
    if (frame.fov == 0.0f)
        return hit;
    if (flickScale != 0.0f)
        frame.look.Sample(ray->direction, GetTickCount64(), frame.fov);
    // The stock aim ray stops at max(weapon range, 100 m) from the camera, short of an extended grapple range.
    const float range = rangeMultiplier > 1 ? ConfiguredRange(frame.owner) : 0.0f;
    frame.missedRay = {world, *ray, start, limit, grapple::GrappleReach(start, limit, range), mask, mode, group};
    if (frame.missedRay.reach <= limit)
        return hit;
    static float reportedLimit{};
    if (Logging() && std::abs(limit - reportedLimit) > 1.0f)
    {
        reportedLimit = limit;
        char message[128];
        std::snprintf(message, sizeof(message), "The stock aim ray ends %.1f m from the camera. Grapple aim extends it to %.1f m.",
                      limit, frame.missedRay.reach);
        Log(message);
    }
    if (!(hit && centre->fraction >= 0.0f && centre->fraction < 1.0f))
        FindExtendedHit();
    return hit;
}

bool CapturePhysicsAnchor(const RayHit& hit, Contact contact, PhysicsAnchor& anchor)
{
    const auto* wrapper = static_cast<const BYTE*>(hit.object);
    anchor.body.Assign(Read<TargetLink>(wrapper, 0x20));
    const LiveTarget body(anchor.body);
    const auto* physics = wrapper + 4;
    using GetTransform = bool(__thiscall*)(const BYTE*, Transform*);
    Transform transform{};
    if (!body.strong.object || !Read<GetTransform>(Read<const BYTE*>(physics), 0x48)(physics, &transform) ||
        !transform.Valid())
        return false;

    anchor.local = transform.Local(contact);
    // Resolve Havok shape pointers while the gameplay thread still owns the ray hit.
    using FindShape = const BYTE*(__thiscall*)(const RayHit*);
    const auto* shape = reinterpret_cast<FindShape>(Address(0x9b50b0))(&hit);
    if (shape)
        anchor.shape = Read<unsigned>(shape, 8);
    if (const auto* linkBody = Read<const void*>(&hit, 0x14))
    {
        using FindLink = TargetLink*(__cdecl*)(TargetLink*, const void*);
        using Release = void(__thiscall*)(TargetLink*);
        TargetLink linked{};
        reinterpret_cast<FindLink>(Address(0x98ea00))(&linked, linkBody);
        anchor.linked.Assign(linked);
        reinterpret_cast<Release>(Address(0x555bb0))(&linked);
    }
    return true;
}

bool ProbeRetained(ULONGLONG now, Contact& contact, float& fraction, PhysicsAnchor& physics, const char*& reason)
{
    const jc2::HandlerScope handler("GrappleAimAssist::ProbeRetained");
    reason = "outside the aim margin or range";
    const auto& miss = frame.missedRay;
    if (!miss.world || !ActiveFocus(frame.focus))
        return false;
    const float cosine = grapple::StockStyleCosine(frame.fov, frame.speedSquared, frame.look.QuickTurn(now),
                                                   generalScale, flickScale);
    Ray candidate{};
    Contact expected{};
    float probeLimit{};
    if (!WorldContact(frame.retained, expected) ||
        !grapple::RetentionRay(miss.ray, expected.point, miss.start, miss.reach, cosine, candidate, &probeLimit))
        return false;

    RayHit probe{};
    reason = "probe missed";
    {
        const jc2::HandlerScope raycast("GrappleAimAssist::RetainedRaycast");
        if (!CastAimRay(miss.world, candidate, miss.start, probeLimit, probe, miss.mask, miss.mode, miss.group))
            return false;
    }

    const float distance = miss.start + (probeLimit - miss.start) * probe.fraction;
    const Contact current{candidate.origin + candidate.direction * distance, probe.normal};
    reason = "surface changed";
    if (!grapple::SameSurface(expected, current, frame.retained.kind == TargetKind::Objects))
        return false;
    if (frame.retained.kind != TargetKind::Geometry)
    {
        const auto* target = RayTarget(probe);
        reason = "different object";
        if (!target || !(*target == frame.retained.target.link))
            return false;
    }
    reason = "past the grapple range";
    if (!InGrappleRange(frame.owner, current.point))
        return false;
    reason = "physics body unavailable";
    if (frame.retained.physicsBody && !CapturePhysicsAnchor(probe, current, physics))
        return false;
    contact = current;
    fraction = (distance - miss.start) / (miss.reach - miss.start);
    return true;
}

void __fastcall ObserveAim(const BYTE* sensor, void*, const BYTE* owner)
{
    const jc2::HandlerScope handler("GrappleAimAssist::ObserveAim");
    using Update = void(__thiscall*)(const BYTE*, const BYTE*);
    const auto update = reinterpret_cast<Update>(Address(kAimUpdate));
    if (!OnGameplayThread() || !owner || owner != LocalPlayer() || !CanAssist(owner, PlayerDevice(owner)))
    {
        update(sensor, owner);
        return;
    }
    const auto now = GetTickCount64();
    const auto focus = focusEpoch.load();
    if (focus != frame.focus || !grapple::Fresh(now, frame.updatedAt, 250) || !ActiveFocus(focus))
        ResetAim();
    if (!ActiveFocus(focus))
    {
        update(sensor, owner);
        return;
    }
    if (frame.owner != owner || frame.sensor != sensor)
        frame = {};
    frame.owner = owner;
    frame.sensor = sensor;
    frame.focus = focus;
    frame.updatedAt = now;
    frame.missedRay = {};
    frame.fov = 0.0f;
    const auto* camera = Read<const BYTE*>(Address(kCamera));
    const unsigned index = camera ? Read<unsigned>(camera, 0x10) : 2;
    const float fov = index < 2 ? Read<float>(camera, 0x1fc + index * 0xa8) : 0.0f;
    if (fov >= 0.1f && fov <= 1.4f)
    {
        using Velocity = Point*(__thiscall*)(const BYTE*, Point*);
        Point velocity{};
        reinterpret_cast<Velocity>(Address(0x8a0bd0))(owner + 0xf0, &velocity);
        frame.fov = fov;
        frame.velocity = velocity;
        frame.speedSquared = frame.retained.mode ? grapple::Dot(velocity, velocity) : 0.0f;
        AcquireSRWLockExclusive(&shotLock);
        riderVelocity = velocity;
        ReleaseSRWLockExclusive(&shotLock);
    }
    else
        frame.look = {};
    frame.probing = true;
    update(sensor, owner);
    frame.probing = false;
}

Anchor CenteredAnchor(const TargetLink* stock, unsigned color, Contact contact, unsigned mode)
{
    if (mode != 1 && mode != 3)
        return {};
    if (!stock)
        return mode == 3 && allowedTargets[0] ? Anchor{contact, {}, TargetKind::Geometry, mode, color} : Anchor{};
    if (!stock->control)
        return {};

    const WeakTarget target(*stock);
    const LiveTarget live(target);
    Transform transform{};
    if (!live.ReadTransform(transform))
        return {};
    const auto kind = live.IsType(0x5265b0) ? TargetKind::Vehicles : TargetKind::Objects;
    if (!allowedTargets[static_cast<unsigned>(kind)])
        return {};
    const bool physicsBody = kind == TargetKind::Objects && !live.IsType(0x56aec0);
    return {transform.Local(contact), target, kind, mode, color, physicsBody};
}

float RicoDistance(const BYTE* owner, Point point)
{
    const auto delta = point - Read<Point>(owner, 0x18c);
    return std::sqrt(grapple::Dot(delta, delta));
}

/// Returns the HUD colour the stock aim sensor gives a target: 1 character, 2 friendly or wrecked vehicle, 3 hostile vehicle.
/// <remarks>Mirrors the target pass at 0x7a0b90, which runs only in sensor mode 2. Returns 0 for geometry and props.</remarks>
unsigned StockTargetColor(const LiveTarget& live)
{
    if (!live.strong.object || Read<unsigned>(frame.sensor, 0xa0) != 2)
        return 0;
    if (!live.IsType(0x5265b0))
        return live.IsType(0x56aec0) ? 1 : 0;
    const auto* vehicle = live.strong.object;
    if (0.0f >= Read<float>(vehicle, 0xe4) / Read<float>(vehicle, 0xe0))
        return 2;
    using Occupant = TargetLink*(__thiscall*)(const BYTE*, TargetLink*);
    using Check = bool(__thiscall*)(const BYTE*);
    using Release = void(__thiscall*)(TargetLink*);
    using Faction = const void*(__thiscall*)(const BYTE*);
    using Hostile = bool(__thiscall*)(const void*, const void*);
    TargetLink link{};
    const auto* occupant = reinterpret_cast<Occupant>(Address(0x5d9640))(vehicle - 4, &link)->object;
    reinterpret_cast<Release>(Address(0x555bb0))(&link);
    if (reinterpret_cast<Check>(Address(0x8001b0))(vehicle - 4))
        return 2;
    if (!occupant)
        return 3;
    const auto* faction = reinterpret_cast<Faction>(Address(0x850bc0))(occupant - 0xf0);
    return faction && reinterpret_cast<Hostile>(Address(0x816650))(Read<const void*>(Address(0x1191710)), faction) ? 3 : 2;
}

/// Asks the native reticle whether the extended aim hit is a grapple target.
/// <remarks>Restores the device's stock reticle mode. Sets reason when no anchor is returned.</remarks>
Anchor ExtendedAnchor(void* device, unsigned normal, const char*& reason)
{
    using Reticle = unsigned(__thiscall*)(void*);
    const auto& hit = frame.extended;
    const LiveTarget live(hit.target);
    const SensorTarget target{hit.target.link, 0, &hit.contact.point};
    const auto probe = ProbeSensor(hit.contact, hit.fraction, live.strong.object ? &target : nullptr);
    reticleSensor = probe.data();
    const unsigned mode = reinterpret_cast<Reticle>(Address(kGrappleReticle))(device);
    reticleSensor = nullptr;
    Write(device, 0x44, normal);
    const auto anchor = CenteredAnchor(live.strong.object ? &target.link : nullptr, StockTargetColor(live), hit.contact, mode);
    if (!anchor.mode)
        reason = mode ? "extended target category disabled" : "JC2 rejected the extended aim point";
    return anchor;
}

HudTarget ProjectGrappleIcon(Point point, unsigned color, ULONGLONG now, DWORD focus)
{
    HudTarget target{};
    const auto* gui = Read<const void*>(Address(0x118fc20));
    const auto* view = Read<const BYTE*>(Address(0x11919f4));
    using Project = bool(__thiscall*)(const void*, const Point*, HudTarget::ScreenPoint*, bool);
    const auto project = reinterpret_cast<Project>(Address(0x514f60));
    if (gui && view && Read<const void*>(view, 0x10) && project(gui, &point, &target.screen, false) &&
        std::isfinite(target.screen.x) && std::isfinite(target.screen.y))
    {
        target.visible = true;
        target.color = color <= 3 ? color : 0;
        target.time = now;
        target.focus = focus;
    }
    return target;
}

float appliedRange = std::numeric_limits<float>::quiet_NaN();

/// Sets the live grapple range to the stock range times the configured multiplier.
/// <remarks>Gameplay thread only. Leaves any other range, such as an in-flight bonus, untouched.</remarks>
void ApplyRange(const BYTE* owner)
{
    const auto [base, live] = jc2::PlayerGrappleRange(owner);
    const float range = base * rangeMultiplier.load();
    // Fire cleanup restores the stock or previously applied range. A changed multiplier replaces the latter.
    if (!live || !(base > 0 && std::isfinite(range)) || (*live != base && *live != appliedRange) || *live == range)
        return;
    *live = range;
    appliedRange = range;
    static float reported{};
    if (reported != range && Logging())
    {
        char message[96];
        std::snprintf(message, sizeof(message), "Grapple range %.1f m, set to %.1f m.", base, range);
        Log(message);
        reported = range;
    }
}

float CheckWireLength(float squared, float limit, float base, float range)
{
    // The device checks squared endpoint distance independently of the projectile range.
    if (base > 0 && range > base && limit >= base * base && squared > limit && squared <= range * range)
        return limit;
    return squared;
}

float __fastcall WireDistance(const void* wire, void*)
{
    const jc2::HandlerScope handler("GrappleAimAssist::WireDistance");
    using Distance = float(__thiscall*)(const void*);
    const float squared = reinterpret_cast<Distance>(Address(0x779470))(wire);
    const auto* owner = LocalPlayer();
    const auto* device = PlayerDevice(owner);
    if (!device || Read<const void*>(device, 0x128) != wire)
        return squared;
    const auto [base, live] = jc2::PlayerGrappleRange(owner);
    const float limit = Read<float>(device, 0x10c);
    const float checked = CheckWireLength(squared, limit, base, live ? *live : base);
    if (Logging() && squared > limit)
    {
        static std::atomic<const void*> last{};
        if (last.exchange(wire) != wire)
        {
            char message[160];
            std::snprintf(message, sizeof(message), "Wire %.1f m, device limit %.1f m, hook range %.1f m. %s",
                          std::sqrt(squared), std::sqrt(limit), live ? *live : base,
                          checked == squared ? "Used the stock check." : "Kept the extended wire.");
            Log(message);
        }
    }
    return checked;
}

/// Sets the hook range when a grapple action finishes, keeping the configured multiplier for the local player.
/// <remarks>Gameplay thread only. Replaces the stock call that restores the unscaled range. The hook update retracts an
/// attached hook farther from Rico than this range, so the stock value cut wires anchored past it.</remarks>
void __fastcall FinishHookRange(BYTE* hook, void*, float base)
{
    const jc2::HandlerScope handler("GrappleAimAssist::FinishHookRange");
    const auto* owner = LocalPlayer();
    const bool local = owner && jc2::PlayerGrappleRange(owner).live == reinterpret_cast<float*>(hook + 0xa0);
    const float range = local ? base * rangeMultiplier.load() : base;
    using SetRange = void(__thiscall*)(BYTE*, float);
    reinterpret_cast<SetRange>(Address(kSetHookRange))(hook, range);
    if (local)
    {
        AcquireSRWLockExclusive(&shotLock);
        const bool aborted = availability.owner == owner && availability.fired && !availability.resolved &&
            !availability.lastHookStep && availability.device && !Read<const void*>(availability.device, 0x128);
        if (aborted)
        {
            availability.fired = availability.launchTick = availability.flightUntil = 0;
            if (clickOnMiss)
                queuedClick.store((std::uint64_t{availability.focus} << 32) | GetTickCount());
        }
        ReleaseSRWLockExclusive(&shotLock);
        if (aborted)
            Log("The grapple action ended before the launch cue.");
    }
    if (local && Logging())
    {
        const auto* device = PlayerDevice(owner);
        char message[160];
        std::snprintf(message, sizeof(message),
                      "Grapple action finished. Hook range %.1f m instead of the stock %.1f m. Wire %p, device limit %.1f m.",
                      range, base, device ? Read<const void*>(device, 0x128) : nullptr,
                      device ? std::sqrt(Read<float>(device, 0x10c)) : 0.0f);
        Log(message);
    }
}

/// Returns whether Rico's own motion carries a shot onto a surface just beyond the grapple range.
/// <remarks>Gameplay thread only. aimDistance is the surface distance from Rico, or negative when the aim ray found none.
/// Allows the full flight timeout, so a falling Rico keeps stock shots at ground slightly out of range.</remarks>
bool CarriedOntoSurface(const BYTE* owner, float aimDistance, float& carry)
{
    const auto& aim = frame.missedRay;
    const auto range = jc2::PlayerGrappleRange(owner);
    carry = grapple::CarryReach(frame.velocity, aim.ray.direction, range.FlightTimeout() / 1000.0f);
    if (!aim.world || carry <= 0.0f)
        return false;
    const float live = range.live ? *range.live : range.base;
    if (aimDistance >= 0.0f)
        return aimDistance > live && aimDistance <= live + carry;
    const float from = std::fmax(aim.limit, aim.reach);
    RayHit hit{};
    const jc2::HandlerScope raycast("GrappleAimAssist::CarryRaycast");
    return CastAimRay(aim.world, aim.ray, from, from + carry, hit, aim.mask, aim.mode, aim.group);
}

unsigned __fastcall ShowGrappleReticle(void* device, void*)
{
    const jc2::HandlerScope handler("GrappleAimAssist::ShowGrappleReticle");
    using Reticle = unsigned(__thiscall*)(void*);
    const auto native = reinterpret_cast<Reticle>(Address(kGrappleReticle));
    if (!OnGameplayThread() || !frame.owner || !CanAssist(frame.owner, device))
        return native(device);
    if (frame.owner == LocalPlayer() && PlayerDevice(frame.owner) == device && ActiveFocus(frame.focus))
        ApplyRange(frame.owner);
    reticleRead = false;
    const unsigned normal = native(device);
    const auto* owner = LocalPlayer();
    if (!owner || frame.owner != owner || PlayerDevice(owner) != device)
        return normal;

    const auto origin = Origin(owner, device);
    const auto now = GetTickCount64();
    static ULONGLONG nextRetentionLog{};
    const auto logRetention = [&] {
        if (!Logging() || now < nextRetentionLog)
            return false;
        nextRetentionLog = now + 500;
        return true;
    };
    const auto clear = [&](const char* reason, bool miss = false, float distance = -1.0f) {
        if (frame.snapped && logRetention())
        {
            char message[144];
            std::snprintf(message, sizeof(message), "Released the retained grapple target (%s). Stock mode %u.", reason, normal);
            Log(message);
        }
        frame.snapped = false;
        Publish(miss && clickOnMiss ? Shot{owner, device, {}, now, frame.focus, {}, {}, origin, reason, distance} : Shot{});
    };
    if (!(origin == frame.origin))
    {
        frame.retained = {};
        frame.origin = origin;
        clear("grip changed");
        if (origin.grip && Logging())
        {
            char message[128];
            std::snprintf(message, sizeof(message), "Entered %s grip. Wire %p, stock mode %u, aim sensor %s.",
                          origin.grip == Read<unsigned>(Address(0x1196e08)) ? "hanging" : "wall",
                          origin.wire, normal, reticleRead ? "read" : "unavailable");
            Log(message);
        }
    }
    if (!reticleRead || !ActiveFocus(frame.focus) || !origin.Available())
    {
        frame.retained = {};
        clear("first grapple unavailable");
        return normal;
    }

    const auto* sensor = frame.sensor;
    const float fraction = Read<float>(sensor, 0x18);
    const auto centre = Read<Point>(sensor, kAimPoint);
    const bool directHit = fraction >= 0.0f && fraction < 1.0f;
    const char* reason = "stock target or lost contact";
    float aimDistance = directHit ? RicoDistance(owner, centre) : -1.0f;
    if (!directHit && frame.extended.found)
    {
        aimDistance = RicoDistance(owner, frame.extended.contact.point);
        if (grapple::PreferRetained(normal) && !frame.retained.mode)
        {
            frame.retained = ExtendedAnchor(device, normal, reason);
            // The extended ray reaches past the range so the native reticle judges the edge; keep a margin for flight.
            if (frame.retained.mode && !InGrappleRange(owner, frame.extended.contact.point))
            {
                frame.retained = {};
                reason = "past the grapple range";
            }
            static ULONGLONG nextExtendedLog{};
            if (Logging() && now >= nextExtendedLog)
            {
                nextExtendedLog = now + 500;
                char message[224];
                std::snprintf(message, sizeof(message),
                              "Extended aim hit %.1f m from Rico past the stock aim ray at %.1f m from the camera, range %.1f m, HUD color %u: %s.",
                              aimDistance, frame.missedRay.limit, ConfiguredRange(owner), frame.retained.color,
                              frame.retained.mode ? "accepted as a grapple target" : reason);
                Log(message);
            }
        }
    }
    else if (!directHit)
        reason = "no surface within the grapple range";
    const bool retain = grapple::PreferRetained(normal) && frame.retained.mode && frame.missedRay.world;
    Contact contact{};
    float probeFraction{};
    PhysicsAnchor physics;
    if (retain && ProbeRetained(now, contact, probeFraction, physics, reason))
    {
        const LiveTarget live(frame.retained.target);
        const SensorTarget target{frame.retained.target.link, 0, &contact.point};
        Transform transform{};
        const bool moving = frame.retained.kind != TargetKind::Geometry;
        if (moving && !live.ReadTransform(transform))
        {
            frame.retained = {};
            clear("object unavailable");
            return normal;
        }
        const auto probe = ProbeSensor(contact, probeFraction, live.strong.object ? &target : nullptr);
        reticleSensor = probe.data();
        const unsigned assisted = native(device);
        reticleSensor = nullptr;
        if (assisted == frame.retained.mode)
        {
            auto anchor = frame.retained;
            anchor.contact = moving ? transform.Local(contact) : contact;
            const auto hud = ProjectGrappleIcon(contact.point, frame.retained.color, now, frame.focus);
            Publish({owner, device, anchor, now, frame.focus, hud, physics, origin, nullptr, RicoDistance(owner, contact.point)});
            if (!frame.snapped && logRetention())
            {
                const char* margin = frame.speedSquared >= 9.0f ? "fast movement" :
                                     frame.look.QuickTurn(now) ? "flick" : "general";
                constexpr const char* kinds[]{"geometry", "object", "vehicle"};
                char message[96];
                std::snprintf(message, sizeof(message), "Retained a grapple %s using the %s margin, HUD color %u.",
                              kinds[static_cast<unsigned>(frame.retained.kind)], margin, frame.retained.color);
                Log(message);
            }
            frame.snapped = true;
            return assisted;
        }
        reason = "JC2 rejected the probe";
        Write(device, 0x44, normal);
    }
    frame.retained = directHit ? CenteredAnchor(StockTarget(sensor), Read<unsigned>(sensor, kAimColor),
                                                {centre, Read<Point>(sensor, 0x0c)}, normal) : Anchor{};
    bool miss = normal == 0 && grapple::Fresh(now, frame.updatedAt, grapple::kShotMilliseconds);
    float carry{};
    if (miss && clickOnMiss && CarriedOntoSurface(owner, aimDistance, carry))
    {
        miss = false;
        static ULONGLONG nextCarryLog{};
        if (Logging() && now >= nextCarryLog)
        {
            nextCarryLog = now + 500;
            char message[192];
            std::snprintf(message, sizeof(message),
                          "Kept a stock grapple past the range. Rico closes %.1f m on the aim line during flight, aim %.1f m from Rico.",
                          carry, aimDistance);
            Log(message);
        }
    }
    clear(reason, miss, aimDistance);
    return normal;
}

struct LuaValue
{
    unsigned type;
    DWORD value;
};

struct LuaCall
{
    const LuaValue* base;
    const LuaValue* top;
    unsigned state;
    const DWORD* savedPc;
    const DWORD* const* livePc;
    int tailCalls;
};
static_assert(sizeof(LuaCall) == 0x18);

const LuaValue* GrappleSprite(const BYTE* lua)
{
    const auto* call = Read<const LuaCall*>(lua, 0x14);
    const auto* firstCall = Read<const LuaCall*>(lua, 0x28);
    if (call <= firstCall + 1)
        return nullptr;
    const auto& caller = call[-1];
    if ((caller.state & 1) || caller.base + 7 != call->base)
        return nullptr;

    // The stock HUD reads o.grapple into R5 and calls CanGrappleTarget in R6.
    // Both Steam HUD bundles have this sequence immediately around the call.
    constexpr DWORD code[]{0x05014446, 0x06000105, 0x0603484b, 0x06010099, 0x05900189};
    const auto* pc = (caller.state & 2) && caller.livePc ? *caller.livePc : caller.savedPc;
    if (!pc || std::memcmp(pc - 4, code, sizeof(code)) != 0)
        return nullptr;

    const auto* sprite = caller.base + 5;
    return sprite->type == 5 || sprite->type == 7 ? sprite : nullptr;
}

int __cdecl SetGrappleSprite(BYTE* lua)
{
    using PushString = void(__cdecl*)(BYTE*, const char*);
    using PushNumber = void(__cdecl*)(BYTE*, float);
    using PushValue = void(__cdecl*)(BYTE*, int);
    using TableAccess = void(__cdecl*)(BYTE*, int);
    const auto pushString = reinterpret_cast<PushString>(Address(0xaeb870));
    const auto pushNumber = reinterpret_cast<PushNumber>(Address(0xa9fb20));
    const auto pushValue = reinterpret_cast<PushValue>(Address(0xaeb260));
    const auto getTable = reinterpret_cast<TableAccess>(Address(0xaeba00));
    const auto setTable = reinterpret_cast<TableAccess>(Address(0xaebc00));
    pushString(lua, "position");
    getTable(lua, 1);
    pushString(lua, "x");
    pushValue(lua, 2);
    setTable(lua, 7);
    pushString(lua, "y");
    pushValue(lua, 3);
    setTable(lua, 7);

    const auto* args = Read<const LuaValue*>(lua, 0x0c);
    const float color = Read<float>(&args[5], 4);
    if (color > 0.0f && args[3].type == 5 && args[4].type == 5)
    {
        // The stock script uses mat[4] for the grapple icon and separate materials for gun aim.
        pushString(lua, "color");
        getTable(lua, 4);
        pushValue(lua, 6);
        getTable(lua, 8);
        pushString(lua, "mat");
        getTable(lua, 5);
        pushNumber(lua, 4.0f);
        getTable(lua, 10);
        pushString(lua, "diffuse");
        pushValue(lua, 9);
        setTable(lua, 11);
    }
    return 0;
}

void __cdecl PositionGrappleSprite(BYTE* lua, int available)
{
    const jc2::HandlerScope handler("GrappleAimAssist::PositionGrappleSprite");
    using PushBoolean = void(__cdecl*)(BYTE*, int);
    const auto pushBoolean = reinterpret_cast<PushBoolean>(Address(0xa9fb10));
    AcquireSRWLockShared(&shotLock);
    const auto hud = availability.Ready(GetTickCount64()) ? published.hud : HudTarget{};
    ReleaseSRWLockShared(&shotLock);
    const auto* sprite = available && hud.visible && ActiveFocus(hud.focus) &&
                         grapple::Fresh(GetTickCount64(), hud.time, grapple::kShotMilliseconds)
        ? GrappleSprite(lua) : nullptr;
    const auto* call = Read<const LuaCall*>(lua, 0x14);
    if (sprite && call->top - Read<const LuaValue*>(lua, 0x08) >= 7)
    {
        using LuaCallback = int(__cdecl*)(BYTE*);
        using PushClosure = void(__cdecl*)(BYTE*, LuaCallback, int);
        using ProtectedCall = int(__cdecl*)(BYTE*, int, int, int);
        using SetTop = void(__cdecl*)(BYTE*, int);
        using PushNumber = void(__cdecl*)(BYTE*, float);
        const auto pushNumber = reinterpret_cast<PushNumber>(Address(0xa9fb20));
        const LuaValue clip = *sprite;
        const LuaValue variables = sprite[-4];
        const LuaValue objects = sprite[-3];
        reinterpret_cast<PushClosure>(Address(0xaeb940))(lua, &SetGrappleSprite, 0);
        auto* top = Read<LuaValue*>(lua, 0x08);
        *top = clip;
        Write(lua, 0x08, top + 1);
        pushNumber(lua, hud.screen.x);
        pushNumber(lua, hud.screen.y);
        top = Read<LuaValue*>(lua, 0x08);
        top[0] = variables;
        top[1] = objects;
        Write(lua, 0x08, top + 2);
        pushNumber(lua, static_cast<float>(hud.color));
        static std::atomic<bool> reported{};
        static std::atomic<bool> reportedError{};
        if (reinterpret_cast<ProtectedCall>(Address(0xaebde0))(lua, 6, 0, 0) == 0)
        {
            if (!reported.exchange(true))
                Log("Positioned the grapple HUD icon at the retained target.");
        }
        else
        {
            reinterpret_cast<SetTop>(Address(0xaeb130))(lua, -2);
            if (!reportedError.exchange(true))
                Log("Could not position the grapple HUD icon.");
        }
    }
    pushBoolean(lua, available);
}

void* GrappleEvents()
{
    __try
    {
        const auto* sound = Read<const void*>(image, 0xea2b38);
        if (sound && Read<const void*>(sound) == image + 0xb09e1c)
            return Read<void*>(sound, 0xd0);
    }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION || GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR
        ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
    }
    return nullptr;
}

void PlayQueuedClick(DWORD focus)
{
    const auto request = queuedClick.exchange(0);
    if (!request || static_cast<DWORD>(request >> 32) != focus ||
        GetTickCount() - static_cast<DWORD>(request) > 150)
        return;
    const jc2::HandlerScope handler("GrappleAimAssist::PlayQueuedClick");
    if (!grapple::PlayMiss(GrappleEvents(), audioArchive, Log))
        Log("Could not play the missed grapple effects through JC2.");
}

void __fastcall StartFire(void* action, void*, const void* reference)
{
    const jc2::HandlerScope handler("GrappleAimAssist::StartFire");
    using Start = void(__thiscall*)(void*, const void*);
    const auto native = reinterpret_cast<Start>(nextFireStart);
    if (!fireEnabled.load())
        return native(action, reference);
    const auto* interface = reference ? Read<const BYTE*>(reference) : nullptr;
    const auto* owner = interface ? interface - 0xf0 : nullptr;
    AcquireSRWLockShared(&shotLock);
    const bool ready = owner && availability.owner == owner && availability.Ready(GetTickCount64());
    const auto shot = ready ? published : Shot{};
    const auto velocity = riderVelocity;
    ReleaseSRWLockShared(&shotLock);
    if (Logging() && owner && owner == LocalPlayer() && !ready)
        Log("Rico started a native grapple without current assist availability.");
    if (!ready || owner != LocalPlayer())
        return native(action, reference);
    const auto now = GetTickCount64();
    const bool current = shot.owner == owner && ActiveFocus(shot.focus) &&
                         grapple::Fresh(now, shot.time, grapple::kShotMilliseconds) &&
                         shot.device && shot.device == PlayerDevice(owner) && shot.origin == Origin(owner, shot.device);
    const bool retained = current && shot.anchor.mode;
    const bool miss = current && clickOnMiss && !shot.anchor.mode && !Read<unsigned>(shot.device, 0x44);
    native(action, reference);
    const unsigned mode = Read<unsigned>(action, 0x38);
    const bool firstShot = Read<BYTE>(action, 0x31) && !Read<BYTE>(action, 0x33) && (mode == 1 || mode == 4 || mode == 5);
    if (Logging() && !firstShot)
    {
        char message[128];
        std::snprintf(message, sizeof(message), "Native grapple returned mode %u active %u cancelled %u.",
                      mode, unsigned(Read<BYTE>(action, 0x31)), unsigned(Read<BYTE>(action, 0x33)));
        Log(message);
    }
    const bool useTarget = retained && firstShot && shot.origin.Accepts(mode);
    // The fire action can finish before the first impact creates a wire.
    const auto flight = firstShot && !miss ? jc2::PlayerGrappleRange(owner).FlightTimeout() : 0u;
    const auto* device = PlayerDevice(owner);
    AcquireSRWLockExclusive(&shotLock);
    if (firstShot && availability.owner == owner)
    {
        availability.lastGrapple = GetTickCount64();
        availability.flightUntil = now + flight;
        availability.fired = miss ? 0 : now;
        availability.stockAction = !useTarget && mode != 5 && device && device == availability.device &&
                                   Read<unsigned>(device, 0x44) ? action : nullptr;
        availability.turning = false;
        availability.resolved = 0;
        availability.lastHookStep = 0;
        homing = {};
        homingArmed.store(false);
        // A wall launch can still have the previous grip's wire attached.
        availability.launchTick = Logging() && flight && mode != 5 ? now : 0;
        availability.wireTick = 0;
        availability.flightSteps = 0;
    }
    pending = useTarget ? PendingShot{action, shot, now} : PendingShot{};
    ReleaseSRWLockExclusive(&shotLock);
    if (firstShot && miss && shot.origin.Accepts(mode) && device == shot.device && !Read<unsigned>(device, 0x44))
    {
        // UpdateFire runs the game's normal cancelled-action cleanup before the launch cue.
        Write(action, 0x33, BYTE{1});
        char message[256];
        std::snprintf(message, sizeof(message),
                      "Cancelled a first grapple with no target (%s, aim %.1f m from Rico, range %.1f m, mode %u). "
                      "Rico velocity (%.1f, %.1f, %.1f).",
                      shot.reason ? shot.reason : "unknown", shot.distance, ConfiguredRange(owner), mode,
                      velocity.x, velocity.y, velocity.z);
        Log(message);
        // Fire may run on a worker. Only the controller callback touches FMOD.
        queuedClick.store((std::uint64_t{shot.focus} << 32) | GetTickCount());
    }
    else if (firstShot && Logging() && device)
    {
        const auto range = jc2::PlayerGrappleRange(owner);
        const auto rico = Read<Point>(owner, 0x18c);
        const auto* aim = Read<const BYTE*>(owner, kCharacterAim);
        const float target = useTarget ? shot.distance : aim ? RicoDistance(owner, Read<Point>(aim, kAimPoint)) : -1.0f;
        char message[320];
        std::snprintf(message, sizeof(message),
                      "First grapple mode %u, %s, device target %u. Rico at (%.2f, %.2f, %.2f), velocity (%.1f, %.1f, %.1f), "
                      "target %.1f m, range %.2f m of %.2f m.",
                      mode, useTarget ? "retained aim" : "stock aim", Read<unsigned>(device, 0x44),
                      rico.x, rico.y, rico.z, velocity.x, velocity.y, velocity.z, target,
                      range.live ? *range.live : range.base, range.base * rangeMultiplier);
        Log(message);
        // Follow a stock shot's hook without steering it, so the log shows how far it passed the aim point.
        const float fraction = aim ? Read<float>(aim, 0x18) : 1.0f;
        if (!useTarget && fraction >= 0.0f && fraction < 1.0f)
        {
            Shot watched{owner, device};
            watched.anchor.contact = {Read<Point>(aim, kAimPoint), Read<Point>(aim, 0x0c)};
            watched.distance = target;
            AcquireSRWLockExclusive(&shotLock);
            if (!homingArmed.load())
            {
                homing = {watched, nullptr, now + flight + 500, range.live ? *range.live : range.base, -1.0f, false};
                homingArmed.store(true);
            }
            ReleaseSRWLockExclusive(&shotLock);
        }
    }
}

void ClearPending(const PendingShot& armed)
{
    AcquireSRWLockExclusive(&shotLock);
    if (pending.action == armed.action && pending.started == armed.started)
        pending = {};
    ReleaseSRWLockExclusive(&shotLock);
}

enum class SwimState { Other, Surface, Turning };

SwimState Swimming(unsigned movement)
{
    if (!movement)
        return SwimState::Other;
    if (movement == Read<unsigned>(Address(0x11965b4)) || movement == Read<unsigned>(Address(0x11969b8)))
        return SwimState::Turning;
    if (movement == Read<unsigned>(Address(0x1196f34)) || movement == Read<unsigned>(Address(0x1196bbc)) ||
        movement == Read<unsigned>(Address(0x1196c4c)))
        return SwimState::Surface;
    return SwimState::Other;
}

bool SwimTarget(const BYTE* device, unsigned movement)
{
    return device && !Read<const void*>(device, 0x128) && Read<unsigned>(device, 0x44) &&
           Swimming(movement) != SwimState::Other;
}

// The close-range full-body animation rejects swimmers. JC2 can still fire with the upper body.
bool __fastcall UseUpperBody(const BYTE* character, void*)
{
    const jc2::HandlerScope handler("GrappleAimAssist::UseUpperBody");
    using Native = bool(__thiscall*)(const BYTE*);
    if (reinterpret_cast<Native>(Address(0x88b250))(character))
        return true;
    const auto* owner = LocalPlayer();
    if (!fireEnabled.load() || !owner || character != owner + 0xf0)
        return false;
    if (!SwimTarget(PlayerDevice(owner), MovementState(owner)))
        return false;
    Log("Using the upper-body grapple for a close target while swimming.");
    return true;
}

enum class TurnCue { Native, Wait, Cancel };

TurnCue SwimCue(SwimState state, bool waiting, ULONGLONG age, bool target)
{
    if (!waiting && state != SwimState::Turning)
        return TurnCue::Native;
    if (age >= 450 || state == SwimState::Other)
        return TurnCue::Cancel;
    // The device can lose its aim during a turn. Require a current target once the turn finishes.
    if (state == SwimState::Turning)
        return TurnCue::Wait;
    return target ? TurnCue::Native : TurnCue::Cancel;
}

bool WaitForSwimTurn(void* action, const BYTE* owner, const BYTE* device, ULONGLONG fired, DWORD focus, bool waiting)
{
    if (owner != LocalPlayer() || !device || device != PlayerDevice(owner) || Read<const void*>(device, 0x128))
        return false;
    const auto state = Swimming(MovementState(owner));
    if (!waiting && state != SwimState::Turning)
        return false;
    const auto cue = ActiveFocus(focus)
        ? SwimCue(state, waiting, GetTickCount64() - fired, Read<unsigned>(device, 0x44) != 0)
        : TurnCue::Cancel;
    AcquireSRWLockExclusive(&shotLock);
    const bool current = availability.fired == fired && availability.device == device && availability.StockCue(action, owner);
    if (current)
        availability.turning = cue == TurnCue::Wait;
    ReleaseSRWLockExclusive(&shotLock);
    if (!current)
        return false;
    if (cue == TurnCue::Cancel)
    {
        Write(action, 0x33, BYTE{1});
        Log("Cancelled a grapple after a swim turn timed out or lost its target or focus.");
    }
    else if (!waiting)
        Log("Waiting for Rico to finish turning in the water before firing the grapple.");
    return cue == TurnCue::Wait;
}

bool __fastcall UpdateFire(void* action, void*, const void* reference, void* input, float dt)
{
    const jc2::HandlerScope handler("GrappleAimAssist::UpdateFire");
    using Update = bool(__thiscall*)(void*, const void*, void*, float);
    const auto native = reinterpret_cast<Update>(nextFire);
    if (!fireEnabled.load())
        return native(action, reference, input, dt);
    const auto* interface = reference ? Read<const BYTE*>(reference) : nullptr;
    const auto* owner = interface ? interface - 0xf0 : nullptr;
    if (!owner || shotOwner == owner)
        return native(action, reference, input, dt);

    const auto now = GetTickCount64();
    AcquireSRWLockExclusive(&shotLock);
    if (availability.owner == owner && action && (pending.action == action || Read<BYTE>(action, 0x31)))
        availability.lastGrapple = now;
    const auto armed = pending;
    const bool stockCue = availability.StockCue(action, owner);
    const auto fired = availability.fired;
    const auto* device = availability.device;
    const auto focus = availability.focus;
    const bool waiting = availability.turning;
    ReleaseSRWLockExclusive(&shotLock);
    if (stockCue && WaitForSwimTurn(action, owner, device, fired, focus, waiting))
        return false;
    const auto& shot = armed.target;
    if (armed.action != action || shot.owner != owner)
        return native(action, reference, input, dt);
    const auto* original = Read<const BYTE*>(owner, kCharacterAim);
    if (!original || owner != LocalPlayer() || !ActiveFocus(shot.focus) || Read<BYTE>(action, 0x33) ||
        shot.device != PlayerDevice(owner) || Read<const void*>(shot.device, 0x128) != shot.origin.wire)
    {
        ClearPending(armed);
        return native(action, reference, input, dt);
    }
    const LiveTarget live(shot.anchor.target);
    Contact contact = shot.anchor.contact;
    if (shot.anchor.kind != TargetKind::Geometry)
    {
        Transform transform{};
        if (!live.ReadTransform(transform))
        {
            ClearPending(armed);
            return native(action, reference, input, dt);
        }
        contact = transform.World(contact);
    }

    // The hook fires after its animation cue. Use the target accepted at the trigger press.
    Sensor privateAim;
    std::memcpy(privateAim.data(), original, privateAim.size());
    Write(privateAim.data(), kAimPoint, contact.point);
    Write(privateAim.data(), 0x0c, contact.normal);
    shotOwner = owner;
    shotDevice = shot.device;
    shotAim = privateAim.data();
    shotTarget = &shot;
    shotResolved = false;
    const bool finished = native(action, reference, input, dt);
    if (finished || shotResolved)
        ClearPending(armed);
    shotAim = nullptr;
    shotTarget = nullptr;
    shotDevice = nullptr;
    shotOwner = nullptr;
    return finished;
}

const BYTE* __cdecl ReticleAim(const BYTE* entry)
{
    const jc2::HandlerScope handler("GrappleAimAssist::ReticleAim");
    const auto* stock = Read<const BYTE*>(entry, 0x184);
    reticleRead = stock && stock == frame.sensor;
    return reticleRead && reticleSensor ? reticleSensor : stock;
}

bool AttachPhysicsBody(void* device, const PhysicsAnchor& anchor)
{
    const LiveTarget body(anchor.body);
    if (!body.strong.object)
        return false;
    using Allocate = void*(__cdecl*)(unsigned);
    auto* attachment = reinterpret_cast<Allocate>(Address(0x444ae0))(0x5c);
    if (!attachment)
        return false;

    using Initialize = void*(__thiscall*)(void*);
    using AssignStrong = void*(__thiscall*)(void*, const TargetLink*);
    reinterpret_cast<Initialize>(Address(0x769fd0))(attachment);
    reinterpret_cast<AssignStrong>(Address(0x523240))(attachment, &body.strong);
    Write(attachment, 8, anchor.local.point);
    AssignWeak(reinterpret_cast<TargetLink*>(static_cast<BYTE*>(attachment) + 0x20), anchor.linked.link);
    Write(attachment, 0x30, anchor.local.normal);
    Write(attachment, 0x40, anchor.shape);
    Write(device, 0x214, attachment);
    return true;
}

void __fastcall ResolveGrapple(void* device, void*)
{
    const jc2::HandlerScope handler("GrappleAimAssist::ResolveGrapple");
    using Resolve = void(__thiscall*)(void*);
    const auto resolve = reinterpret_cast<Resolve>(Address(0x76f1d0));
    AcquireSRWLockExclusive(&shotLock);
    if (availability.fired && availability.device == device && !availability.resolved)
        availability.resolved = GetTickCount64();
    ReleaseSRWLockExclusive(&shotLock);
    if (device != shotDevice || !shotTarget)
    {
        resolve(device);
        return;
    }

    if (shotResolved)
        return;
    const auto& anchor = shotTarget->anchor;
    const auto point = Read<Point>(shotAim, kAimPoint);
    reinterpret_cast<Resolve>(Address(0x84cbb0))(device);
    const char* result;
    if (anchor.kind == TargetKind::Geometry)
        result = "Resolved a grapple shot at the retained geometry point.";
    else if (anchor.physicsBody)
        result = AttachPhysicsBody(device, shotTarget->physics)
            ? "Attached a grapple shot to the retained physics body."
            : "The retained physics body was unavailable. Using the world contact for the shot.";
    else
    {
        const SensorTarget target{anchor.target.link, 0, &point};
        const auto sensor = ProbeSensor({point, Read<Point>(shotAim, 0x0c)}, 1.0f, &target);
        resolverSensor = sensor.data();
        resolve(device);
        resolverSensor = nullptr;
        result = Read<const void*>(device, 0x214)
            ? "Attached a grapple shot to the retained character or vehicle."
            : "The retained character or vehicle was unavailable. Using the world contact for the shot.";
    }
    shotResolved = true;
    const auto range = jc2::PlayerGrappleRange(shotTarget->owner);
    AcquireSRWLockExclusive(&shotLock);
    homing = {*shotTarget, nullptr, GetTickCount64() + range.FlightTimeout(), range.live ? *range.live : range.base};
    homingArmed.store(true);
    ReleaseSRWLockExclusive(&shotLock);
    if (Logging())
    {
        char message[200];
        std::snprintf(message, sizeof(message), "%s Launch point (%.2f, %.2f, %.2f), action thread %lu.",
                      result, point.x, point.y, point.z, GetCurrentThreadId());
        Log(message);
    }
}

/// Ends homing for hook and logs how its flight ended.
void FinishHoming(const void* hook, const char* result, float offset)
{
    AcquireSRWLockExclusive(&shotLock);
    const bool current = homingArmed.load() && homing.hook == hook;
    const float distance = homing.shot.distance, range = homing.range;
    const bool steer = homing.steer;
    if (current)
    {
        homing = {};
        homingArmed.store(false);
    }
    ReleaseSRWLockExclusive(&shotLock);
    if (current && Logging())
    {
        char message[200];
        std::snprintf(message, sizeof(message), "Grapple hook %s %.2f m from the %s point. Shot %.1f m, range %.1f m.",
                      result, offset, steer ? "retained" : "stock aim", distance, range);
        Log(message);
    }
}

/// Logs and clears a homing shot whose hook never reached its point.
/// <remarks>Gameplay thread only.</remarks>
void ExpireHoming(ULONGLONG now)
{
    if (!homingArmed.load())
        return;
    AcquireSRWLockExclusive(&shotLock);
    const bool expired = homingArmed.load() && now >= homing.until;
    const auto ended = expired ? homing : Homing{};
    if (expired)
    {
        homing = {};
        homingArmed.store(false);
    }
    ReleaseSRWLockExclusive(&shotLock);
    if (expired && Logging())
    {
        char message[200];
        std::snprintf(message, sizeof(message),
                      "Grapple hook missed the %s point. %s %.2f m, shot %.1f m, range %.1f m.",
                      ended.steer ? "retained" : "stock aim",
                      ended.hook ? "Closest pass" : "No hook flew toward it. Last offset", ended.closest,
                      ended.shot.distance, ended.range);
        Log(message);
    }
}

/// Runs the grapple hook's collision cast and steers a hook passing beside a retained point onto it.
/// <remarks>Replaces the cast in CGrapplingHook's collision step, which reads ray, length and hit back after the call.</remarks>
bool __fastcall HookCast(void* world, void*, const BYTE* hook, Ray* ray, float start, float limit, RayHit* hit,
                         void* collector, int mask, int mode, unsigned group)
{
    const auto cast = reinterpret_cast<Cast>(Address(kCastRay));
    const bool result = cast(world, ray, start, limit, hit, collector, mask, mode, group);
    if (Read<const BYTE*>(hook) != Address(kGrapplingHook))
        return result;
    AcquireSRWLockExclusive(&shotLock);
    if (availability.fired && Read<const BYTE*>(hook, 0xe4) == availability.owner)
        availability.lastHookStep = GetTickCount64();
    ReleaseSRWLockExclusive(&shotLock);
    if (!homingArmed.load())
        return result;
    const jc2::HandlerScope handler("GrappleAimAssist::HookCast");
    AcquireSRWLockShared(&shotLock);
    const bool active = homingArmed.load() && GetTickCount64() < homing.until && (!homing.hook || homing.hook == hook);
    const auto anchor = active ? homing.shot.anchor : Anchor{};
    const float distance = homing.shot.distance;
    const bool steer = homing.steer;
    const auto* shooter = homing.shot.owner;
    ReleaseSRWLockShared(&shotLock);
    Contact target{};
    if (!active || !WorldContact(anchor, target))
        return result;

    // JC2 adds the shooter's velocity to the hook for its first second, which carries it off the aim line.
    const auto inherited = Read<Point>(hook, 0x94);
    const float drift = std::sqrt(grapple::Dot(inherited, inherited)) * std::fmin(1.0f, Read<float>(hook, 0xa4));
    const float tolerance = grapple::HomingTolerance(distance, drift);
    Ray homingRay{};
    float reach{}, lateral{};
    const bool beside = grapple::HomingRay(*ray, limit, target.point, tolerance, homingRay, reach, lateral);
    AcquireSRWLockExclusive(&shotLock);
    const bool claim = steer ? lateral <= tolerance : Read<const BYTE*>(hook, 0xe4) == shooter;
    const bool owned = homingArmed.load() && (homing.hook == hook || (!homing.hook && claim));
    if (owned)
    {
        homing.hook = hook;
        if (homing.closest < 0 || lateral < homing.closest)
            homing.closest = lateral;
    }
    else if (homingArmed.load() && !homing.hook)
        homing.closest = lateral;
    ReleaseSRWLockExclusive(&shotLock);
    if (!owned)
        return result;

    if (hit->fraction >= 0.0f && hit->fraction < 1.0f)
    {
        const auto impact = ray->origin + ray->direction * (start + (limit - start) * hit->fraction);
        const auto offset = impact - target.point;
        FinishHoming(hook, "hit", std::sqrt(grapple::Dot(offset, offset)));
        return result;
    }
    if (!beside || !steer)
        return result;
    const float homingLimit = reach + 2 * grapple::kRetainedSurfaceRadius;
    if (!cast(world, &homingRay, start, homingLimit, hit, collector, mask, mode, group) ||
        !(hit->fraction >= 0.0f && hit->fraction < 1.0f))
        return result;
    hit->fraction = grapple::StepFraction(homingRay, start + (homingLimit - start) * hit->fraction, limit);
    *ray = homingRay;
    FinishHoming(hook, "steered onto a surface after passing", lateral);
    return true;
}

// Passes the hook in ESI to HookCast ahead of the native cast arguments.
__declspec(naked) void HookCollision()
{
    __asm {
        pop eax
        push esi
        push eax
        jmp HookCast
    }
}

const BYTE* __cdecl ResolverAim(const BYTE* entry)
{
    const jc2::HandlerScope handler("GrappleAimAssist::ResolverAim");
    return resolverSensor ? resolverSensor : Read<const BYTE*>(entry, 0x184);
}

const BYTE* __cdecl CharacterAim(const BYTE* owner)
{
    const jc2::HandlerScope handler("GrappleAimAssist::CharacterAim");
    return shotOwner == owner ? shotAim : Read<const BYTE*>(owner, kCharacterAim);
}

// Return past the entire MOV so a suspended thunk can finish after the original bytes are restored.
#define SAVE_AIM_STATE \
        __asm pushfd \
        __asm pushad \
        __asm mov ebp, esp \
        __asm sub esp, 528 \
        __asm and esp, 0xfffffff0 \
        __asm fxsave [esp] \
        __asm cld
#define RESTORE_AIM_STATE(savedOffset) \
        __asm mov [ebp + savedOffset], eax \
        __asm inc dword ptr [ebp + 36] \
        __asm fxrstor [esp] \
        __asm mov esp, ebp \
        __asm popad \
        __asm popfd \
        __asm ret
#define AIM_THUNK(name, select, savedOffset) \
    __declspec(naked) void name() \
    { \
        SAVE_AIM_STATE \
        __asm push esi \
        __asm call select \
        __asm add esp, 4 \
        RESTORE_AIM_STATE(savedOffset) \
    }
AIM_THUNK(ReticleLoad, ReticleAim, 4)
AIM_THUNK(ResolverLoad, ResolverAim, 16)
AIM_THUNK(ShotLoadEax, CharacterAim, 28)
AIM_THUNK(ShotLoadEcx, CharacterAim, 24)
AIM_THUNK(ShotLoadEdx, CharacterAim, 20)
AIM_THUNK(ShotLoadEsi, CharacterAim, 4)
// The upper-body launch caches the full sensor for orientation. Redirect only its final point.
const BYTE* __cdecl LaunchSensor(const BYTE* stock)
{
    return shotAim ? shotAim : stock;
}

__declspec(naked) void UpperBodyPoint()
{
    SAVE_AIM_STATE
    __asm {
        push esi
        call LaunchSensor
        mov [ebp + 4], eax
        fxrstor [esp + 4]
        mov esp, ebp
        popad
        popfd
        add esi, 0x44
        push dword ptr [esp]
        mov dword ptr [esp + 4], 0
        ret
    }
}
#undef AIM_THUNK
#undef RESTORE_AIM_STATE
#undef SAVE_AIM_STATE

using jc2::Patch;
using jc2::HookTiming;

DWORD Relative(const void* from, const void* target)
{
    return reinterpret_cast<DWORD>(target) - (reinterpret_cast<DWORD>(from) + 5);
}

Patch RedirectCall(DWORD va, DWORD target, const void* redirect)
{
    Patch patch{va, redirect, 0xe8, {0xe8}, 5};
    Write(patch.expected.data(), 1, Relative(Address(va), Address(target)));
    return patch;
}

template<size_t Count>
bool WriteGameplayPatches(Patch (&patches)[Count], bool enable, HookTiming& timing)
{
    const jc2::HandlerScope handler("GrappleAimAssist::WriteGameplayPatches");
    return jc2::WriteGameplayPatches(image, patches, enable, timing);
}

auto& GameplayPatches()
{
    using Hook = const void*;
    static Patch patches[]{
        RedirectCall(0x5df8aa, kAimUpdate, reinterpret_cast<Hook>(&ObserveAim)),
        RedirectCall(0x704966, kCastRay, reinterpret_cast<Hook>(&CaptureRay)),
        RedirectCall(0x814758, kCastRay, reinterpret_cast<Hook>(&CaptureRay)),
        RedirectCall(0x75fa53, kGrappleReticle, reinterpret_cast<Hook>(&ShowGrappleReticle)),
        RedirectCall(0xa39b57, 0xa9fb10, reinterpret_cast<Hook>(&PositionGrappleSprite)),
        {0x764d39, reinterpret_cast<Hook>(&ReticleLoad), 0xe8, {0x8b, 0xb6, 0x84, 1, 0, 0}, 6},
        {0x76f242, reinterpret_cast<Hook>(&ResolverLoad), 0xe8, {0x8b, 0x9e, 0x84, 1, 0, 0}, 6},
        RedirectCall(0x61d949, 0x88b250, reinterpret_cast<Hook>(&UseUpperBody)),
        RedirectCall(0x61d9e3, 0x76f1d0, reinterpret_cast<Hook>(&ResolveGrapple)),
        RedirectCall(0x61de4b, 0x76f1d0, reinterpret_cast<Hook>(&ResolveGrapple)),
        RedirectCall(0x61e009, 0x76f1d0, reinterpret_cast<Hook>(&ResolveGrapple)),
        RedirectCall(0x61e197, 0x76f1d0, reinterpret_cast<Hook>(&ResolveGrapple)),
        RedirectCall(kHookCollision, kCastRay, reinterpret_cast<Hook>(&HookCollision)),
        RedirectCall(kFinishRange, kSetHookRange, reinterpret_cast<Hook>(&FinishHookRange)),
        RedirectCall(0x841536, 0x779470, reinterpret_cast<Hook>(&WireDistance)),
        {0x61d71f, reinterpret_cast<Hook>(&ShotLoadEdx), 0xe8, {0x8b, 0x96, 0x34, 0x0a, 0, 0}, 6},
        {0x61d771, reinterpret_cast<Hook>(&ShotLoadEax), 0xe8, {0x8b, 0x86, 0x34, 0x0a, 0, 0}, 6},
        {0x61d8a4, reinterpret_cast<Hook>(&ShotLoadEax), 0xe8, {0x8b, 0x86, 0x34, 0x0a, 0, 0}, 6},
        {0x61d9e8, reinterpret_cast<Hook>(&ShotLoadEcx), 0xe8, {0x8b, 0x8e, 0x34, 0x0a, 0, 0}, 6},
        {0x61da12, reinterpret_cast<Hook>(&ShotLoadEsi), 0xe8, {0x8b, 0xb6, 0x34, 0x0a, 0, 0}, 6},
        // The orientation path at 0x61dabb writes sensor+0x47c. It needs the full native sensor.
        {0x61de65, reinterpret_cast<Hook>(&UpperBodyPoint), 0xe8, {0x6a, 0, 0x83, 0xc6, 0x44}, 5},
        {0x61e031, reinterpret_cast<Hook>(&ShotLoadEax), 0xe8, {0x8b, 0x86, 0x34, 0x0a, 0, 0}, 6},
        {0x61e19c, reinterpret_cast<Hook>(&ShotLoadEax), 0xe8, {0x8b, 0x86, 0x34, 0x0a, 0, 0}, 6},
        {0x61e1c6, reinterpret_cast<Hook>(&ShotLoadEsi), 0xe8, {0x8b, 0xb6, 0x34, 0x0a, 0, 0}, 6},
    };
    return patches;
}

bool SetGameplayHooks(bool enable, HookTiming* sample = nullptr)
{
    const jc2::HandlerScope handler(enable ? "GrappleAimAssist::InstallHooks" : "GrappleAimAssist::RemoveHooks");
    auto& patches = GameplayPatches();
    const auto started = std::chrono::steady_clock::now();
    HookTiming timing;
    const bool ready = WriteGameplayPatches(patches, enable, timing);
    if (sample)
        *sample = timing;
    if (Logging())
    {
        char message[320];
        const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - started;
        std::snprintf(message, sizeof(message), "Grapple hook %s %s in %.2f ms. %zu threads. Stage times in ms: "
                      "snapshot %.2f, enumerate %.2f, pause %.2f, contexts %.2f, write %.2f, resume %.2f.",
                      enable ? "installation" : "removal", ready ? "completed" : "failed", elapsed.count(),
                      timing.threads, timing.snapshot, timing.enumerate, timing.pause, timing.contexts, timing.write, timing.resume);
        Log(message);
    }
    return ready;
}

bool AttachFireCallbacks()
{
    if (nextFire)
        return true;
    auto** start = reinterpret_cast<void**>(Address(kFireStartSlot));
    auto** update = reinterpret_cast<void**>(Address(kFireUpdateSlot));
    auto* const first = *start;
    auto* const tick = *update;
    if (!first || !tick)
        return false;
    nextFireStart = first;
    nextFire = tick;
    if (jc2::ReplaceCallback(start, first, reinterpret_cast<void*>(&StartFire)))
    {
        if (jc2::ReplaceCallback(update, tick, reinterpret_cast<void*>(&UpdateFire)))
            return true;
        jc2::ReplaceCallback(start, reinterpret_cast<void*>(&StartFire), first);
    }
    nextFire = nullptr;
    return false;
}

HWND gameplayWindow;
bool gameplayHooks;
std::atomic<bool> heldByScheduler{true};
bool resetBeforeRearming;
ULONGLONG rearmAfter;
unsigned rearmAttempts;

void SuspendGameplayHooks(bool menu = false)
{
    TrackPlayer(nullptr, nullptr);
    fireEnabled.store(false);
    queuedClick.store(0);
    resetBeforeRearming = true;
    rearmAfter = GetTickCount64() + 500;
    rearmAttempts = 0;
    if (!gameplayHooks)
        return;
    for (unsigned attempt = 0; attempt < 3; ++attempt)
    {
        if (SetGameplayHooks(false))
        {
            gameplayHooks = false;
            Log(menu ? "Restored stock grapple instructions while assist is inactive." :
                       "Restored stock grapple instructions before the window transition.");
            return;
        }
        Sleep(0);
    }
    Log("Could not restore stock grapple instructions during a transition.");
}

bool PauseAssist()
{
    heldByScheduler = true;
    StopStep();
    SuspendGameplayHooks(true);
    ResetAim();
    return !gameplayHooks;
}

/// Reads the saved settings into the live values.
void ReadSettings(const wchar_t* ini)
{
    pluginLog.Enable(jc2::logging::Enabled(ini, L"GrappleAimAssist"));
    wchar_t value[32];
    GetPrivateProfileStringW(L"GrappleAimAssist", L"RangeMultiplier", L"1.5", value, ARRAYSIZE(value), ini);
    wchar_t* separator{};
    const auto range = std::wcstof(value, &separator);
    rangeMultiplier = *separator == L'\0' ? grapple::RangeMultiplier(range) : 1.0f;
    clickOnMiss = GetPrivateProfileIntW(L"GrappleAimAssist", L"ClickOnMiss", 1, ini) != 0 && *audioArchive;
    stepOver = GetPrivateProfileIntW(L"GrappleAimAssist", L"StepOver", 1, ini) != 0;
    const auto scale = [&](const wchar_t* key, bool canTurnOff) {
        GetPrivateProfileStringW(L"GrappleAimAssist", key, L"Normal", value, ARRAYSIZE(value), ini);
        if (_wcsicmp(value, L"Half") == 0)
            return 0.5f;
        if (_wcsicmp(value, L"Double") == 0)
            return 2.0f;
        return canTurnOff && _wcsicmp(value, L"Off") == 0 ? 0.0f : 1.0f;
    };
    generalScale = scale(L"GeneralMargin", false);
    flickScale = scale(L"FlickMargin", true);
    allowedTargets[0] = GetPrivateProfileIntW(L"GrappleAimAssist", L"Geometry", 1, ini) != 0;
    allowedTargets[1] = GetPrivateProfileIntW(L"GrappleAimAssist", L"Objects", 1, ini) != 0;
    allowedTargets[2] = GetPrivateProfileIntW(L"GrappleAimAssist", L"Vehicles", 1, ini) != 0;
}

/// Re-reads the saved settings after a Mods menu save.
/// <remarks>Gameplay resume callback only, while the assist is paused.</remarks>
void RefreshSettings()
{
    wchar_t ini[MAX_PATH];
    if (!liveSettings.Changed() || !jc2::GameSettingsPath(ini, "jc2.grapple-aim-assist", L"JC2GrappleAimAssist.ini"))
        return;
    ReadSettings(ini);
    if (!stepOver)
        StopStep();
    if (!clickOnMiss)
        queuedClick.store(0);
    constexpr const wchar_t* targetNames[]{L"off", L"on"};
    char message[256];
    std::snprintf(message, sizeof(message),
                  "Applied saved settings: range x%.1f, click on miss %ls, step over %ls, general margin x%.1f, flick margin x%.2f, "
                  "geometry %ls, objects %ls, vehicles %ls.",
                  rangeMultiplier.load(), targetNames[clickOnMiss.load()], targetNames[stepOver.load()], generalScale.load(),
                  flickScale.load(), targetNames[allowedTargets[0].load()], targetNames[allowedTargets[1].load()],
                  targetNames[allowedTargets[2].load()]);
    Log(message);
}

bool ResumeAssist()
{
    RefreshSettings();
    // Let the native controller run once before testing availability.
    heldByScheduler = false;
    return true;
}

bool StartAssist()
{
    if (!jc2::WatchGameplay("GrappleAimAssist", PauseAssist, ResumeAssist, Logging() ? pluginLog.Path() : nullptr))
        return false;
    return ResumeAssist();
}

bool CheckGameplay(const jc2::GameplayState& state)
{
    // A busy worker may have prevented restoration during the transition.
    if (gameplayHooks && resetBeforeRearming)
    {
        if (GetTickCount64() >= rearmAfter)
            SuspendGameplayHooks(true);
        return false;
    }
    if (state.Interactive())
        return state.advancing;
    if (gameplayHooks)
    {
        char message[128];
        std::snprintf(message, sizeof(message), "Leaving gameplay. HUD %u, pending %u, input %u, paused %u.",
                      state.hud, state.pending, state.context, unsigned(state.paused));
        Log(message);
        SuspendGameplayHooks(true);
        ResetAim();
    }
    return false;
}

bool CheckAvailability()
{
    AcquireSRWLockShared(&shotLock);
    const auto now = GetTickCount64();
    const bool ready = availability.Ready(now);
    const bool inProgress = availability.InProgress(now);
    const bool recovering = availability.Recovering(now);
    const bool clearPending = !inProgress && pending.action;
    ReleaseSRWLockShared(&shotLock);
    if (ready)
        return true;
    // Native availability can change between frames. Each hook already checks its local shot or aim state.
    if (frame.owner || hudSnagged.load() || (clearPending && (inProgress || recovering || !queuedClick.load())))
        ResetAim(inProgress);
    return false;
}

bool WindowTransition(UINT message, WPARAM state)
{
    return (message == WM_ACTIVATEAPP && !state) || (message == WM_ACTIVATE && LOWORD(state) == WA_INACTIVE) ||
           message == WM_KILLFOCUS || message == WM_SIZE || message == WM_DISPLAYCHANGE || message == WM_NCDESTROY;
}

bool __cdecl WatchGameplayWindow(const MSG* message)
{
    // The controller can stop ticking while the PDA owns input.
    if (!message)
    {
        WatchFocus(InForeground());
        if (OnGameplayThread() && gameplayWindow && gameplayHooks && CheckGameplay(jc2::ReadGameplayState(image)))
            CheckAvailability();
        return true;
    }
    if (!OnGameplayThread() || !gameplayWindow || message->hwnd != gameplayWindow ||
        !WindowTransition(message->message, message->wParam))
        return true;
    WatchFocus(false);
    StopStep();
    SuspendGameplayHooks();
    if (message->message == WM_NCDESTROY)
        gameplayWindow = nullptr;
    return true;
}

void __fastcall AfterPlayerAim(void* controller, void*)
{
    const jc2::HandlerScope handler("GrappleAimAssist::AfterPlayerAim");
    const auto next = nextPlayerAim.load();
    const DWORD thread = GetCurrentThreadId();
    const DWORD attachedThread = gameplayThread.load();
    if (heldByScheduler || (attachedThread && attachedThread != thread))
    {
        next(controller);
        return;
    }
    if (OnGameplayThread() && gameplayHooks)
    {
        if (!InForeground())
            SuspendGameplayHooks();
        else if (CheckGameplay(jc2::ReadGameplayState(image)))
        {
            if (queuedClick.load() && clickOnMiss)
                PlayQueuedClick(focusEpoch.load());
            CheckAvailability();
        }
    }
    next(controller);
    if (heldByScheduler)
        return;
    ExpireHoming(GetTickCount64());

    const auto* owner = LocalPlayer();
    if (owner && Read<const BYTE*>(controller, 0x40) != owner)
        return;
    const auto* device = PlayerDevice(owner);
    const auto focus = focusEpoch.load();
    const auto state = jc2::ReadGameplayState(image);
    if (!device || !ActiveFocus(focus) || !state.Interactive())
    {
        StopStep();
        TrackPlayer(nullptr, nullptr);
        if (gameplayHooks && !resetBeforeRearming)
        {
            SuspendGameplayHooks(true);
            ResetAim();
        }
        return;
    }
    if (!CheckGameplay(state))
        return;
    if (!gameplayWindow)
    {
        const HWND foreground = GetForegroundWindow();
        const HWND window = foreground ? GetAncestor(foreground, GA_ROOT) : nullptr;
        if (!window || GetWindowThreadProcessId(window, nullptr) != thread)
            return;
        gameplayThread.store(thread);
        gameplayWindow = window;
    }
    if (!OnGameplayThread())
        return;
    if (!nextCanFire.load())
    {
        if (!AttachAvailability())
        {
            nextCanFire.store(nullptr);
            static bool reported{};
            if (!reported)
                Log("Could not observe grapple availability. Keeping stock aim.");
            reported = true;
            return;
        }
        Log("Waiting for JC2 to allow a grapple for Rico.");
    }
    TrackPlayer(owner, device, Read<const void*>(device, 0x128) != nullptr, MovementState(owner));
    if (stepOver)
        TryStepOver(owner, device);
    if (Logging())
        TraceGrapple(owner, device, gameplayHooks);
    if (gameplayHooks && clickOnMiss)
        PlayQueuedClick(focus);
    if (!CheckAvailability() || gameplayHooks || GetTickCount64() < rearmAfter || rearmAttempts >= 3)
        return;

    // The first resumed gameplay update has completed with the original instructions.
    if (resetBeforeRearming)
    {
        ResetAim();
        resetBeforeRearming = false;
    }
    if (AttachFireCallbacks() && SetGameplayHooks(true))
    {
        gameplayHooks = true;
        fireEnabled.store(true);
        char message[96];
        std::snprintf(message, sizeof(message), "JC2 allowed grapple. Grapple Aim Assist armed on thread %lu.", thread);
        Log(message);
    }
    else
    {
        ++rearmAttempts;
        rearmAfter = GetTickCount64() + 500;
        Log("Grapple Aim Assist could not install its native hooks.");
    }
}

/// <summary>Returns true when the flight plugins have joined the player aim callback, or none are loaded.</summary>
bool PreferredAim(const void* aim)
{
    using FlightQuery = const void* const* (__cdecl*)();
    bool flightWaiting = false;
    for (const auto* name : {L"Wingsuit.asi", L"ParachuteImprovements.asi"})
    {
        const auto module = GetModuleHandleW(name);
        const auto query = module ? reinterpret_cast<FlightQuery>(GetProcAddress(module, "JC2GetFlightHooksV1")) : nullptr;
        const auto* hooks = query ? query() : nullptr;
        if (hooks && *hooks == aim)
            return true;
        flightWaiting |= hooks != nullptr;
    }
    return !flightWaiting;
}

const BYTE* ReadyPlayer()
{
    __try
    {
        const auto* owner = LocalPlayer();
        return PlayerDevice(owner) ? owner : nullptr;
    }
    __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION || GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
    {
        return nullptr;
    }
}

bool WaitForPlayer()
{
    static const BYTE* previousOwner{};
    static void* previousAim{};
    static ULONGLONG liveSince{};
    const auto* owner = ReadyPlayer();
    auto* aim = Read<void*>(Address(kPlayerAimSlot));
    if (owner && owner == previousOwner && aim && aim == previousAim)
    {
        if (!liveSince)
            liveSince = GetTickCount64();
        // Join after the flight plugins when they are loaded, then chain to whatever holds the slot.
        const bool late = GetTickCount64() - liveSince > 5000;
        if (PreferredAim(aim) || late)
        {
            nextPlayerAim.store(reinterpret_cast<PlayerAim>(aim));
            if (jc2::ReplaceCallback(reinterpret_cast<void**>(Address(kPlayerAimSlot)), aim, reinterpret_cast<void*>(&AfterPlayerAim)))
            {
                if (late)
                    Log("The flight callbacks did not join the player aim callback within 5 s. Chained to the current callback.");
                return false;
            }
        }
    }
    else
    {
        liveSince = 0;
    }
    previousOwner = owner;
    previousAim = aim;
    return true;
}
}

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    if (InterlockedExchange(&initialized, 1))
        return;
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path))
        return;
    auto* end = std::wcsrchr(path, L'\\');
    if (!end)
        return;
    end[1] = L'\0';
    wchar_t logPath[MAX_PATH];
    if (swprintf_s(logPath, L"%lsGrappleAimAssist.log", path) < 0 ||
        swprintf_s(audioArchive, L"%lsarchives_win32\\pc0.arc", path) < 0)
        return;
    wchar_t ini[MAX_PATH];
    if (!jc2::GameSettingsPath(ini, "jc2.grapple-aim-assist", L"JC2GrappleAimAssist.ini"))
        return;
    pluginLog.Begin(logPath, jc2::logging::Enabled(ini, L"GrappleAimAssist"));
    ReadSettings(ini);

    image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    const auto schedule = jc2::WorkerScheduler();
    if (!jc2::GetAudio() || !schedule || !jc2::WatchWindow("GrappleAimAssist::WatchGameplayWindow", WatchGameplayWindow, 25) ||
        !schedule("GrappleAimAssist::WaitForPlayer", WaitForPlayer, 50) ||
        !jc2::QueueStartup("GrappleAimAssist::Install", StartAssist, Logging() ? pluginLog.Path() : nullptr))
    {
        Log("Grapple Aim Assist requires Asset Composition 0.7.18 or later.");
        return;
    }
    Log("Grapple Aim Assist is waiting for the live player controller.");
}
