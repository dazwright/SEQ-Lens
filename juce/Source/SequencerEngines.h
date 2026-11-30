#pragma once

#include <juce_core/juce_core.h>
#include "ScaleQuantizer.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace dazcorp {

struct RicochetLayout
{
    static constexpr float minX  = 0.095f;
    static constexpr float maxX  = 0.905f;
    static constexpr float minY  = 0.145f;
    static constexpr float maxY  = 0.855f;
    static constexpr float spanX = maxX - minX;
    static constexpr float spanY = maxY - minY;

    static float computeWallKeyPitchNorm(int keyIdx, int keyCount, int orderMode) noexcept
    {
        if (keyCount <= 1)
            return 0.0f;
        if (orderMode == 1)
            return static_cast<float>(keyCount - 1 - keyIdx) / static_cast<float>(keyCount - 1);
        if (orderMode == 2)
            return std::abs(static_cast<float>(keyIdx) - static_cast<float>(keyCount - 1) * 0.5f)
                 / std::max(0.5f, static_cast<float>(keyCount - 1) * 0.5f);
        return static_cast<float>(keyIdx) / static_cast<float>(keyCount - 1);
    }
};

enum class SequencerEngineType : int
{
    ReneCartesian = 0,     // Magnetar Matrix — Cartesian Orbit
    MarblesGravity,        // Galton Cascade — Gravity Pins
    TuringOrbit,           // Flywheel Register — 16-Bit Rotor
    RozetaPendulum,        // Bifilar Pendulum — Double Arm
    WotjaDrift,            // Constellation Drift — Gravity Wells
    SQ64Kinetic,           // Ballistic Rails — 4-Track Kinetic
    PlayChanceGrid,        // Ripple Membrane — Wave Tank
    HapaxVector,           // Lissajous Ribbon — Vector Spline
    T1Euclidean,           // Planetary Gears — Euclidean Rings
    StochasMarkov,         // Markov Web — Chance Network
    RicochetChamber,       // Ricochet Chamber — 4-Wall Perimeter Keyboard
    Count
};

struct WallKeyboardConfig
{
    bool enabled = true;
    int octaveOffset = 0;   // -2..+2 relative to Base Octave
    int orderMode = 0;      // 0 = Asc, 1 = Desc, 2 = Center-Out
    uint16_t keyMask = 0xFFFFu;
};

enum class LogicGateMode : int
{
    Off = 0,
    And,
    Or,
    Xor
};

enum class GateTriggerType : int
{
    Single = 0,
    Multiple,
    Hold
};

struct SequencerTrigger
{
    bool fired = false;
    float pitchNormalized = 0.5f;   // [0..1] fed into ScaleQuantizer
    int octaveOffset = 0;           // Per-wall octave offset (Ricochet Chamber)
    float velocityMod = 0.0f;       // [-0.5..+0.5] dynamic physics impact modifier
    bool accentHint = false;
    bool glideHint = false;
    int ratchetHint = 1;
    bool bitA = false;              // Primary bit stream for boolean logic
    bool bitB = false;              // Secondary bit stream for boolean logic
};

struct VisualParticle
{
    float x = 0.5f;
    float y = 0.5f;
    float vx = 0.0f;
    float vy = 0.0f;
    float energy = 0.0f;
    float radius = 0.03f;
    int state = 0;
};

struct VisualSnapshot
{
    static constexpr size_t kMaxParticles = 24;
    static constexpr size_t kMaxCells = 16;

    int engineIndex = 0;
    float phase = 0.0f;
    float hapaxPhaseB = 1.2f;
    float secondaryPhase = 0.0f;
    uint16_t shiftRegisterBits = 0xACE1;
    float turingFlipFlash = 0.0f;
    int activeIndex = 0;
    int particleCount = 0;
    std::array<VisualParticle, kMaxParticles> particles {};
    std::array<float, kMaxCells> cellValues {};
    std::array<float, kMaxCells> cellFlash {};
    std::array<float, kMaxCells> waveHeight {};
    float pendulumAngle1 = 0.0f;
    float pendulumAngle2 = 0.0f;
    std::array<float, 6> attractorX {};
    std::array<float, 6> attractorY {};
    std::array<float, 4> sqPos {};
    std::array<float, 4> sqFlash {};
    std::array<float, 3> gearAngles { 0.0f, 0.0f, 0.0f };
    std::array<int, 3> gearPulses { 5, 7, 11 };
    std::array<float, 3> gearFlash { 0.0f, 0.0f, 0.0f };
    int markovNode = 0;
    int markovTarget = 2;
    float markovLerp = 0.0f;
    std::array<std::array<float, 16>, 4> wallKeyFlash {};
    std::array<WallKeyboardConfig, 4> wallConfigs {};
    int wallKeyCount = 8;
    bool lastBitA = false;
    bool lastBitB = false;
    bool lastLogicOut = false;
};

