#include "SequencerEngines.h"
#include <algorithm>

namespace dazcorp {

SequencerEngineBank::SequencerEngineBank()
{
    for (auto& mask : wallKeyMasks)
        mask.store(0xFFFFu, std::memory_order_relaxed);
    initTables();
    resetAll();
}

float SequencerEngineBank::nextRandFloat() noexcept
{
    return xorshift32NextFloat(prngState);
}

int SequencerEngineBank::nextRandInt(int upperExclusive) noexcept
{
    if (upperExclusive <= 1)
        return 0;
    return static_cast<int>(nextRandFloat() * static_cast<float>(upperExclusive)) % upperExclusive;
}

juce::StringArray SequencerEngineBank::getEngineNames()
{
    return {
        "Vector Plane",
        "Galton Drop",
        "Flywheel Register",
        "Double Pendulum",
        "Gravity Flock",
        "Ballistic Rails",
        "Ripple Tank",
        "Lissajous Loom",
        "Planetary Gears",
        "Markov Web",
        "Ricochet Chamber"
    };
}

void SequencerEngineBank::initTables()
{
    for (size_t i = 0; i < 16; ++i)
    {
        gridPitch[i] = std::fmod(static_cast<float>(i * 5 + 3) / 16.0f, 1.0f);
        gridFlash[i] = 0.0f;
        marblesMemory[i] = gridPitch[i];
        waveHeight[i] = 0.0f;
        waveVel[i] = 0.0f;
    }
}

void SequencerEngineBank::resetAll()
{
    initTables();
    reneX = 0.35f;
    reneY = 0.42f;
    reneVx = 0.55f;
    reneVy = 0.39f;
    reneLastCell = -1;

    turingReg = 0xB4A9;
    turingAngle = 0.0f;
    turingOmega = 2.1f;
    turingFlipFlash = 0.0f;

    theta1 = 1.75f;
    theta2 = 2.30f;
    omega1 = 0.4f;
    omega2 = -0.55f;

    sqPos = { 0.12f, 0.38f, 0.64f, 0.88f };
    sqVel = { 0.65f, -0.78f, 0.52f, -0.68f };
    sqFlash = { 0.0f, 0.0f, 0.0f, 0.0f };

    hapaxPhaseA = 0.0f;
    hapaxPhaseB = 1.1f;
    gearAngle = { 0.0f, 0.4f, 0.9f };
    gearFlash = { 0.0f, 0.0f, 0.0f };
    t1Step = 0;

    markovNode = 0;
    markovTarget = 3;
    markovLerp = 0.0f;

    // Seed multi-body particles for Marbles, Wotja, Stochas
    activeBodyCount = 8;
    for (size_t i = 0; i < VisualSnapshot::kMaxParticles; ++i)
    {
        auto& b = bodies[i];
        b.x = 0.15f + 0.70f * (static_cast<float>(i) / 12.0f);
        b.y = 0.20f + 0.60f * std::fmod(static_cast<float>(i) * 0.37f, 1.0f);
        b.vx = (i % 2 == 0 ? 0.28f : -0.24f);
        b.vy = (i % 3 == 0 ? 0.18f : -0.21f);
        b.energy = 0.5f;
        b.radius = 0.028f;
        b.state = static_cast<int>(i % 4);
    }

    // Seed Ricochet Chamber 3 elastic balls and clear 4-wall key flashes
    ricochetBalls[0] = { 0.34f, 0.36f,  0.46f, -0.34f, 0.9f, 0.032f, 0 };
    ricochetBalls[1] = { 0.66f, 0.44f, -0.41f,  0.39f, 0.9f, 0.032f, 1 };
    ricochetBalls[2] = { 0.50f, 0.64f,  0.35f,  0.43f, 0.9f, 0.032f, 2 };
    for (auto& wall : wallKeyFlash)
        wall.fill(0.0f);

    prevLogicState = false;
    collisionTriggerPending = false;
    collisionOctaveOffset = 0;
    stepCounter = 0;
    publishSnapshot(false, false, false);
}

void SequencerEngineBank::setWallConfig(int wallIndex, bool enabled, int octaveOffset, int orderMode) noexcept
{
    if (wallIndex < 0 || wallIndex >= 4)
        return;

    auto& cfg = wallConfigs[static_cast<size_t>(wallIndex)];
    cfg.enabled = enabled;
    cfg.octaveOffset = juce::jlimit(-2, 2, octaveOffset);
    cfg.orderMode = juce::jlimit(0, 2, orderMode);
    cfg.keyMask = wallKeyMasks[static_cast<size_t>(wallIndex)].load(std::memory_order_relaxed);
}

void SequencerEngineBank::toggleWallKey(int wallIndex, int keyIndex) noexcept
{
    if (wallIndex < 0 || wallIndex >= 4 || keyIndex < 0 || keyIndex >= 16)
        return;

    const uint16_t bit = static_cast<uint16_t>(1u << static_cast<unsigned>(keyIndex));
    wallKeyMasks[static_cast<size_t>(wallIndex)].fetch_xor(bit, std::memory_order_relaxed);
}

void SequencerEngineBank::setWallKeyMask(int wallIndex, uint16_t mask) noexcept
{
    if (wallIndex < 0 || wallIndex >= 4)
        return;

    wallKeyMasks[static_cast<size_t>(wallIndex)].store(mask, std::memory_order_relaxed);
}

void SequencerEngineBank::setEngine(SequencerEngineType type)
{
    if (activeEngine != type)
    {
        activeEngine = type;
        collisionTriggerPending = false;
        publishSnapshot(false, false, false);
    }
}

void SequencerEngineBank::injectImpulse(float normX, float normY)
{
    const float cx = juce::jlimit(0.05f, 0.95f, normX);
    const float cy = juce::jlimit(0.05f, 0.95f, normY);

    switch (activeEngine)
    {
        case SequencerEngineType::ReneCartesian:
            reneVx = juce::jlimit(-2.6f, 2.6f, reneVx + (cx - reneX) * 2.0f);
            reneVy = juce::jlimit(-2.6f, 2.6f, reneVy + (cy - reneY) * 2.0f);
            break;

        case SequencerEngineType::MarblesGravity:
            bodies[0].x = cx;
            bodies[0].y = juce::jmin(0.45f, cy);
            bodies[0].vx = juce::jlimit(-1.2f, 1.2f, (cx - 0.5f) * 1.4f);
            bodies[0].vy = 0.2f;
            bodies[0].energy = 1.0f;
            break;

        case SequencerEngineType::TuringOrbit:
        {
            turingOmega = juce::jlimit(-10.0f, 10.0f, turingOmega + (cx - 0.5f) * 5.0f);
            float a = std::atan2(cy - 0.5f, cx - 0.5f) - turingAngle;
            a = std::fmod(std::fmod(a, juce::MathConstants<float>::twoPi) + juce::MathConstants<float>::twoPi, juce::MathConstants<float>::twoPi);
            const unsigned bitIdx = static_cast<unsigned>(a / juce::MathConstants<float>::twoPi * 16.0f) & 15u;
            turingReg ^= static_cast<uint16_t>(1u << bitIdx);
            turingFlipFlash = 1.0f;
            break;
        }

        case SequencerEngineType::RozetaPendulum:
            omega1 = juce::jlimit(-9.0f, 9.0f, omega1 + (cx - 0.5f) * 4.0f);
            omega2 = juce::jlimit(-10.5f, 10.5f, omega2 + (cy - 0.5f) * 4.6f);
            break;

        case SequencerEngineType::WotjaDrift:
            for (int i = 0; i < 8; ++i)
            {
                auto& b = bodies[static_cast<size_t>(i)];
                b.vx = juce::jlimit(-2.2f, 2.2f, b.vx + (cx - b.x) * 1.2f);
                b.vy = juce::jlimit(-2.2f, 2.2f, b.vy + (cy - b.y) * 1.2f);
            }
            break;

        case SequencerEngineType::SQ64Kinetic:
        {
            const size_t lane = static_cast<size_t>(juce::jlimit(0, 3, static_cast<int>(cy * 4.0f)));
            const float sign = sqVel[lane] >= 0.0f ? -1.0f : 1.0f;
            const float mag = juce::jlimit(0.48f, 1.35f, std::abs(sqVel[lane]) * 1.12f);
            sqVel[lane] = sign * mag;
            sqFlash[lane] = 1.0f;
            break;
        }

        case SequencerEngineType::PlayChanceGrid:
        {
            const int col = juce::jlimit(0, 3, static_cast<int>(cx * 4.0f));
            const int row = juce::jlimit(0, 3, static_cast<int>(cy * 4.0f));
            const size_t idx = static_cast<size_t>(row * 4 + col);
            waveVel[idx] = juce::jlimit(-6.5f, 6.5f, waveVel[idx] + 2.2f);
            break;
        }

        case SequencerEngineType::HapaxVector:
            hapaxPhaseA = std::fmod(hapaxPhaseA + (cx - 0.5f) * juce::MathConstants<float>::pi * 0.65f + juce::MathConstants<float>::twoPi, juce::MathConstants<float>::twoPi);
            hapaxPhaseB = std::fmod(hapaxPhaseB + (cy - 0.5f) * juce::MathConstants<float>::pi * 0.65f + juce::MathConstants<float>::twoPi, juce::MathConstants<float>::twoPi);
            break;

        case SequencerEngineType::T1Euclidean:
            gearPulses[0] = juce::jlimit(2, 13, static_cast<int>(cx * 12.0f) + 2);
            gearPulses[1] = juce::jlimit(3, 15, static_cast<int>(cy * 12.0f) + 3);
            gearFlash[0] = 1.0f;
            gearFlash[1] = 1.0f;
            break;

        case SequencerEngineType::StochasMarkov:
        {
            int bestNode = 0;
            float bestDist = 10.0f;
            for (int i = 0; i < 8; ++i)
            {
                const float a = static_cast<float>(i) * (juce::MathConstants<float>::twoPi / 8.0f) - juce::MathConstants<float>::halfPi;
                const float nx = 0.5f + std::cos(a) * 0.34f;
                const float ny = 0.5f + std::sin(a) * 0.34f;
                const float d = std::hypot(cx - nx, cy - ny);
                if (d < bestDist)
                {
                    bestDist = d;
                    bestNode = i;
                }
            }
            markovTarget = bestNode;
            markovLerp = 0.0f;
            break;
        }

        case SequencerEngineType::RicochetChamber:
            for (size_t i = 0; i < ricochetBalls.size(); ++i)
            {
                auto& b = ricochetBalls[i];
                const float spread = (static_cast<float>(i) - 1.0f) * 0.18f;
                b.vx = juce::jlimit(-1.35f, 1.35f, b.vx + (cx - b.x) * 1.65f + spread);
                b.vy = juce::jlimit(-1.35f, 1.35f, b.vy + (cy - b.y) * 1.65f - spread);
                b.energy = 1.0f;
            }
            break;

        default:
            break;
    }
}

void SequencerEngineBank::applyPendingImpulse() noexcept
{
    if (pendingImpulseReady.exchange(false, std::memory_order_acquire))
    {
        injectImpulse(pendingImpulseX.load(std::memory_order_relaxed),
                      pendingImpulseY.load(std::memory_order_relaxed));
        visualPublishAccumSec = 1.0f; // push fresh snapshot immediately after interaction
    }
}

void SequencerEngineBank::stepPhysics(float dtSeconds, float speedScale, const PhysicsParameters& params)
{
    applyPendingImpulse();
    visualPublishAccumSec += dtSeconds;

    const float dt = juce::jlimit(0.0005f, 0.04f, dtSeconds * juce::jlimit(0.25f, 4.0f, speedScale));

    for (auto& f : gridFlash)
        f = std::max(0.0f, f - dt * 3.2f);
    for (auto& f : sqFlash)
        f = std::max(0.0f, f - dt * 3.4f);
    for (auto& f : gearFlash)
        f = std::max(0.0f, f - dt * 3.4f);
    turingFlipFlash = std::max(0.0f, turingFlipFlash - dt * 3.4f);
    for (auto& wall : wallKeyFlash)
        for (auto& f : wall)
            f = std::max(0.0f, f - dt * 3.4f);

    switch (activeEngine)
    {
        case SequencerEngineType::ReneCartesian:   stepRene(dt, params); break;
        case SequencerEngineType::MarblesGravity:  stepMarbles(dt, params); break;
        case SequencerEngineType::TuringOrbit:     stepTuring(dt, params); break;
        case SequencerEngineType::RozetaPendulum:  stepRozeta(dt, params); break;
        case SequencerEngineType::WotjaDrift:      stepWotja(dt, params); break;
        case SequencerEngineType::SQ64Kinetic:     stepSQ64(dt, params); break;
        case SequencerEngineType::PlayChanceGrid:  stepPlayGrid(dt, params); break;
        case SequencerEngineType::HapaxVector:     stepHapax(dt, params); break;
        case SequencerEngineType::T1Euclidean:     stepT1(dt, params); break;
        case SequencerEngineType::StochasMarkov:   stepStochas(dt, params); break;
        case SequencerEngineType::RicochetChamber: stepRicochet(dt, params); break;
        default: break;
    }
}

void SequencerEngineBank::stepRene(float dt, const PhysicsParameters& p)
{
    // Magnetic spring attraction to cell centers + orbital curl
    const float kSpring = 1.6f + p.gravity * 3.8f;
    const float damp = 0.15f + p.friction * 1.8f;

    const float dx = 0.5f - reneX;
    const float dy = 0.5f - reneY;
    const float ax = dx * kSpring - dy * (1.2f + p.chaos * 2.5f) - reneVx * damp;
    const float ay = dy * kSpring + dx * (1.2f + p.chaos * 2.5f) - reneVy * damp;

    reneVx += ax * dt;
    reneVy += ay * dt;

    // Maintain minimum kinetic energy so cursor never stalls
    const float speed = std::hypot(reneVx, reneVy);
    const float targetSpeed = 0.45f + p.gravity * 0.85f;
    if (speed < targetSpeed * 0.6f && speed > 0.0001f)
    {
        reneVx = (reneVx / speed) * targetSpeed;
        reneVy = (reneVy / speed) * targetSpeed;
    }

    reneX += reneVx * dt;
    reneY += reneVy * dt;

    if (reneX < 0.04f || reneX > 0.96f)
    {
        reneVx = -reneVx * 0.94f;
        reneX = juce::jlimit(0.04f, 0.96f, reneX);
    }
    if (reneY < 0.04f || reneY > 0.96f)
    {
        reneVy = -reneVy * 0.94f;
        reneY = juce::jlimit(0.04f, 0.96f, reneY);
    }

    const int col = juce::jlimit(0, 3, static_cast<int>(reneX * 4.0f));
    const int row = juce::jlimit(0, 3, static_cast<int>(reneY * 4.0f));
    const int cell = row * 4 + col;

    if (cell != reneLastCell)
    {
        reneLastCell = cell;
        gridFlash[static_cast<size_t>(cell)] = 1.0f;
        collisionTriggerPending = true;
        collisionPitchNorm = gridPitch[static_cast<size_t>(cell)];
        collisionVelMod = juce::jlimit(-0.3f, 0.4f, speed - 0.6f);
        collisionAccent = (col == row);
        collisionGlide = (speed > 0.95f);
    }

    activeBodyCount = 1;
    bodies[0] = { reneX, reneY, reneVx, reneVy, juce::jlimit(0.2f, 1.0f, speed), 0.036f, cell };
}

void SequencerEngineBank::stepMarbles(float dt, const PhysicsParameters& p)
{
    const float grav = 0.8f + p.gravity * 2.6f;
    const float bounce = juce::jlimit(0.35f, 0.92f, 0.88f - p.friction * 0.5f);
    activeBodyCount = 6;

    for (int i = 0; i < activeBodyCount; ++i)
    {
        auto& b = bodies[static_cast<size_t>(i)];
        b.vy += grav * dt;
        b.vx += (p.chaos - 0.5f) * 0.45f * dt;
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        b.energy = std::max(0.15f, b.energy - dt * 1.4f);

        // Galton peg grid collisions (4 rows of pegs)
        for (int row = 0; row < 4; ++row)
        {
            const float py = 0.22f + static_cast<float>(row) * 0.18f;
            const int pegs = 4 + (row % 2);
            for (int col = 0; col < pegs; ++col)
            {
                const float px = (static_cast<float>(col) + 0.5f) / static_cast<float>(pegs);
                const float dx = b.x - px;
                const float dy = b.y - py;
                const float dist = std::hypot(dx, dy);
                if (dist < 0.055f && dist > 0.0001f)
                {
                    const float nx = dx / dist;
                    const float ny = dy / dist;
                    const float dot = b.vx * nx + b.vy * ny;
                    b.vx = (b.vx - 2.0f * dot * nx) * bounce + (nextRandFloat() - 0.5f) * p.chaos * 0.55f;
                    b.vy = (b.vy - 2.0f * dot * ny) * bounce;
                    b.x = px + nx * 0.058f;
                    b.y = py + ny * 0.058f;
                    b.energy = 1.0f;
                }
            }
        }

        if (b.x < 0.05f || b.x > 0.95f)
        {
            b.vx = -b.vx * bounce;
            b.x = juce::jlimit(0.05f, 0.95f, b.x);
        }

        // Hit bottom collector bin -> trigger note & respawn at top
        if (b.y >= 0.93f)
        {
            const int bin = juce::jlimit(0, 15, static_cast<int>(b.x * 16.0f));
            gridFlash[static_cast<size_t>(bin)] = 1.0f;
            collisionTriggerPending = true;
            collisionPitchNorm = marblesMemory[static_cast<size_t>(bin)];
            collisionVelMod = juce::jlimit(-0.25f, 0.45f, std::abs(b.vy) * 0.35f - 0.1f);
            collisionAccent = (std::abs(b.vy) > 1.15f);
            collisionGlide = (p.chaos > 0.65f && (bin % 3 == 0));

            b.y = 0.06f;
            b.x = juce::jlimit(0.15f, 0.85f, 0.5f + (nextRandFloat() - 0.5f) * (0.25f + p.chaos * 0.5f));
            b.vx = (nextRandFloat() - 0.5f) * 0.45f;
            b.vy = 0.15f;
            b.energy = 1.0f;
        }
    }
}

void SequencerEngineBank::stepTuring(float dt, const PhysicsParameters& p)
{
    constexpr float targetOmega = 2.6f;
    turingOmega += (targetOmega - turingOmega) * dt * (1.2f + p.friction * 3.0f);
    turingAngle = std::fmod(turingAngle + turingOmega * dt, juce::MathConstants<float>::twoPi);

    activeBodyCount = 16;
    for (int i = 0; i < 16; ++i)
    {
        const float a = turingAngle + static_cast<float>(i) * (juce::MathConstants<float>::twoPi / 16.0f);
        const bool bitOn = ((turingReg >> i) & 1u) != 0;
        const float r = bitOn ? 0.34f : 0.22f;
        bodies[static_cast<size_t>(i)] = {
            0.5f + std::cos(a) * r,
            0.5f + std::sin(a) * r,
            -std::sin(a) * turingOmega * r,
            std::cos(a) * turingOmega * r,
            bitOn ? 0.9f : 0.25f,
            bitOn ? 0.026f : 0.014f,
            bitOn ? 1 : 0
        };
    }
}

void SequencerEngineBank::stepRozeta(float dt, const PhysicsParameters& p)
{
    // True Lagrangian double pendulum RK2 integration
    const float g = 4.5f + p.gravity * 9.5f;
    const float l1 = 1.0f;
    const float l2 = 0.92f;
    const float m1 = 1.4f;
    const float m2 = 1.0f;
    const float damp = 0.9992f - p.friction * 0.008f;

    const float delta = theta1 - theta2;
    const float denom = 2.0f * m1 + m2 - m2 * std::cos(2.0f * delta);

    const float num1 = -g * (2.0f * m1 + m2) * std::sin(theta1)
                       - m2 * g * std::sin(theta1 - 2.0f * theta2)
                       - 2.0f * std::sin(delta) * m2 * (omega2 * omega2 * l2 + omega1 * omega1 * l1 * std::cos(delta));

    const float num2 = 2.0f * std::sin(delta) * (omega1 * omega1 * l1 * (m1 + m2)
                       + g * (m1 + m2) * std::cos(theta1)
                       + omega2 * omega2 * l2 * m2 * std::cos(delta));

    const float alpha1 = num1 / (l1 * denom);
    const float alpha2 = num2 / (l2 * denom);

    omega1 = juce::jlimit(-9.0f, 9.0f, (omega1 + alpha1 * dt) * damp);
    omega2 = juce::jlimit(-11.0f, 11.0f, (omega2 + alpha2 * dt) * damp);

    // Gentle parametric drive so pendulum stays alive continuously
    const float energy = 0.5f * (omega1 * omega1 + omega2 * omega2);
    if (energy < 1.2f)
        omega1 += (omega1 >= 0.0f ? 1.8f : -1.8f) * dt;

    theta1 += omega1 * dt;
    theta2 += omega2 * dt;

    const float x1 = 0.5f + 0.21f * std::sin(theta1);
    const float y1 = 0.36f + 0.21f * std::cos(theta1);
    const float x2 = x1 + 0.21f * std::sin(theta2);
    const float y2 = y1 + 0.21f * std::cos(theta2);

    const float signNow = (x2 >= 0.5f) ? 1.0f : -1.0f;
    if (signNow != lastCrossSign)
    {
        lastCrossSign = signNow;
        collisionTriggerPending = true;
        collisionPitchNorm = juce::jlimit(0.0f, 1.0f, 1.0f - y2);
        collisionVelMod = juce::jlimit(-0.2f, 0.45f, std::abs(omega2) * 0.08f);
        collisionAccent = (std::abs(omega2) > 4.2f);
        collisionGlide = (std::abs(omega1) < 1.8f);
    }

    activeBodyCount = 2;
    bodies[0] = { x1, y1, omega1, 0.0f, 0.7f, 0.028f, 0 };
    bodies[1] = { x2, y2, omega2, 0.0f, 1.0f, 0.036f, 1 };
}

void SequencerEngineBank::stepWotja(float dt, const PhysicsParameters& p)
{
    activeBodyCount = 8;
    const float pull = 0.8f + p.gravity * 2.2f;
    const float drag = 0.35f + p.friction * 1.4f;

    for (int i = 0; i < activeBodyCount; ++i)
    {
        auto& b = bodies[static_cast<size_t>(i)];
        const size_t attIdx = static_cast<size_t>(i % 6);
        const float dx = attractorX[attIdx] - b.x;
        const float dy = attractorY[attIdx] - b.y;
        const float dist = std::max(0.05f, std::hypot(dx, dy));

        // Harmonic gravity well + tangential swirl
        b.vx += ((dx / dist) * pull - (dy / dist) * (0.65f + p.chaos) - b.vx * drag) * dt;
        b.vy += ((dy / dist) * pull + (dx / dist) * (0.65f + p.chaos) - b.vy * drag) * dt;

        b.x = juce::jlimit(0.06f, 0.94f, b.x + b.vx * dt);
        b.y = juce::jlimit(0.06f, 0.94f, b.y + b.vy * dt);
        b.energy = juce::jlimit(0.2f, 1.0f, 1.0f - dist * 1.6f);
    }
}

void SequencerEngineBank::stepSQ64(float dt, const PhysicsParameters& p)
{
    activeBodyCount = 4;
    const float speedMul = 0.6f + p.gravity * 1.5f;

    for (size_t i = 0; i < 4; ++i)
    {
        sqPos[i] += sqVel[i] * speedMul * dt;
        if (sqPos[i] <= 0.06f || sqPos[i] >= 0.94f)
        {
            sqVel[i] = -sqVel[i];
            sqPos[i] = juce::jlimit(0.06f, 0.94f, sqPos[i]);
            sqFlash[i] = 1.0f;
            gridFlash[i * 4 + (sqPos[i] > 0.5f ? 3 : 0)] = 1.0f;
            collisionTriggerPending = true;
            collisionPitchNorm = juce::jlimit(0.0f, 1.0f, 0.2f * static_cast<float>(i) + (sqPos[i] > 0.5f ? 0.35f : 0.05f));
            collisionVelMod = 0.2f;
            collisionAccent = (i == 0);
            collisionGlide = (i == 3);
        }

        bodies[i] = { sqPos[i], 0.18f + 0.21f * static_cast<float>(i), sqVel[i], 0.0f, 0.9f, 0.032f, static_cast<int>(i) };
    }
}

void SequencerEngineBank::stepPlayGrid(float dt, const PhysicsParameters& p)
{
    // Coupled 2D spring wave equation across 4x4 grid
    const float tension = 12.0f + p.gravity * 24.0f;
    const float damp = 0.985f - p.friction * 0.04f;
    std::array<float, 16> nextAcc {};

    for (int r = 0; r < 4; ++r)
    {
        for (int c = 0; c < 4; ++c)
        {
            const size_t idx = static_cast<size_t>(r * 4 + c);
            float neighborSum = 0.0f;
            int nCount = 0;
            if (r > 0) { neighborSum += waveHeight[idx - 4]; ++nCount; }
            if (r < 3) { neighborSum += waveHeight[idx + 4]; ++nCount; }
            if (c > 0) { neighborSum += waveHeight[idx - 1]; ++nCount; }
            if (c < 3) { neighborSum += waveHeight[idx + 1]; ++nCount; }

            const float avg = neighborSum / static_cast<float>(nCount);
            nextAcc[idx] = (avg - waveHeight[idx]) * tension - waveHeight[idx] * 2.5f;
        }
    }

    activeBodyCount = 16;
    for (size_t i = 0; i < 16; ++i)
    {
        waveVel[i] = (waveVel[i] + nextAcc[i] * dt) * damp;
        waveHeight[i] = juce::jlimit(-1.0f, 1.0f, waveHeight[i] + waveVel[i] * dt);
        const int r = static_cast<int>(i) / 4;
        const int c = static_cast<int>(i) % 4;
        bodies[i] = {
            0.16f + static_cast<float>(c) * 0.225f,
            0.16f + static_cast<float>(r) * 0.225f,
            0.0f, waveVel[i],
            std::abs(waveHeight[i]),
            0.02f + std::abs(waveHeight[i]) * 0.03f,
            waveHeight[i] > 0.35f ? 1 : 0
        };
    }
}

void SequencerEngineBank::stepHapax(float dt, const PhysicsParameters& p)
{
    hapaxPhaseA = std::fmod(hapaxPhaseA + dt * (1.4f + p.gravity * 2.6f), juce::MathConstants<float>::twoPi);
    hapaxPhaseB = std::fmod(hapaxPhaseB + dt * (2.1f + p.chaos * 3.1f), juce::MathConstants<float>::twoPi);

    activeBodyCount = 12;
    for (int i = 0; i < 12; ++i)
    {
        const float t = static_cast<float>(i) / 11.0f;
        const float x = 0.5f + 0.38f * std::sin(hapaxPhaseA + t * 2.4f);
        const float y = 0.5f + 0.36f * std::cos(hapaxPhaseB * 1.5f + t * 3.1f);
        bodies[static_cast<size_t>(i)] = { x, y, 0.0f, 0.0f, 1.0f - t * 0.6f, 0.028f - t * 0.012f, i };
    }
}

void SequencerEngineBank::stepT1(float dt, const PhysicsParameters& p)
{
    juce::ignoreUnused(p);
    constexpr float baseRot = 1.75f;
    gearAngle[0] = std::fmod(gearAngle[0] + dt * baseRot, juce::MathConstants<float>::twoPi);
    gearAngle[1] = std::fmod(gearAngle[1] - dt * baseRot * 0.75f, juce::MathConstants<float>::twoPi);
    gearAngle[2] = std::fmod(gearAngle[2] + dt * baseRot * 0.5f, juce::MathConstants<float>::twoPi);

    activeBodyCount = 15;
    int idx = 0;
    const float radii[3] = { 0.16f, 0.28f, 0.40f };
    for (int ring = 0; ring < 3; ++ring)
    {
        const int count = 5;
        for (int k = 0; k < count && idx < 15; ++k)
        {
            const float a = gearAngle[static_cast<size_t>(ring)] + static_cast<float>(k) * (juce::MathConstants<float>::twoPi / static_cast<float>(count));
            bodies[static_cast<size_t>(idx++)] = {
                0.5f + std::cos(a) * radii[ring],
                0.5f + std::sin(a) * radii[ring],
                0.0f, 0.0f,
                (k == 0 ? 1.0f : 0.55f),
                (k == 0 ? 0.03f : 0.02f),
                ring
            };
        }
    }
}

void SequencerEngineBank::stepStochas(float dt, const PhysicsParameters& p)
{
    juce::ignoreUnused(p);
    markovLerp = std::min(1.0f, markovLerp + dt * 4.2f);
    activeBodyCount = 9; // 8 nodes + 1 traveler ball

    for (int i = 0; i < 8; ++i)
    {
        const float a = static_cast<float>(i) * (juce::MathConstants<float>::twoPi / 8.0f) - juce::MathConstants<float>::halfPi;
        bodies[static_cast<size_t>(i)] = {
            0.5f + std::cos(a) * 0.34f,
            0.5f + std::sin(a) * 0.34f,
            0.0f, 0.0f,
            (i == markovTarget ? 1.0f : 0.35f),
            0.026f,
            i
        };
    }

    const auto& src = bodies[static_cast<size_t>(markovNode)];
    const auto& dst = bodies[static_cast<size_t>(markovTarget)];
    const float smooth = markovLerp * markovLerp * (3.0f - 2.0f * markovLerp);
    bodies[8] = {
        src.x + (dst.x - src.x) * smooth,
        src.y + (dst.y - src.y) * smooth,
        dst.x - src.x,
        dst.y - src.y,
        1.0f,
        0.034f,
        markovTarget
    };
}

void SequencerEngineBank::stepRicochet(float dt, const PhysicsParameters& p)
{
    for (size_t w = 0; w < 4; ++w)
        wallConfigs[w].keyMask = wallKeyMasks[w].load(std::memory_order_relaxed);

    const int keyCount = juce::jlimit(2, 16, p.noteCount);
    lastWallKeyCount = keyCount;

    constexpr float minX = RicochetLayout::minX;
    constexpr float maxX = RicochetLayout::maxX;
    constexpr float minY = RicochetLayout::minY;
    constexpr float maxY = RicochetLayout::maxY;
    constexpr float spanX = RicochetLayout::spanX;
    constexpr float spanY = RicochetLayout::spanY;

    const float grav = (p.gravity - 0.12f) * 1.15f;
    const float bounce = juce::jlimit(0.68f, 1.04f, 1.02f - p.friction * 0.34f);

    auto triggerWallHit = [&](int wallIdx, float alongPos, float impactSpeed) noexcept
    {
        const float clamped = juce::jlimit(0.0f, 0.9999f, alongPos);
        const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(clamped * static_cast<float>(keyCount)));
        const auto& cfg = wallConfigs[static_cast<size_t>(wallIdx)];
        const bool keyOn = ((cfg.keyMask >> static_cast<unsigned>(keyIdx)) & 1u) != 0u;

        if (!cfg.enabled || !keyOn)
        {
            wallKeyFlash[static_cast<size_t>(wallIdx)][static_cast<size_t>(keyIdx)] =
                std::max(wallKeyFlash[static_cast<size_t>(wallIdx)][static_cast<size_t>(keyIdx)], 0.25f);
            return;
        }

        const float pitchNorm = RicochetLayout::computeWallKeyPitchNorm(keyIdx, keyCount, cfg.orderMode);

        wallKeyFlash[static_cast<size_t>(wallIdx)][static_cast<size_t>(keyIdx)] = 1.0f;
        collisionTriggerPending = true;
        collisionPitchNorm = juce::jlimit(0.0f, 1.0f, pitchNorm);
        collisionOctaveOffset = cfg.octaveOffset;
        collisionVelMod = juce::jlimit(-0.25f, 0.48f, (impactSpeed - 0.45f) * 0.65f);
        collisionAccent = (impactSpeed > 0.82f);
        collisionGlide = ((wallIdx == 1 || wallIdx == 3) && impactSpeed < 0.55f);
    };

