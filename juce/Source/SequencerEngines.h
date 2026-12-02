/**
 * @file SequencerEngines.h
 * @brief Declarations for all 11 real-time physics-driven MIDI sequencer engines
 *        in SEQ Lens, their POD simulation state, and lock-free UI snapshot types.
 *
 * All simulation and trigger evaluation methods are allocation-free so they can
 * run inside the JUCE audio thread (`processBlock`) as well as inside a cloned
 * scratch instance for lookahead piano-roll prediction.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#pragma once

#include <juce_core/juce_core.h>
#include "ScaleQuantizer.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace dazcorp {

/**
 * Shared normalized [0..1] geometry constants and key-ordering math for the
 * Ricochet Chamber 4-wall perimeter keyboard.
 */
struct RicochetLayout
{
    static constexpr float minX  = 0.095f;
    static constexpr float maxX  = 0.905f;
    static constexpr float minY  = 0.145f;
    static constexpr float maxY  = 0.855f;
    static constexpr float spanX = maxX - minX;
    static constexpr float spanY = maxY - minY;

    /**
     * Converts a 0-based wall key index into a normalized [0..1] pitch scalar
     * according to the wall's ordering mode (0 = Ascending, 1 = Descending, 2 = Center-Out).
     */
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

/**
 * Enumerates the 11 physics-based generative MIDI engines in SEQ Lens.
 * Integer values correspond directly to the APVTS "engineType" choice index.
 */
enum class SequencerEngineType : int
{
    VectorPlane = 0,       ///< 4x4 Cartesian pitch matrix traversed by a spring-orbital cursor
    GaltonDrop,            ///< Gravity-fed spheres cascading through Galton pegs into pitch bins
    FlywheelRegister,      ///< 16-bit rotating shift-register flywheel with probabilistic bit flips
    DoublePendulum,        ///< Coupled Lagrangian double pendulum crossing a meridian trigger plane
    GravityFlock,          ///< 8-particle harmonic orbital swarm orbiting 6 gravity attractors
    BallisticRails,        ///< 4 horizontal kinetic lanes bouncing between mirrored wall bumpers
    RippleTank,            ///< 4x4 coupled 2D spring wave membrane generating ripple harmonics
    LissajousLoom,         ///< Dual-phase Lissajous harmonic spline weaving continuous melodic ribbons
    PlanetaryGears,        ///< 3 concentric counter-rotating Euclidean pulse gear rings
    MarkovWeb,             ///< 8-node probabilistic Markov state-transition graph
    RicochetChamber,       ///< 3 elastic balls ricocheting off 4 customizable perimeter keyboards
    Count
};

/** Per-wall configuration for the Ricochet Chamber perimeter keyboard. */
struct WallKeyboardConfig
{
    bool enabled = true;        ///< Mute/unmute note triggers along this wall
    int octaveOffset = 0;       ///< Octave transpose (-2..+2) relative to Base Octave
    int orderMode = 0;          ///< 0 = Ascending, 1 = Descending, 2 = Center-Out
    uint16_t keyMask = 0xFFFFu; ///< Bitmask of active keys along this wall (up to 16 keys)
};

/** Boolean gate logic applied to each engine's primary (Bit A) and secondary (Bit B) streams. */
enum class LogicGateMode : int
{
    Off = 0, ///< Pass Bit A directly
    And,     ///< Fire only when both Bit A and Bit B are high
    Or,      ///< Fire when either Bit A or Bit B is high
    Xor      ///< Fire when Bit A and Bit B differ
};

/** Controls how consecutive high gate states trigger outgoing MIDI notes. */
enum class GateTriggerType : int
{
    Single = 0, ///< Rising-edge only (ignores consecutive high steps)
    Multiple,   ///< Retriggers on every high step
    Hold        ///< Rising-edge trigger with legato hold/glide on sustained high steps
};

/** Result produced by `SequencerEngineBank::evaluateStep` for a single step or collision. */
struct SequencerTrigger
{
    bool fired = false;             ///< True when the boolean gate allows a MIDI note to trigger
    float pitchNormalized = 0.5f;   ///< Normalized [0..1] pitch value fed into the quantizer
    int octaveOffset = 0;           ///< Per-wall octave offset (used by Ricochet Chamber)
    float velocityMod = 0.0f;       ///< [-0.5..+0.5] physics impact velocity modifier
    bool accentHint = false;        ///< Engine-driven accent flag (high impact / downbeat)
    bool glideHint = false;         ///< Engine-driven legato/portamento hint
    int ratchetHint = 1;            ///< Engine-suggested rapid retrigger multiplier (1..4)
    bool bitA = false;              ///< Primary boolean stream (displayed on GUI logic LEDs)
    bool bitB = false;              ///< Secondary boolean stream (displayed on GUI logic LEDs)
};

/** Generic particle record used by both the physics integrators and the UI lens renderer. */
struct VisualParticle
{
    float x = 0.5f;       ///< Normalized horizontal position [0..1]
    float y = 0.5f;       ///< Normalized vertical position [0..1]
    float vx = 0.0f;      ///< Normalized horizontal velocity
    float vy = 0.0f;      ///< Normalized vertical velocity
    float energy = 0.0f;  ///< Visual glow intensity [0..1]
    float radius = 0.03f; ///< Normalized draw radius
    int state = 0;        ///< Engine-specific metadata (e.g., cell index, ring, bit state)
};

/**
 * Lock-free double-buffered rendering snapshot transferred from the audio thread
 * to the 60fps `MidiLensComponent` UI canvas.
 */
struct VisualSnapshot
{
    static constexpr size_t kMaxParticles = 24;
    static constexpr size_t kMaxCells = 16;