struct PhysicsParameters
{
    float gravity = 0.55f;          // [0..1]
    float friction = 0.18f;         // [0..1]
    float chaos = 0.35f;            // [0..1]
    float mutationRate = 0.2f;      // [0..1]
    int noteCount = 8;              // [1..16]
    LogicGateMode logicMode = LogicGateMode::Off;
    GateTriggerType gateType = GateTriggerType::Multiple;
};

struct EngineSimState
{
    SequencerEngineType activeEngine = SequencerEngineType::ReneCartesian;
    uint32_t prngState = 0x5E01E45u;

    std::array<float, 16> gridPitch {};
    std::array<VisualParticle, VisualSnapshot::kMaxParticles> bodies {};
    int activeBodyCount = 0;

    float reneX = 0.5f, reneY = 0.5f, reneVx = 0.42f, reneVy = 0.31f;
    int reneLastCell = -1;

    std::array<float, 16> marblesMemory {};
    int marblesMemIdx = 0;

    uint16_t turingReg = 0xB4A9;
    float turingAngle = 0.0f;
    float turingOmega = 1.8f;

    float theta1 = 1.65f, theta2 = 2.15f;
    float omega1 = 0.35f, omega2 = -0.45f;
    float lastCrossSign = 1.0f;

    std::array<float, 4> sqPos { 0.1f, 0.35f, 0.6f, 0.85f };
    std::array<float, 4> sqVel { 0.55f, -0.72f, 0.48f, -0.63f };

    std::array<float, 16> waveHeight {};
    std::array<float, 16> waveVel {};

    float hapaxPhaseA = 0.0f;
    float hapaxPhaseB = 1.2f;

    std::array<float, 3> gearAngle { 0.0f, 0.0f, 0.0f };
    std::array<int, 3> gearPulses { 5, 7, 11 };
    int t1Step = 0;

    int markovNode = 0;
    float markovLerp = 0.0f;
    int markovTarget = 2;

    std::array<VisualParticle, 3> ricochetBalls {};
    std::array<WallKeyboardConfig, 4> wallConfigs {};

    bool prevLogicState = false;
    bool collisionTriggerPending = false;
    float collisionPitchNorm = 0.5f;
    int collisionOctaveOffset = 0;
    float collisionVelMod = 0.0f;
    bool collisionAccent = false;
    bool collisionGlide = false;
    int stepCounter = 0;
};

class SequencerEngineBank
{
public:
    SequencerEngineBank();

    static juce::StringArray getEngineNames();

    void resetAll();
    void setEngine(SequencerEngineType type);
    SequencerEngineType getEngine() const noexcept { return activeEngine; }

    /** Advances physics continuously at control/sub-block rate (dt in seconds). */
    void stepPhysics(float dtSeconds, float speedScale, const PhysicsParameters& params);

    /** Evaluates clock tick or physics collision and returns a trigger with pitch & bit streams. */
    SequencerTrigger evaluateStep(const PhysicsParameters& params, bool clockTickOccurred);

    /** Applies an interactive impulse synchronously (audio thread). */
    void injectImpulse(float normX, float normY);

    /** Thread-safe UI impulse queue drained by the audio thread in stepPhysics(). */
    void queueImpulse(float normX, float normY) noexcept
    {
        pendingImpulseX.store(normX, std::memory_order_relaxed);
        pendingImpulseY.store(normY, std::memory_order_relaxed);
        pendingImpulseReady.store(true, std::memory_order_release);
    }

    /** Controls whether VisualSnapshot double-buffer copies are emitted (disable for lookahead scratch instances). */
    void setVisualPublishingEnabled(bool enabled) noexcept { publishVisualsEnabled = enabled; }

    /** Copies latest thread-safe snapshot for the 60fps UI lens. */
    VisualSnapshot getVisualSnapshot() const;

    /** Captures and restores POD physics state for zero-allocation GUI lookahead simulation. */
    EngineSimState captureSimState() const noexcept;
    void restoreSimState(const EngineSimState& state) noexcept;

    /** Configures one of the 4 perimeter walls (0=Top, 1=Right, 2=Bottom, 3=Left). */
    void setWallConfig(int wallIndex, bool enabled, int octaveOffset, int orderMode) noexcept;
    void toggleWallKey(int wallIndex, int keyIndex) noexcept;
    void setWallKeyMask(int wallIndex, uint16_t mask) noexcept;

private:
    float nextRandFloat() noexcept;
    int nextRandInt(int upperExclusive) noexcept;
    void applyPendingImpulse() noexcept;
    void consumePendingCollision(SequencerTrigger& out, bool& bitA, bool& bitB) noexcept;

    void initTables();
    bool applyBooleanLogic(bool bitA, bool bitB, LogicGateMode mode, GateTriggerType gateType, bool& shouldHold);