    for (auto& b : ricochetBalls)
    {
        b.vy += grav * dt;
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        b.energy = std::max(0.35f, b.energy - dt * 1.4f);

        // Top wall (0)
        if (b.y <= minY)
        {
            b.y = minY;
            const float imp = std::abs(b.vy);
            b.vy = std::max(0.22f, imp * bounce);
            b.vx += (nextRandFloat() - 0.5f) * p.chaos * 0.55f;
            triggerWallHit(0, (b.x - minX) / spanX, imp);
            b.energy = 1.0f;
        }
        // Bottom wall (2)
        else if (b.y >= maxY)
        {
            b.y = maxY;
            const float imp = std::abs(b.vy);
            b.vy = -std::max(0.32f, imp * bounce);
            b.vx += (nextRandFloat() - 0.5f) * p.chaos * 0.55f;
            triggerWallHit(2, (b.x - minX) / spanX, imp);
            b.energy = 1.0f;
        }

        // Left wall (3) — low pitch at bottom, high pitch at top
        if (b.x <= minX)
        {
            b.x = minX;
            const float imp = std::abs(b.vx);
            b.vx = std::max(0.22f, imp * bounce);
            b.vy += (nextRandFloat() - 0.5f) * p.chaos * 0.55f;
            triggerWallHit(3, 1.0f - (b.y - minY) / spanY, imp);
            b.energy = 1.0f;
        }
        // Right wall (1) — low pitch at bottom, high pitch at top
        else if (b.x >= maxX)
        {
            b.x = maxX;
            const float imp = std::abs(b.vx);
            b.vx = -std::max(0.22f, imp * bounce);
            b.vy += (nextRandFloat() - 0.5f) * p.chaos * 0.55f;
            triggerWallHit(1, 1.0f - (b.y - minY) / spanY, imp);
            b.energy = 1.0f;
        }

        // Maintain healthy kinetic energy band
        const float spd = std::hypot(b.vx, b.vy);
        if (spd < 0.28f && spd > 0.0001f)
        {
            b.vx = (b.vx / spd) * 0.36f;
            b.vy = (b.vy / spd) * 0.36f;
        }
        else if (spd > 1.45f)
        {
            b.vx = (b.vx / spd) * 1.45f;
            b.vy = (b.vy / spd) * 1.45f;
        }
    }