    int engineIndex = 0;
    float phase = 0.0f;                               ///< Lissajous primary phase A
    float lissajousPhaseB = 1.2f;                     ///< Lissajous secondary phase B
    float secondaryPhase = 0.0f;                      ///< Flywheel Register rotation angle
    uint16_t shiftRegisterBits = 0xACE1;              ///< Current 16-bit shift register state
    float regFlipFlash = 0.0f;                        ///< Visual flash when a register bit flips
    int activeIndex = 0;                              ///< Most recently active 4x4 cell or step index
    int particleCount = 0;                            ///< Valid entries in `particles`
    std::array<VisualParticle, kMaxParticles> particles {};
    std::array<float, kMaxCells> cellValues {};       ///< 4x4 matrix pitch scalars
    std::array<float, kMaxCells> cellFlash {};        ///< Decaying flash intensity per cell/bin
    std::array<float, kMaxCells> waveHeight {};       ///< Ripple Tank 4x4 membrane displacements
    float pendulumAngle1 = 0.0f;                      ///< Double Pendulum upper arm angle (rad)
    float pendulumAngle2 = 0.0f;                      ///< Double Pendulum lower arm angle (rad)
    std::array<float, 6> attractorX {};               ///< Gravity Flock well X positions
    std::array<float, 6> attractorY {};               ///< Gravity Flock well Y positions
    std::array<float, 4> railPos {};                  ///< Ballistic Rails 4-lane runner positions
    std::array<float, 4> railFlash {};                ///< Ballistic Rails bumper impact flashes
    std::array<float, 3> gearAngles { 0.0f, 0.0f, 0.0f }; ///< Planetary Gears ring angles (rad)
    std::array<int, 3> gearPulses { 5, 7, 11 };       ///< Euclidean pulse counts per ring
    std::array<float, 3> gearFlash { 0.0f, 0.0f, 0.0f };  ///< Planetary Gears trigger flashes
    int markovNode = 0;                               ///< Markov Web departure node (0..7)
    int markovTarget = 2;                             ///< Markov Web destination node (0..7)
    float markovLerp = 0.0f;                          ///< Traveler interpolation [0..1]
    std::array<std::array<float, 16>, 4> wallKeyFlash {}; ///< Ricochet Chamber per-wall key glow
    std::array<WallKeyboardConfig, 4> wallConfigs {}; ///< Ricochet Chamber wall settings snapshot
    int wallKeyCount = 8;                             ///< Active number of keys per perimeter wall
    bool lastBitA = false;                            ///< Last evaluated primary logic stream
    bool lastBitB = false;                            ///< Last evaluated secondary logic stream
    bool lastLogicOut = false;                        ///< Last evaluated boolean gate output
};

/** Real-time physics and gate parameters read from APVTS each audio block. */
struct PhysicsParameters
{
    float gravity = 0.55f;                              ///< Force / pull / speed scaling [0..1]
    float friction = 0.18f;                             ///< Velocity damping / bounce loss [0..1]
    float chaos = 0.35f;                                ///< Random deflection / bit-flip probability [0..1]
    float mutationRate = 0.2f;                          ///< Gradual sequence drift amount [0..1]
    int noteCount = 8;                                  ///< Active note pool / wall key count [1..16]
    LogicGateMode logicMode = LogicGateMode::Off;       ///< Boolean gate combiner mode
    GateTriggerType gateType = GateTriggerType::Multiple; ///< Gate edge/retrigger behavior
};

/**
 * Complete POD snapshot of all mutable physics state.
 * Used to clone the audio engine state into a scratch `SequencerEngineBank`
 * for zero-allocation lookahead piano-roll prediction.
 */
struct EngineSimState
{
    SequencerEngineType activeEngine = SequencerEngineType::VectorPlane;
    uint32_t prngState = 0x5E01E45u;