    void stepRene(float dt, const PhysicsParameters& p);
    void stepMarbles(float dt, const PhysicsParameters& p);
    void stepTuring(float dt, const PhysicsParameters& p);
    void stepRozeta(float dt, const PhysicsParameters& p);
    void stepWotja(float dt, const PhysicsParameters& p);
    void stepSQ64(float dt, const PhysicsParameters& p);
    void stepPlayGrid(float dt, const PhysicsParameters& p);
    void stepHapax(float dt, const PhysicsParameters& p);
    void stepT1(float dt, const PhysicsParameters& p);
    void stepStochas(float dt, const PhysicsParameters& p);
    void stepRicochet(float dt, const PhysicsParameters& p);

    SequencerEngineType activeEngine = SequencerEngineType::ReneCartesian;
    uint32_t prngState = 0x5E01E45u;

    // Shared internal physics states for all 10 engines
    std::array<float, 16> gridPitch {};
    std::array<float, 16> gridFlash {};
    std::array<VisualParticle, VisualSnapshot::kMaxParticles> bodies {};
    int activeBodyCount = 0;

    // René 2D spring-magnetic cursor
    float reneX = 0.5f, reneY = 0.5f, reneVx = 0.42f, reneVy = 0.31f;
    int reneLastCell = -1;

    // Marbles Galton memory & balls
    std::array<float, 16> marblesMemory {};
    int marblesMemIdx = 0;

    // Turing shift register flywheel
    uint16_t turingReg = 0xB4A9;
    float turingAngle = 0.0f;
    float turingOmega = 1.8f;
    float turingFlipFlash = 0.0f;

    // Rozeta double pendulum state
    float theta1 = 1.65f, theta2 = 2.15f;
    float omega1 = 0.35f, omega2 = -0.45f;
    float lastCrossSign = 1.0f;

    // Wotja attractor coordinates
    std::array<float, 6> attractorX { 0.22f, 0.50f, 0.78f, 0.32f, 0.68f, 0.50f };
    std::array<float, 6> attractorY { 0.28f, 0.20f, 0.30f, 0.74f, 0.72f, 0.50f };

    // SQ-64 4-lane ballistic runners
    std::array<float, 4> sqPos { 0.1f, 0.35f, 0.6f, 0.85f };
    std::array<float, 4> sqVel { 0.55f, -0.72f, 0.48f, -0.63f };
    std::array<float, 4> sqFlash { 0.0f, 0.0f, 0.0f, 0.0f };

    // Play Chance Grid wave ripples
    std::array<float, 16> waveHeight {};
    std::array<float, 16> waveVel {};

    // Hapax vector Lissajous spring phase
    float hapaxPhaseA = 0.0f;
    float hapaxPhaseB = 1.2f;

    // T-1 Euclidean concentric gears
    std::array<float, 3> gearAngle { 0.0f, 0.0f, 0.0f };
    std::array<int, 3> gearPulses { 5, 7, 11 };
    std::array<float, 3> gearFlash { 0.0f, 0.0f, 0.0f };
    int t1Step = 0;

    // Stochas Markov transition state
    int markovNode = 0;
    float markovLerp = 0.0f;
    int markovTarget = 2;

    // Ricochet Chamber 4-wall customizable keyboard state
    std::array<VisualParticle, 3> ricochetBalls {};
    std::array<std::array<float, 16>, 4> wallKeyFlash {};
    std::array<WallKeyboardConfig, 4> wallConfigs {
        WallKeyboardConfig { true,  1, 0, 0xFFFFu }, // Top
        WallKeyboardConfig { true,  0, 1, 0xFFFFu }, // Right
        WallKeyboardConfig { true, -1, 0, 0xFFFFu }, // Bottom
        WallKeyboardConfig { true,  0, 0, 0xFFFFu }  // Left
    };
    std::array<std::atomic<uint16_t>, 4> wallKeyMasks {};
    int lastWallKeyCount = 8;

    // Logic gate memory & pending collision event
    bool prevLogicState = false;
    bool collisionTriggerPending = false;
    float collisionPitchNorm = 0.5f;
    int collisionOctaveOffset = 0;
    float collisionVelMod = 0.0f;
    bool collisionAccent = false;
    bool collisionGlide = false;
    int stepCounter = 0;

    // Lock-free UI-to-audio impulse handoff
    std::atomic<bool> pendingImpulseReady { false };
    std::atomic<float> pendingImpulseX { 0.5f };
    std::atomic<float> pendingImpulseY { 0.5f };

    // Double-buffered snapshot for lock-free UI reads
    bool publishVisualsEnabled = true;
    float visualPublishAccumSec = 0.0f;
    VisualSnapshot snapshots[2];
    std::atomic<int> activeSnapshotIndex { 0 };
    void publishSnapshot(bool bitA, bool bitB, bool logicOut);
};

} // namespace dazcorp