    // Elastic ball-to-ball collisions
    constexpr float minDist = 0.064f;
    for (size_t i = 0; i < ricochetBalls.size(); ++i)
    {
        for (size_t j = i + 1; j < ricochetBalls.size(); ++j)
        {
            auto& a = ricochetBalls[i];
            auto& b = ricochetBalls[j];
            const float dx = b.x - a.x;
            const float dy = b.y - a.y;
            const float dist = std::hypot(dx, dy);
            if (dist < minDist && dist > 0.0001f)
            {
                const float nx = dx / dist;
                const float ny = dy / dist;
                const float overlap = (minDist - dist) * 0.5f;
                a.x -= nx * overlap;
                a.y -= ny * overlap;
                b.x += nx * overlap;
                b.y += ny * overlap;

                const float dvx = a.vx - b.vx;
                const float dvy = a.vy - b.vy;
                const float rel = dvx * nx + dvy * ny;
                if (rel > 0.0f)
                {
                    a.vx -= rel * nx;
                    a.vy -= rel * ny;
                    b.vx += rel * nx;
                    b.vy += rel * ny;
                    a.energy = 1.0f;
                    b.energy = 1.0f;
                }
            }
        }
    }

    activeBodyCount = 3;
    for (size_t i = 0; i < 3; ++i)
        bodies[i] = ricochetBalls[i];
}