    std::array<float, 16> gridPitch {};
    std::array<VisualParticle, VisualSnapshot::kMaxParticles> bodies {};
    int activeBodyCount = 0;

    float vecX = 0.5f, vecY = 0.5f, vecVx = 0.42f, vecVy = 0.31f;
    int vecLastCell = -1;

    std::array<float, 16> dropMemory {};
    int dropMemIdx = 0;

    uint16_t shiftReg = 0xB4A9;
    float flywheelAngle = 0.0f;
    float flywheelOmega = 1.8f;

    float theta1 = 1.65f, theta2 = 2.15f;
    float omega1 = 0.35f, omega2 = -0.45f;
    float lastCrossSign = 1.0f;

    std::array<float, 4> railPos { 0.1f, 0.35f, 0.6f, 0.85f };
    std::array<float, 4> railVel { 0.55f, -0.72f, 0.48f, -0.63f };

    std::array<float, 16> waveHeight {};
    std::array<float, 16> waveVel {};

    float lissajousPhaseA = 0.0f;
    float lissajousPhaseB = 1.2f;

    std::array<float, 3> gearAngle { 0.0f, 0.0f, 0.0f };
    std::array<int, 3> gearPulses { 5, 7, 11 };
    int gearStep = 0;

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

/**
 * Unified bank hosting all 11 physics-driven sequencer simulations.
 * Designed for deterministic, lock-free execution on the audio thread with
 * double-buffered visual publication to the GUI thread.
 */
class SequencerEngineBank
{
public:
    SequencerEngineBank();

    /** Returns display names for all 11 engines in `SequencerEngineType` order. */
    static juce::StringArray getEngineNames();

    /** Resets every engine's physics state, particle velocities, and flash counters. */
    void resetAll();

    /** Switches the active engine and clears any stale pending collision trigger. */
    void setEngine(SequencerEngineType type);

    /** Returns the currently active `SequencerEngineType`. */
    SequencerEngineType getEngine() const noexcept { return activeEngine; }

    /** Advances the active engine's physics by `dtSeconds * speedScale` (audio thread). */
    void stepPhysics(float dtSeconds, float speedScale, const PhysicsParameters& params);

    /** Evaluates either a musical clock tick or a physics collision into a MIDI trigger. */
    SequencerTrigger evaluateStep(const PhysicsParameters& params, bool clockTickOccurred);