bool SequencerEngineBank::applyBooleanLogic(bool bitA, bool bitB, LogicGateMode mode,
                                            GateTriggerType gateType, bool& shouldHold)
{
    shouldHold = false;
    bool gate = bitA;

    switch (mode)
    {
        case LogicGateMode::Off: gate = bitA; break;
        case LogicGateMode::And: gate = (bitA && bitB); break;
        case LogicGateMode::Or:  gate = (bitA || bitB); break;
        case LogicGateMode::Xor: gate = (bitA != bitB); break;
    }

    bool fire = false;
    switch (gateType)
    {
        case GateTriggerType::Single:
            fire = (gate && !prevLogicState);
            break;
        case GateTriggerType::Multiple:
            fire = gate;
            break;
        case GateTriggerType::Hold:
            fire = (gate && !prevLogicState);
            shouldHold = (gate && prevLogicState);
            break;
    }

    prevLogicState = gate;
    return fire;
}

void SequencerEngineBank::consumePendingCollision(SequencerTrigger& out, bool& bitA, bool& bitB) noexcept
{
    out.pitchNormalized = collisionPitchNorm;
    out.octaveOffset = collisionOctaveOffset;
    out.velocityMod = collisionVelMod;
    out.accentHint = collisionAccent;
    out.glideHint = collisionGlide;
    bitA = true;
    bitB = (collisionVelMod >= 0.0f);
    collisionTriggerPending = false;
    collisionOctaveOffset = 0;
}

SequencerTrigger SequencerEngineBank::evaluateStep(const PhysicsParameters& params, bool clockTickOccurred)
{
    SequencerTrigger out {};

    if (!clockTickOccurred && !collisionTriggerPending)
    {
        if (publishVisualsEnabled && visualPublishAccumSec >= (1.0f / 65.0f))
            publishSnapshot(false, false, prevLogicState);
        return out;
    }

    ++stepCounter;
    bool bitA = true;
    bool bitB = ((stepCounter % 3) != 0);

    // Apply gradual sequence mutation across loop cycles
    if (clockTickOccurred && params.mutationRate > 0.005f && (stepCounter % 8 == 0))
    {
        const size_t mutIdx = static_cast<size_t>(nextRandInt(16));
        if (nextRandFloat() < params.mutationRate)
        {
            gridPitch[mutIdx] = juce::jlimit(0.0f, 1.0f, gridPitch[mutIdx] + (nextRandFloat() - 0.5f) * 0.35f);
            marblesMemory[mutIdx] = gridPitch[mutIdx];
        }
    }

    if (activeEngine == SequencerEngineType::RicochetChamber)
    {
        if (!collisionTriggerPending)
        {
            if (publishVisualsEnabled && visualPublishAccumSec >= (1.0f / 65.0f))
                publishSnapshot(false, false, prevLogicState);
            return out;
        }
        consumePendingCollision(out, bitA, bitB);
    }
    else if (collisionTriggerPending && !clockTickOccurred)
    {
        consumePendingCollision(out, bitA, bitB);
    }
    else
    {
        // Clock-driven evaluation per sequencer engine
        switch (activeEngine)
        {
            case SequencerEngineType::ReneCartesian:
            {
                const int col = juce::jlimit(0, 3, static_cast<int>(reneX * 4.0f));
                const int row = juce::jlimit(0, 3, static_cast<int>(reneY * 4.0f));
                const int cell = row * 4 + col;
                gridFlash[static_cast<size_t>(cell)] = 1.0f;
                out.pitchNormalized = gridPitch[static_cast<size_t>(cell)];
                bitA = (gridPitch[static_cast<size_t>(cell)] > 0.12f);
                bitB = ((col + row) % 2 == 0);
                out.glideHint = (std::hypot(reneVx, reneVy) > 0.85f);
                break;
            }

            case SequencerEngineType::MarblesGravity:
            {
                marblesMemIdx = (marblesMemIdx + 1) % std::max(1, params.noteCount);
                if (nextRandFloat() < params.chaos * 0.65f)
                    marblesMemory[static_cast<size_t>(marblesMemIdx)] = nextRandFloat();
                out.pitchNormalized = marblesMemory[static_cast<size_t>(marblesMemIdx)];
                bitA = (nextRandFloat() > 0.15f * params.chaos);
                bitB = (marblesMemory[static_cast<size_t>(marblesMemIdx)] > 0.45f);
                out.accentHint = (out.pitchNormalized > 0.78f);
                break;
            }

            case SequencerEngineType::TuringOrbit:
            {
                const uint16_t lsb = turingReg & 1u;
                uint16_t nextBit = lsb;
                if (nextRandFloat() < params.chaos * 0.5f + params.mutationRate * 0.35f)
                {
                    nextBit ^= 1u;
                    turingFlipFlash = 1.0f;
                }
                turingReg = static_cast<uint16_t>((turingReg >> 1u) | (nextBit << 15u));
                const uint8_t byteVal = static_cast<uint8_t>(turingReg & 0xFFu);
                out.pitchNormalized = static_cast<float>(byteVal) / 255.0f;
                bitA = (lsb != 0);
                bitB = (((turingReg >> 4u) & 1u) != 0);
                out.accentHint = (((turingReg >> 8u) & 3u) == 3u);
                break;
            }

            case SequencerEngineType::RozetaPendulum:
            {
                const float norm = juce::jlimit(0.0f, 1.0f, 0.5f + 0.48f * std::sin(theta2));
                out.pitchNormalized = norm;
                bitA = (std::abs(omega2) > 0.7f);
                bitB = (std::cos(theta1) > -0.25f);
                out.accentHint = (std::abs(omega2) > 3.5f);
                out.glideHint = (std::sin(theta1 - theta2) > 0.6f);
                break;
            }

            case SequencerEngineType::WotjaDrift:
            {
                const size_t idx = static_cast<size_t>(stepCounter % 8);
                out.pitchNormalized = juce::jlimit(0.0f, 1.0f, 1.0f - bodies[idx].y);
                out.velocityMod = (bodies[idx].energy - 0.5f) * 0.5f;
                bitA = (bodies[idx].energy > 0.28f);
                bitB = (bodies[idx].x > 0.35f);
                out.glideHint = true;
                break;
            }

            case SequencerEngineType::SQ64Kinetic:
            {
                const size_t lane = static_cast<size_t>(stepCounter % 4);
                out.pitchNormalized = sqPos[lane];
                bitA = true;
                bitB = (sqVel[lane] > 0.0f);
                out.ratchetHint = (std::abs(sqPos[lane] - 0.5f) < 0.14f) ? 2 : 1;
                break;
            }

            case SequencerEngineType::PlayChanceGrid:
            {
                const size_t cell = static_cast<size_t>(stepCounter % 16);
                waveVel[cell] += 1.6f * (nextRandFloat() < 0.5f ? 1.0f : -1.0f);
                gridFlash[cell] = 1.0f;
                out.pitchNormalized = juce::jlimit(0.0f, 1.0f, 0.5f + waveHeight[cell] * 0.48f);
                bitA = (std::abs(waveHeight[cell]) > 0.08f || nextRandFloat() > params.chaos * 0.4f);
                bitB = (waveHeight[cell] >= 0.0f);
                break;
            }

            case SequencerEngineType::HapaxVector:
            {
                out.pitchNormalized = juce::jlimit(0.0f, 1.0f, 0.5f + 0.46f * std::sin(hapaxPhaseA));
                out.velocityMod = 0.25f * std::cos(hapaxPhaseB);
                bitA = (std::sin(hapaxPhaseA * 2.0f) > -0.35f);
                bitB = (std::cos(hapaxPhaseB) > -0.25f);
                out.glideHint = (std::abs(std::sin(hapaxPhaseA - hapaxPhaseB)) < 0.3f);
                break;
            }

            case SequencerEngineType::T1Euclidean:
            {
                ++t1Step;
                const int steps = std::max(4, params.noteCount);
                const int p0 = juce::jlimit(1, steps, gearPulses[0]);
                const int p1 = juce::jlimit(1, steps, gearPulses[1]);
                // Bjorklund / Bresenham Euclidean pulse test
                bitA = (((t1Step * p0) % steps) < p0);
                bitB = (((t1Step * p1) % steps) < p1);
                if (bitA) gearFlash[0] = 1.0f;
                if (bitB) gearFlash[1] = 1.0f;
                if (bitA && bitB) gearFlash[2] = 1.0f;
                out.pitchNormalized = std::fmod(static_cast<float>((t1Step * 3 + p0) % steps) / static_cast<float>(steps), 1.0f);
                out.accentHint = (bitA && bitB);
                break;
            }

            case SequencerEngineType::StochasMarkov:
            {
                markovNode = markovTarget;
                const int jump = (nextRandFloat() < params.chaos)
                    ? nextRandInt(8)
                    : (markovNode + (nextRandFloat() < 0.7f ? 1 : 2)) % 8;
                markovTarget = jump;
                markovLerp = 0.0f;
                out.pitchNormalized = static_cast<float>(markovNode) / 7.0f;
                bitA = (nextRandFloat() > 0.12f);
                bitB = ((markovNode % 2) == 0);
                out.accentHint = (markovNode == 0 || markovNode == 4);
                break;
            }

            default:
                break;
        }
    }

    bool shouldHold = false;
    out.bitA = bitA;
    out.bitB = bitB;
    out.fired = applyBooleanLogic(bitA, bitB, params.logicMode, params.gateType, shouldHold);
    if (shouldHold)
        out.glideHint = true;

    publishSnapshot(bitA, bitB, out.fired);
    return out;
}