    /** Applies an interactive user impulse (canvas click) synchronously on the audio thread. */
    void injectImpulse(float normX, float normY);

    /** Thread-safe UI-to-audio impulse handoff drained inside `stepPhysics()`. */
    void queueImpulse(float normX, float normY) noexcept
    {
        pendingImpulseX.store(normX, std::memory_order_relaxed);
        pendingImpulseY.store(normY, std::memory_order_relaxed);
        pendingImpulseReady.store(true, std::memory_order_release);
    }

    /** Enables or disables double-buffered UI snapshot publishing (disabled on lookahead scratch banks). */
    void setVisualPublishingEnabled(bool enabled) noexcept { publishVisualsEnabled = enabled; }

    /** Reads the latest published `VisualSnapshot` for the 60fps UI lens (GUI thread). */
    VisualSnapshot getVisualSnapshot() const;

    /** Captures and restores POD physics state for deterministic lookahead simulation. */
    EngineSimState captureSimState() const noexcept;
    void restoreSimState(const EngineSimState& state) noexcept;

    /** Configures one of the 4 Ricochet Chamber walls (0=Top, 1=Right, 2=Bottom, 3=Left). */
    void setWallConfig(int wallIndex, bool enabled, int octaveOffset, int orderMode) noexcept;

    /** Atomically toggles a single key on a Ricochet Chamber perimeter wall. */
    void toggleWallKey(int wallIndex, int keyIndex) noexcept;

    /** Atomically replaces the 16-bit active key mask for a Ricochet Chamber wall. */
    void setWallKeyMask(int wallIndex, uint16_t mask) noexcept;

    /** Atomically reads the 16-bit active key mask for a Ricochet Chamber wall. */
    uint16_t getWallKeyMask(int wallIndex) const noexcept
    {
        if (wallIndex < 0 || wallIndex >= 4)
            return 0xFFFFu;
        return wallKeyMasks[static_cast<size_t>(wallIndex)].load(std::memory_order_relaxed);
    }

private:
    float nextRandFloat() noexcept;
    int nextRandInt(int upperExclusive) noexcept;
    void applyPendingImpulse() noexcept;
    void consumePendingCollision(SequencerTrigger& out, bool& bitA, bool& bitB) noexcept;

    void initTables();
    bool applyBooleanLogic(bool bitA, bool bitB, LogicGateMode mode, GateTriggerType gateType, bool& shouldHold);

    // Individual continuous-time physics integrators for all 11 engines
    void stepVectorPlane(float dt, const PhysicsParameters& p);
    void stepGaltonDrop(float dt, const PhysicsParameters& p);
    void stepFlywheelRegister(float dt, const PhysicsParameters& p);
    void stepDoublePendulum(float dt, const PhysicsParameters& p);
    void stepGravityFlock(float dt, const PhysicsParameters& p);
    void stepBallisticRails(float dt, const PhysicsParameters& p);
    void stepRippleTank(float dt, const PhysicsParameters& p);
    void stepLissajousLoom(float dt, const PhysicsParameters& p);
    void stepPlanetaryGears(float dt, const PhysicsParameters& p);
    void stepMarkovWeb(float dt, const PhysicsParameters& p);
    void stepRicochet(float dt, const PhysicsParameters& p);

    SequencerEngineType activeEngine = SequencerEngineType::VectorPlane;
    uint32_t prngState = 0x5E01E45u;

    // Shared internal pitch tables and particle pool
    std::array<float, 16> gridPitch {};
    std::array<float, 16> gridFlash {};
    std::array<VisualParticle, VisualSnapshot::kMaxParticles> bodies {};
    int activeBodyCount = 0;

    // 1. Vector Plane — 2D spring-orbital cursor over a 4x4 matrix
    float vecX = 0.5f, vecY = 0.5f, vecVx = 0.42f, vecVy = 0.31f;
    int vecLastCell = -1;

    // 2. Galton Drop — cyclic pitch memory fed by cascading spheres
    std::array<float, 16> dropMemory {};
    int dropMemIdx = 0;