void SequencerEngineBank::publishSnapshot(bool bitA, bool bitB, bool logicOut)
{
    if (!publishVisualsEnabled)
        return;

    visualPublishAccumSec = 0.0f;
    const int writeIdx = 1 - activeSnapshotIndex.load(std::memory_order_relaxed);
    auto& dst = snapshots[writeIdx];

    dst.engineIndex = static_cast<int>(activeEngine);
    dst.phase = hapaxPhaseA;
    dst.hapaxPhaseB = hapaxPhaseB;
    dst.secondaryPhase = turingAngle;
    dst.shiftRegisterBits = turingReg;
    dst.turingFlipFlash = turingFlipFlash;
    dst.activeIndex = reneLastCell >= 0 ? reneLastCell : (stepCounter % 16);
    dst.particleCount = activeBodyCount;
    dst.particles = bodies;
    dst.cellValues = gridPitch;
    dst.cellFlash = gridFlash;
    dst.waveHeight = waveHeight;
    dst.pendulumAngle1 = theta1;
    dst.pendulumAngle2 = theta2;
    dst.attractorX = attractorX;
    dst.attractorY = attractorY;
    dst.sqPos = sqPos;
    dst.sqFlash = sqFlash;
    dst.gearAngles = gearAngle;
    dst.gearPulses = gearPulses;
    dst.gearFlash = gearFlash;
    dst.markovNode = markovNode;
    dst.markovTarget = markovTarget;
    dst.markovLerp = markovLerp;
    dst.wallKeyFlash = wallKeyFlash;
    dst.wallConfigs = wallConfigs;
    dst.wallKeyCount = lastWallKeyCount;
    dst.lastBitA = bitA;
    dst.lastBitB = bitB;
    dst.lastLogicOut = logicOut;

    activeSnapshotIndex.store(writeIdx, std::memory_order_release);
}

VisualSnapshot SequencerEngineBank::getVisualSnapshot() const
{
    const int readIdx = activeSnapshotIndex.load(std::memory_order_acquire);
    VisualSnapshot copy = snapshots[readIdx];
    for (size_t w = 0; w < 4; ++w)
        copy.wallConfigs[w].keyMask = wallKeyMasks[w].load(std::memory_order_relaxed);
    return copy;
}

EngineSimState SequencerEngineBank::captureSimState() const noexcept
{
    EngineSimState s {};
    s.activeEngine = activeEngine;
    s.prngState = prngState;
    s.gridPitch = gridPitch;
    s.bodies = bodies;
    s.activeBodyCount = activeBodyCount;
    s.reneX = reneX;
    s.reneY = reneY;
    s.reneVx = reneVx;
    s.reneVy = reneVy;
    s.reneLastCell = reneLastCell;
    s.marblesMemory = marblesMemory;
    s.marblesMemIdx = marblesMemIdx;
    s.turingReg = turingReg;
    s.turingAngle = turingAngle;
    s.turingOmega = turingOmega;
    s.theta1 = theta1;
    s.theta2 = theta2;
    s.omega1 = omega1;
    s.omega2 = omega2;
    s.lastCrossSign = lastCrossSign;
    s.sqPos = sqPos;
    s.sqVel = sqVel;
    s.waveHeight = waveHeight;
    s.waveVel = waveVel;
    s.hapaxPhaseA = hapaxPhaseA;
    s.hapaxPhaseB = hapaxPhaseB;
    s.gearAngle = gearAngle;
    s.gearPulses = gearPulses;
    s.t1Step = t1Step;
    s.markovNode = markovNode;
    s.markovLerp = markovLerp;
    s.markovTarget = markovTarget;
    s.ricochetBalls = ricochetBalls;
    s.wallConfigs = wallConfigs;
    s.prevLogicState = prevLogicState;
    s.collisionTriggerPending = collisionTriggerPending;
    s.collisionPitchNorm = collisionPitchNorm;
    s.collisionOctaveOffset = collisionOctaveOffset;
    s.collisionVelMod = collisionVelMod;
    s.collisionAccent = collisionAccent;
    s.collisionGlide = collisionGlide;
    s.stepCounter = stepCounter;
    return s;
}