    // 3. Flywheel Register — rotating 16-bit shift register rotor
    uint16_t shiftReg = 0xB4A9;
    float flywheelAngle = 0.0f;
    float flywheelOmega = 1.8f;
    float regFlipFlash = 0.0f;

    // 4. Double Pendulum — coupled Lagrangian two-arm pendulum
    float theta1 = 1.65f, theta2 = 2.15f;
    float omega1 = 0.35f, omega2 = -0.45f;
    float lastCrossSign = 1.0f;

    // 5. Gravity Flock — 6 fixed gravity well coordinates
    std::array<float, 6> attractorX { 0.22f, 0.50f, 0.78f, 0.32f, 0.68f, 0.50f };
    std::array<float, 6> attractorY { 0.28f, 0.20f, 0.30f, 0.74f, 0.72f, 0.50f };

    // 6. Ballistic Rails — 4 horizontal kinetic runners
    std::array<float, 4> railPos { 0.1f, 0.35f, 0.6f, 0.85f };
    std::array<float, 4> railVel { 0.55f, -0.72f, 0.48f, -0.63f };
    std::array<float, 4> railFlash { 0.0f, 0.0f, 0.0f, 0.0f };

    // 7. Ripple Tank — 4x4 coupled 2D spring membrane
    std::array<float, 16> waveHeight {};
    std::array<float, 16> waveVel {};

    // 8. Lissajous Loom — dual-frequency harmonic oscillators
    float lissajousPhaseA = 0.0f;
    float lissajousPhaseB = 1.2f;

    // 9. Planetary Gears — 3 concentric Euclidean pulse rings
    std::array<float, 3> gearAngle { 0.0f, 0.0f, 0.0f };
    std::array<int, 3> gearPulses { 5, 7, 11 };
    std::array<float, 3> gearFlash { 0.0f, 0.0f, 0.0f };
    int gearStep = 0;

    // 10. Markov Web — 8-node probabilistic transition graph
    int markovNode = 0;
    float markovLerp = 0.0f;
    int markovTarget = 2;

    // 11. Ricochet Chamber — 3 elastic balls and 4 customizable perimeter keyboards
    std::array<VisualParticle, 3> ricochetBalls {};
    std::array<std::array<float, 16>, 4> wallKeyFlash {};
    std::array<WallKeyboardConfig, 4> wallConfigs {
        WallKeyboardConfig { true,  1, 0, 0xFFFFu }, // Top wall (+1 oct, Asc)
        WallKeyboardConfig { true,  0, 1, 0xFFFFu }, // Right wall (0 oct, Desc)
        WallKeyboardConfig { true, -1, 0, 0xFFFFu }, // Bottom wall (-1 oct, Asc)
        WallKeyboardConfig { true,  0, 0, 0xFFFFu }  // Left wall (0 oct, Asc)
    };
    std::array<std::atomic<uint16_t>, 4> wallKeyMasks {};
    int lastWallKeyCount = 8;

    // Boolean logic state & latched physics collision payload
    bool prevLogicState = false;
    bool collisionTriggerPending = false;
    float collisionPitchNorm = 0.5f;
    int collisionOctaveOffset = 0;
    float collisionVelMod = 0.0f;
    bool collisionAccent = false;
    bool collisionGlide = false;
    int stepCounter = 0;

    // Lock-free UI-to-audio impulse queue
    std::atomic<bool> pendingImpulseReady { false };
    std::atomic<float> pendingImpulseX { 0.5f };
    std::atomic<float> pendingImpulseY { 0.5f };

    // Double-buffered visual snapshot for lock-free 60fps UI reads
    bool publishVisualsEnabled = true;
    float visualPublishAccumSec = 0.0f;
    VisualSnapshot snapshots[2];
    std::atomic<int> activeSnapshotIndex { 0 };
    void publishSnapshot(bool bitA, bool bitB, bool logicOut);
};

} // namespace dazcorp