void SequencerEngineBank::restoreSimState(const EngineSimState& s) noexcept
{
    activeEngine = s.activeEngine;
    prngState = s.prngState;
    gridPitch = s.gridPitch;
    bodies = s.bodies;
    activeBodyCount = s.activeBodyCount;
    reneX = s.reneX;
    reneY = s.reneY;
    reneVx = s.reneVx;
    reneVy = s.reneVy;
    reneLastCell = s.reneLastCell;
    marblesMemory = s.marblesMemory;
    marblesMemIdx = s.marblesMemIdx;
    turingReg = s.turingReg;
    turingAngle = s.turingAngle;
    turingOmega = s.turingOmega;
    theta1 = s.theta1;
    theta2 = s.theta2;
    omega1 = s.omega1;
    omega2 = s.omega2;
    lastCrossSign = s.lastCrossSign;
    sqPos = s.sqPos;
    sqVel = s.sqVel;
    waveHeight = s.waveHeight;
    waveVel = s.waveVel;
    hapaxPhaseA = s.hapaxPhaseA;
    hapaxPhaseB = s.hapaxPhaseB;
    gearAngle = s.gearAngle;
    gearPulses = s.gearPulses;
    t1Step = s.t1Step;
    markovNode = s.markovNode;
    markovLerp = s.markovLerp;
    markovTarget = s.markovTarget;
    ricochetBalls = s.ricochetBalls;
    wallConfigs = s.wallConfigs;
    for (size_t w = 0; w < 4; ++w)
        wallKeyMasks[w].store(s.wallConfigs[w].keyMask, std::memory_order_relaxed);
    prevLogicState = s.prevLogicState;
    collisionTriggerPending = s.collisionTriggerPending;
    collisionPitchNorm = s.collisionPitchNorm;
    collisionOctaveOffset = s.collisionOctaveOffset;
    collisionVelMod = s.collisionVelMod;
    collisionAccent = s.collisionAccent;
    collisionGlide = s.collisionGlide;
    stepCounter = s.stepCounter;
}

} // namespace dazcorp
