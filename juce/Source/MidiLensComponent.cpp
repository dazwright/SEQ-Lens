/**
 * @file MidiLensComponent.cpp
 * @brief Implementation of the 60fps CRT Physics Stage renderer, deterministic
 *        lookahead MIDI piano roll, and cached analog VU panel meters.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#include "MidiLensComponent.h"
#include <cmath>
#include <algorithm>

namespace dazcorp {

namespace {

/** Display title, subtitle, and mouse interaction hint shown in the Physics Stage header. */
struct EngineMetaInfo
{
    const char* name;
    const char* model;
    const char* hint;
};

EngineMetaInfo getEngineMeta(SequencerEngineType type)
{
    switch (type)
    {
        case SequencerEngineType::VectorPlane:
            return { "Vector Plane", "2D Magnetic Orbit", "Click or drag to steer cursor" };
        case SequencerEngineType::GaltonDrop:
            return { "Galton Drop", "Gravity Pinboard", "Click or drag to drop sphere" };
        case SequencerEngineType::FlywheelRegister:
            return { "Flywheel Register", "16-Bit Rotor", "Click wheel to flip bit & spin" };
        case SequencerEngineType::DoublePendulum:
            return { "Double Pendulum", "Lagrangian Arms", "Click or drag to push arms" };
        case SequencerEngineType::GravityFlock:
            return { "Gravity Flock", "6 Attractor Wells", "Click or drag to pull flock" };
        case SequencerEngineType::BallisticRails:
            return { "Ballistic Rails", "4 Kinetic Lanes", "Click a rail to reverse runner" };
        case SequencerEngineType::RippleTank:
            return { "Ripple Tank", "4x4 Wave Membrane", "Click or drag to strike ripples" };
        case SequencerEngineType::LissajousLoom:
            return { "Lissajous Loom", "Harmonic Spline", "Click or drag to shift phase" };
        case SequencerEngineType::PlanetaryGears:
            return { "Planetary Gears", "Euclidean Rings", "Click to reshape pulse rings" };
        case SequencerEngineType::MarkovWeb:
            return { "Markov Web", "8-Node Chance Graph", "Click a node to jump there" };
        case SequencerEngineType::RicochetChamber:
        default:
            return { "Ricochet Chamber", "4-Wall Keyboard", "Click wall keys · drag inside to launch" };
    }
}

/** Returns true for engines that respond continuously to pointer dragging on the stage. */
bool engineSupportsDrag(SequencerEngineType type)
{
    switch (type)
    {
        case SequencerEngineType::FlywheelRegister:
        case SequencerEngineType::BallisticRails:
        case SequencerEngineType::PlanetaryGears:
        case SequencerEngineType::MarkovWeb:
            return false;
        default:
            return true;
    }
}
} // namespace

MidiLensComponent::MidiLensComponent(SequencerEngineBank& engineBankRef,
                                     MidiVisualFifo& midiFifoRef,
                                     LookaheadStateBuffer& lookaheadRef,
                                     ChordTrackBuffer& chordTrackRef,
                                     std::atomic<float>& vuLevelAtomic,
                                     std::atomic<bool>& loopFrozenAtomic,
                                     std::function<void(float, float)> onImpulseClick)
    : engineBank(engineBankRef),
      midiFifo(midiFifoRef),
      lookaheadBuffer(lookaheadRef),
      chordTrackBuffer(chordTrackRef),
      vuSource(vuLevelAtomic),
      loopFrozen(loopFrozenAtomic),
      impulseCallback(std::move(onImpulseClick))
{
    lookaheadEngine.setVisualPublishingEnabled(false);
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
    startTimerHz(60);
}

void MidiLensComponent::drawGlowOrb(juce::Graphics& g, float x, float y, float radius, juce::Colour coreColour)
{
    const float glowR = radius * 2.55f;
    juce::ColourGradient glow(coreColour.withAlpha(0.75f), x, y,
                              coreColour.withAlpha(0.0f), x + glowR, y, true);
    glow.addColour(0.32, coreColour.withAlpha(0.32f));
    g.setGradientFill(glow);
    g.fillEllipse(x - glowR, y - glowR, glowR * 2.0f, glowR * 2.0f);

    g.setColour(coreColour);
    g.fillEllipse(x - radius, y - radius, radius * 2.0f, radius * 2.0f);

    // Hot specular center
    g.setColour(juce::Colours::white.withAlpha(0.55f));
    const float specR = radius * 0.42f;
    g.fillEllipse(x - radius * 0.45f, y - radius * 0.45f, specR * 2.0f, specR * 2.0f);
}

void MidiLensComponent::updatePhosphorTrails(const VisualSnapshot& snap)
{
    if (snap.engineIndex != lastTrailEngine)
    {
        lastTrailEngine = snap.engineIndex;
        for (auto& pt : primaryTrail)
            pt.alpha = 0.0f;
        for (auto& tr : multiTrails)
            for (auto& pt : tr)
                pt.alpha = 0.0f;
    }

    const auto engine = static_cast<SequencerEngineType>(snap.engineIndex);

    // Decay existing trails
    for (auto& pt : primaryTrail)
        pt.alpha = std::max(0.0f, pt.alpha - 0.055f);
    for (auto& tr : multiTrails)
        for (auto& pt : tr)
            pt.alpha = std::max(0.0f, pt.alpha - 0.09f);

    auto pushPrimary = [&](float nx, float ny) {
        for (size_t i = 0; i + 1 < kTrailLen; ++i)
            primaryTrail[i] = primaryTrail[i + 1];
        primaryTrail[kTrailLen - 1] = { nx, ny, 1.0f };
    };

    auto pushMulti = [&](size_t idx, float nx, float ny) {
        if (idx >= multiTrails.size())
            return;
        auto& tr = multiTrails[idx];
        for (size_t i = 0; i + 1 < tr.size(); ++i)
            tr[i] = tr[i + 1];
        tr[tr.size() - 1] = { nx, ny, 1.0f };
    };

    if (engine == SequencerEngineType::VectorPlane && snap.particleCount >= 1)
    {
        pushPrimary(snap.particles[0].x, snap.particles[0].y);
    }
    else if (engine == SequencerEngineType::DoublePendulum)
    {
        const float x1 = 0.5f + 0.21f * std::sin(snap.pendulumAngle1);
        const float y1 = 0.34f + 0.21f * std::cos(snap.pendulumAngle1);
        const float x2 = x1 + 0.21f * std::sin(snap.pendulumAngle2);
        const float y2 = y1 + 0.21f * std::cos(snap.pendulumAngle2);
        pushPrimary(x2, y2);
    }
    else if (engine == SequencerEngineType::GaltonDrop ||
             engine == SequencerEngineType::GravityFlock ||
             engine == SequencerEngineType::RicochetChamber)
    {
        const int count = juce::jmin(snap.particleCount, static_cast<int>(multiTrails.size()));
        for (int i = 0; i < count; ++i)
        {
            const auto& p = snap.particles[static_cast<size_t>(i)];
            // Avoid long wrap lines when a sphere respawns at top
            auto& tr = multiTrails[static_cast<size_t>(i)];
            if (tr.back().alpha > 0.05f && std::hypot(p.x - tr.back().x, p.y - tr.back().y) > 0.35f)
            {
                for (auto& pt : tr)
                    pt.alpha = 0.0f;
            }
            pushMulti(static_cast<size_t>(i), p.x, p.y);
        }
    }
}

void MidiLensComponent::recomputeUpcomingEvents(const LookaheadSnapshot& ctx)
{
    upcomingCount = 0;
    upcomingElapsedSec = 0.0f;

    cachedChordSnap = chordTrackBuffer.read();
    cachedChordSnap.enabled = ctx.chordFollowEnabled;
    cachedChordSnap.totalBars = ctx.chordGridBars;
    cachedChordSnap.chordTonesOnly = ctx.chordTonesOnly;

    const double horizonSec = 2.6;
    const double beatsPerSec = std::max(20.0, ctx.bpm) / 60.0;

    if (ctx.isFrozen && ctx.frozenCount > 0 && ctx.loopLengthBeats > 0.0)
    {
        const double len = ctx.loopLengthBeats;
        const double horizonBeats = horizonSec * beatsPerSec;
        double currPhase = std::fmod(ctx.internalBeatPosition, len);
        if (currPhase < 0.0)
            currPhase += len;

        const int maxCycles = static_cast<int>(std::ceil((horizonBeats + len) / len));
        for (int cycle = 0; cycle <= maxCycles && upcomingCount < kMaxUpcoming; ++cycle)
        {
            for (size_t i = 0; i < ctx.frozenCount && upcomingCount < kMaxUpcoming; ++i)
            {
                const auto& ev = ctx.frozenEvents[i];
                if (!ev.active)
                    continue;

                double deltaBeats = (static_cast<double>(cycle) * len + ev.beatOffset) - currPhase;
                if (deltaBeats <= 0.002 || deltaBeats > horizonBeats)
                    continue;

                const float offsetSec = static_cast<float>(deltaBeats / beatsPerSec);
                const float effGate = computeEffectiveGatePct(ctx.gatePct, ev.glide, ctx.isMonophonic);
                const float durSec = static_cast<float>((ev.durationBeats / beatsPerSec) * (effGate / 100.0));

                upcoming[upcomingCount++] = {
                    ev.midiNote,
                    ev.velocity,
                    offsetSec,
                    std::max(0.02f, durSec),
                    ev.ratchets,
                    ev.glide,
                    ev.accent,
                    true
                };
            }
        }

        std::sort(upcoming.begin(), upcoming.begin() + static_cast<std::ptrdiff_t>(upcomingCount),
                  [](const UpcomingLensEvent& a, const UpcomingLensEvent& b) {
                      return a.offsetSeconds < b.offsetSeconds;
                  });
    }
    else
    {
        lookaheadEngine.restoreSimState(ctx.engineState);
        double stepAccum = ctx.stepAccumulatorBeats;
        const double dt = 1.0 / 60.0;
        const double dtBeats = dt * beatsPerSec;

        uint32_t localRng = ctx.engineState.prngState ^ 0xA511E9B3u;
        auto nextFloat = [&localRng]() noexcept -> float { return xorshift32NextFloat(localRng); };

        const double safeBeatsPerBar = std::max(0.25, ctx.beatsPerBar);
        double simBeat = ctx.chordBeatPosition;
        for (double t = dt; t <= horizonSec && upcomingCount < kMaxUpcoming; t += dt)
        {
            simBeat += (dtBeats / safeBeatsPerBar) * 4.0;
            lookaheadEngine.stepPhysics(static_cast<float>(dt), ctx.speedMul, ctx.phys);
            stepAccum += dtBeats * static_cast<double>(ctx.speedMul);
            const bool clockTick = (stepAccum >= ctx.durationBeats);
            if (clockTick)
                stepAccum = std::fmod(stepAccum, ctx.durationBeats);

            const auto trig = lookaheadEngine.evaluateStep(ctx.phys, clockTick);
            if (!trig.fired)
                continue;

            const int effBaseOct = juce::jlimit(1, 6, ctx.baseOct + trig.octaveOffset);
            const int midiNote = cachedChordSnap.quantizeForBeat(
                trig.pitchNormalized, simBeat, ctx.rootSemi, ctx.scaleType, effBaseOct, ctx.octSpan, ctx.noteCount);

            const auto art = computeNoteArticulation(
                ctx.baseVel, ctx.velVar, ctx.accentBinary, trig.accentHint, trig.velocityMod,
                ctx.ratchetMax, ctx.ratchetProb, trig.ratchetHint, trig.glideHint, ctx.glideAmt,
                ctx.gatePct, ctx.isMonophonic, nextFloat);

            const float durSec = static_cast<float>((ctx.durationBeats / beatsPerSec) * (art.effectiveGatePct / 100.0));

            upcoming[upcomingCount++] = {
                midiNote,
                art.velocity,
                static_cast<float>(t),
                std::max(0.02f, durSec),
                art.ratchets,
                art.glide,
                trig.accentHint,
                false
            };
        }
    }

    if (ctx.isMonophonic && upcomingCount > 1)
    {
        for (size_t i = 1; i < upcomingCount; ++i)
        {
            auto& prev = upcoming[i - 1];
            const auto& curr = upcoming[i];
            const float gap = std::max(0.015f, curr.offsetSeconds - prev.offsetSeconds);
            if (prev.durationSeconds > gap)
                prev.durationSeconds = gap;
        }
    }
}

void MidiLensComponent::timerCallback()
{
    cachedCtx = lookaheadBuffer.read();
    cachedBpm = cachedCtx.bpm;
    cachedIsPlaying = cachedCtx.isPlaying;

    MidiLensEvent ev;
    while (midiFifo.pop(ev))
    {
        if (cachedCtx.isMonophonic && historyHead > 0)
        {
            auto& prev = history[(historyHead - 1) % history.size()];
            if (prev.active && prev.durationSeconds > prev.ageSeconds)
                prev.durationSeconds = std::max(0.015f, prev.ageSeconds);
        }

        history[historyHead % history.size()] = ev;
        ++historyHead;
        hasReceivedMidi = true;
        lastMidiNote = ev.midiNote;
        lastVelocity = ev.velocity;
        lastRatchets = ev.ratchets;
        lastGlide = ev.glide;
    }

    const float dt = 1.0f / 60.0f;
    if (cachedCtx.isPlaying)
    {
        displaySimTimeSec += dt;
        upcomingElapsedSec += dt;

        for (auto& item : history)
        {
            if (item.active)
            {
                item.ageSeconds += dt;
                if (item.ageSeconds > 5.0f)
                    item.active = false;
            }
        }
    }

    const auto snap = engineBank.getVisualSnapshot();
    updatePhosphorTrails(snap);

    ++lookaheadRefreshCounter;
    if (lookaheadRefreshCounter >= 6 || upcomingCount == 0)
    {
        lookaheadRefreshCounter = 0;
        recomputeUpcomingEvents(cachedCtx);
    }

    const float targetVu = hasReceivedMidi
        ? juce::jlimit(0.0f, 1.0f, static_cast<float>(lastVelocity) / 127.0f)
        : vuSource.load(std::memory_order_relaxed);
    smoothedVu += (targetVu - smoothedVu) * (targetVu > smoothedVu ? 0.35f : 0.08f);

    const float targetPitch = hasReceivedMidi
        ? juce::jlimit(0.0f, 1.0f, static_cast<float>(lastMidiNote - 24) / 72.0f)
        : 0.5f;
    smoothedPitchNorm += (targetPitch - smoothedPitchNorm) * 0.25f;

    repaint();
}

void MidiLensComponent::mouseDown(const juce::MouseEvent& e)
{
    if (!physicsStageBounds.contains(e.position))
        return;

    const float nx = (e.position.x - physicsStageBounds.getX()) / physicsStageBounds.getWidth();
    const float ny = (e.position.y - physicsStageBounds.getY()) / physicsStageBounds.getHeight();

    if (engineBank.getEngine() == SequencerEngineType::RicochetChamber)
    {
        constexpr float minX = RicochetLayout::minX;
        constexpr float maxX = RicochetLayout::maxX;
        constexpr float minY = RicochetLayout::minY;
        constexpr float maxY = RicochetLayout::maxY;
        const auto snap = engineBank.getVisualSnapshot();
        const int keyCount = juce::jlimit(2, 16, snap.wallKeyCount);

        if (ny < minY && nx >= minX && nx <= maxX)
        {
            const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(((nx - minX) / RicochetLayout::spanX) * static_cast<float>(keyCount)));
            engineBank.toggleWallKey(0, keyIdx);
            lookaheadRefreshCounter = 6;
            return;
        }
        if (ny > maxY && nx >= minX && nx <= maxX)
        {
            const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(((nx - minX) / RicochetLayout::spanX) * static_cast<float>(keyCount)));
            engineBank.toggleWallKey(2, keyIdx);
            lookaheadRefreshCounter = 6;
            return;
        }
        if (nx < minX && ny >= minY && ny <= maxY)
        {
            const float along = 1.0f - (ny - minY) / RicochetLayout::spanY;
            const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(along * static_cast<float>(keyCount)));
            engineBank.toggleWallKey(3, keyIdx);
            lookaheadRefreshCounter = 6;
            return;
        }
        if (nx > maxX && ny >= minY && ny <= maxY)
        {
            const float along = 1.0f - (ny - minY) / RicochetLayout::spanY;
            const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(along * static_cast<float>(keyCount)));
            engineBank.toggleWallKey(1, keyIdx);
            lookaheadRefreshCounter = 6;
            return;
        }
    }

    if (impulseCallback)
    {
        impulseCallback(nx, ny);
        lookaheadRefreshCounter = 6;
    }
}

void MidiLensComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (!physicsStageBounds.contains(e.position) || !impulseCallback)
        return;

    const auto eng = engineBank.getEngine();
    if (!engineSupportsDrag(eng))
        return;

    const float nx = (e.position.x - physicsStageBounds.getX()) / physicsStageBounds.getWidth();
    const float ny = (e.position.y - physicsStageBounds.getY()) / physicsStageBounds.getHeight();
    if (eng == SequencerEngineType::RicochetChamber)
    {
        if (nx < RicochetLayout::minX || nx > RicochetLayout::maxX
            || ny < RicochetLayout::minY || ny > RicochetLayout::maxY)
            return;
    }

    impulseCallback(nx, ny);
    lookaheadRefreshCounter = 6;
}

void MidiLensComponent::paint(juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat();

    // Recessed smoked 1970s CRT chassis bezel
    g.setColour(juce::Colour(0xff101315));
    g.fillRoundedRectangle(full, 6.0f);
    g.setColour(juce::Colours::black.withAlpha(0.65f));
    g.drawRoundedRectangle(full.reduced(1.5f), 5.0f, 1.5f);
    g.setColour(juce::Colour(0xff525860));
    g.drawRoundedRectangle(full.reduced(0.5f), 6.0f, 1.2f);

    const auto inner = full.reduced(8.0f);
    const float gap = 8.0f;
    const float vuWidth = juce::jlimit(126.0f, 158.0f, inner.getWidth() * 0.16f);
    const float availW = inner.getWidth() - vuWidth - gap * 2.0f;
    const float physicsPanelW = availW * 0.56f;
    const float rollPanelW = availW - physicsPanelW;

    const auto physPanelBounds = inner.withWidth(physicsPanelW);
    const auto rollPanelBounds = inner.withX(physPanelBounds.getRight() + gap).withWidth(rollPanelW);
    const auto vuPanelBounds   = inner.withX(rollPanelBounds.getRight() + gap).withWidth(vuWidth);

    const auto snap = engineBank.getVisualSnapshot();
    paintPhysicsPanel(g, physPanelBounds, snap);
    paintMidiRollPanel(g, rollPanelBounds);

    // Dual analog panel meter housing (#121417)
    g.setColour(juce::Colour(0xff121417));
    g.fillRoundedRectangle(vuPanelBounds, 4.0f);
    g.setColour(juce::Colour(0xff2c3138));
    g.drawRoundedRectangle(vuPanelBounds.reduced(0.5f), 4.0f, 1.0f);

    const auto vuInner = vuPanelBounds.reduced(6.0f);
    const float meterGap = 7.0f;
    const float meterH = (vuInner.getHeight() - meterGap) * 0.5f;
    const auto vuTop = vuInner.withHeight(meterH);
    const auto vuBot = vuInner.withY(vuTop.getBottom() + meterGap).withHeight(meterH);

    const juce::String velReadout = hasReceivedMidi ? (juce::String(lastVelocity) + "/127") : "0/127";
    const juce::String pitchReadout = hasReceivedMidi
        ? (ScaleQuantizer::midiToNoteName(lastMidiNote) + " (#" + juce::String(lastMidiNote) + ")")
        : "---";

    paintAnalogVu(g, vuTop, smoothedVu, "MIDI VEL", velReadout, vuVelDialCache);
    paintAnalogVu(g, vuBot, smoothedPitchNorm, "MIDI PITCH", pitchReadout, vuPitchDialCache);
}

void MidiLensComponent::paintPhysicsPanel(juce::Graphics& g, juce::Rectangle<float> panelBounds, const VisualSnapshot& snap)
{
    g.setColour(juce::Colour(0xff08100d));
    g.fillRoundedRectangle(panelBounds, 4.0f);

    const float headerH = 22.0f;
    const float footerH = 19.0f;
    const auto headerBounds = panelBounds.withHeight(headerH);
    const auto footerBounds = panelBounds.withTrimmedTop(panelBounds.getHeight() - footerH);
    physicsStageBounds = panelBounds.withTrimmedTop(headerH).withTrimmedBottom(footerH);

    // Header bar (#0c1411)
    g.setColour(juce::Colour(0xff0c1411));
    g.fillRect(headerBounds.reduced(1.0f, 1.0f));
    g.setColour(juce::Colour(0xff1c2b24));
    g.drawHorizontalLine(static_cast<int>(headerBounds.getBottom()), panelBounds.getX() + 1.0f, panelBounds.getRight() - 1.0f);

    const auto engine = static_cast<SequencerEngineType>(snap.engineIndex);
    const auto meta = getEngineMeta(engine);

    g.setFont(AnalogLookAndFeel::makeMonoFont(10.5f, juce::Font::bold));
    g.setColour(juce::Colour(0xff86efac));
    const juce::String titleStr = juce::String(meta.name) + " · " + juce::String(meta.model);
    g.drawText(titleStr, headerBounds.reduced(8.0f, 0.0f).withWidth(headerBounds.getWidth() * 0.56f),
               juce::Justification::centredLeft, true);

    g.setFont(AnalogLookAndFeel::makeMonoFont(9.2f, juce::Font::plain));
    g.setColour(juce::Colour(0xff8ea69a));
    g.drawText(meta.hint, headerBounds.reduced(8.0f, 0.0f).withTrimmedLeft(headerBounds.getWidth() * 0.50f),
               juce::Justification::centredRight, true);

    // Main phosphor physics stage
    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(physicsStageBounds.toNearestInt());
        paintPhysicsStage(g, physicsStageBounds, snap);
    }

    // Footer bar (#0c1411)
    g.setColour(juce::Colour(0xff0c1411));
    g.fillRect(footerBounds.reduced(1.0f, 1.0f));
    g.setColour(juce::Colour(0xff1c2b24));
    g.drawHorizontalLine(static_cast<int>(footerBounds.getY()), panelBounds.getX() + 1.0f, panelBounds.getRight() - 1.0f);

    const char* logicNames[4] = { "OFF", "AND", "OR", "XOR" };
    const char* gateNames[3]  = { "SINGLE", "MULTIPLE", "HOLD" };
    const int lIdx = juce::jlimit(0, 3, static_cast<int>(cachedCtx.phys.logicMode));
    const int gIdx = juce::jlimit(0, 2, static_cast<int>(cachedCtx.phys.gateType));

    const juce::String leftFooter = "LOGIC " + juce::String(logicNames[lIdx])
                                  + " · GATE " + juce::String(gateNames[gIdx])
                                  + " · " + (cachedCtx.isMonophonic ? "MONO" : "POLY");
    const bool frozen = loopFrozen.load(std::memory_order_relaxed);
    const juce::String rightFooter = frozen ? "LOOP LOCKED" : "LIVE PHYSICS STREAM";

    g.setFont(AnalogLookAndFeel::makeMonoFont(9.2f, juce::Font::plain));
    g.setColour(juce::Colour(0xff87a598));
    g.drawText(leftFooter, footerBounds.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);

    g.setFont(AnalogLookAndFeel::makeMonoFont(9.2f, juce::Font::bold));
    g.setColour(frozen ? juce::Colour(0xff60a5fa) : juce::Colour(0xff5eead4));
    g.drawText(rightFooter, footerBounds.reduced(8.0f, 0.0f), juce::Justification::centredRight, true);

    // Outer panel border
    g.setColour(juce::Colour(0xff24342d));
    g.drawRoundedRectangle(panelBounds.reduced(0.5f), 4.0f, 1.0f);
}

void MidiLensComponent::paintPhysicsStage(juce::Graphics& g, juce::Rectangle<float> area, const VisualSnapshot& snap)
{
    const float ox = area.getX();
    const float oy = area.getY();
    const float w  = area.getWidth();
    const float h  = area.getHeight();

    // Phosphor dark green-black CRT base
    g.setColour(juce::Colour(0xff07100c));
    g.fillRect(area);

    // Subtle 8x4 CRT calibration graticule
    g.setColour(juce::Colour(0xff2a5c48).withAlpha(0.28f));
    for (int i = 1; i < 8; ++i)
        g.drawVerticalLine(static_cast<int>(ox + w * (static_cast<float>(i) / 8.0f)), oy, oy + h);
    for (int j = 1; j < 4; ++j)
        g.drawHorizontalLine(static_cast<int>(oy + h * (static_cast<float>(j) / 4.0f)), ox, ox + w);

    const auto engine = static_cast<SequencerEngineType>(snap.engineIndex);

    switch (engine)
    {
        case SequencerEngineType::VectorPlane:
        {
            const float cw = w * 0.25f;
            const float ch = h * 0.25f;
            for (int i = 0; i < 16; ++i)
            {
                const int r = i / 4;
                const int c = i % 4;
                const float cx = ox + static_cast<float>(c) * cw;
                const float cy = oy + static_cast<float>(r) * ch;
                const float flash = snap.cellFlash[static_cast<size_t>(i)];

                g.setColour(juce::Colour(0xfff5a623).withAlpha(0.04f + flash * 0.36f));
                g.fillRect(cx + 3.0f, cy + 3.0f, cw - 6.0f, ch - 6.0f);

                g.setColour(flash > 0.1f ? juce::Colour(0xfffbbf24).withAlpha(0.72f)
                                         : juce::Colour(0xff3e8066).withAlpha(0.32f));
                g.drawRect(cx + 3.0f, cy + 3.0f, cw - 6.0f, ch - 6.0f, 1.0f);

                // Pitch bar inside each matrix cell
                const float pv = juce::jlimit(0.05f, 1.0f, snap.cellValues[static_cast<size_t>(i)]);
                g.setColour(juce::Colour(0xff5eead4).withAlpha(0.30f + flash * 0.45f));
                g.fillRect(cx + 8.0f, cy + ch - 9.0f, (cw - 16.0f) * pv, 3.0f);
            }

            // Decaying phosphor momentum trail
            for (size_t i = 1; i < kTrailLen; ++i)
            {
                const auto& p0 = primaryTrail[i - 1];
                const auto& p1 = primaryTrail[i];
                if (p0.alpha > 0.02f && p1.alpha > 0.02f)
                {
                    g.setColour(juce::Colour(0xfffbbf24).withAlpha(p1.alpha * 0.68f));
                    g.drawLine(ox + p0.x * w, oy + p0.y * h,
                               ox + p1.x * w, oy + p1.y * h, 1.0f + p1.alpha * 1.8f);
                }
            }

            if (snap.particleCount >= 1)
                drawGlowOrb(g, ox + snap.particles[0].x * w, oy + snap.particles[0].y * h, 8.0f, juce::Colour(0xfffbbf24));
            break;
        }

        case SequencerEngineType::GaltonDrop:
        {
            // 4 staggered rows of machined Galton pins
            for (int row = 0; row < 4; ++row)
            {
                const float py = oy + (0.22f + static_cast<float>(row) * 0.18f) * h;
                const int pegs = 4 + (row % 2);
                for (int col = 0; col < pegs; ++col)
                {
                    const float px = ox + ((static_cast<float>(col) + 0.5f) / static_cast<float>(pegs)) * w;
                    g.setColour(juce::Colour(0xff8fa399));
                    g.fillEllipse(px - 3.8f, py - 3.8f, 7.6f, 7.6f);
                    g.setColour(juce::Colours::white.withAlpha(0.32f));
                    g.drawEllipse(px - 3.8f, py - 3.8f, 7.6f, 7.6f, 0.9f);
                }
            }

            // 16 bottom collector bins with flash animation
            const float binW = w / 16.0f;
            for (int i = 0; i < 16; ++i)
            {
                const float fl = snap.cellFlash[static_cast<size_t>(i)];
                const float bh = 14.0f + fl * 12.0f;
                g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.14f + fl * 0.72f));
                g.fillRect(ox + static_cast<float>(i) * binW + 1.0f, oy + h - bh - 1.0f, binW - 2.0f, bh);
                g.setColour(juce::Colour(0xfffbbf24).withAlpha(0.22f + fl * 0.6f));
                g.drawRect(ox + static_cast<float>(i) * binW + 1.0f, oy + h - bh - 1.0f, binW - 2.0f, bh, 0.8f);
            }

            // Falling glowing spheres + phosphor trails
            const int count = juce::jmin(snap.particleCount, 6);
            for (int i = 0; i < count; ++i)
            {
                const auto& tr = multiTrails[static_cast<size_t>(i)];
                for (size_t k = 1; k < tr.size(); ++k)
                {
                    if (tr[k - 1].alpha > 0.04f && tr[k].alpha > 0.04f)
                    {
                        g.setColour(juce::Colour(0xfffbbf24).withAlpha(tr[k].alpha * 0.42f));
                        g.drawLine(ox + tr[k - 1].x * w, oy + tr[k - 1].y * h,
                                   ox + tr[k].x * w, oy + tr[k].y * h, 1.8f);
                    }
                }
                const auto& p = snap.particles[static_cast<size_t>(i)];
                drawGlowOrb(g, ox + p.x * w, oy + p.y * h, 5.5f,
                            p.energy > 0.7f ? juce::Colour(0xfffde047) : juce::Colour(0xfff59e0b));
            }
            break;
        }

        case SequencerEngineType::FlywheelRegister:
        {
            const float cx = ox + w * 0.5f;
            const float cy = oy + h * 0.5f;
            const float outerR = juce::jmin(w, h) * 0.39f;
            const float innerR = outerR * 0.62f;

            // Dual concentric orbital tracks
            g.setColour(juce::Colour(0xff5eead4).withAlpha(0.24f));
            g.drawEllipse(cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f, 1.4f);
            g.drawEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 1.4f);

            // Fixed 12-o'clock amber magnetic read head
            g.setColour(juce::Colour(0xfff59e0b));
            g.drawLine(cx, cy - outerR - 11.0f, cx, cy - innerR + 8.0f, 2.2f);
            juce::Path headTri;
            headTri.addTriangle(cx - 4.5f, cy - outerR - 11.0f, cx + 4.5f, cy - outerR - 11.0f, cx, cy - outerR - 5.0f);
            g.fillPath(headTri);

            // 16 shift-register bit spokes and glowing orbs
            for (int i = 0; i < 16; ++i)
            {
                const float a = snap.secondaryPhase + static_cast<float>(i) * (juce::MathConstants<float>::twoPi / 16.0f);
                const bool on = ((snap.shiftRegisterBits >> static_cast<unsigned>(i)) & 1u) != 0u;
                const float r = on ? outerR : innerR;
                const float px = cx + std::cos(a) * r;
                const float py = cy + std::sin(a) * r;

                g.setColour(on ? juce::Colour(0xfff59e0b).withAlpha(0.36f)
                               : juce::Colour(0xff41735f).withAlpha(0.22f));
                g.drawLine(cx, cy, px, py, 1.1f);
                drawGlowOrb(g, px, py, on ? 5.6f : 3.2f, on ? juce::Colour(0xfffbbf24) : juce::Colour(0xff34d399));
            }

            // Center dark register readout hub
            const float hubR = 23.0f;
            g.setColour(juce::Colour(0xff07100c));
            g.fillEllipse(cx - hubR, cy - hubR, hubR * 2.0f, hubR * 2.0f);
            g.setColour(snap.regFlipFlash > 0.15f ? juce::Colour(0xfffbbf24) : juce::Colour(0xff3d705c));
            g.drawEllipse(cx - hubR, cy - hubR, hubR * 2.0f, hubR * 2.0f, 1.5f);

            const juce::String hexStr = "0x" + juce::String::toHexString(static_cast<int>(snap.shiftRegisterBits)).toUpperCase().paddedLeft('0', 4);
            g.setColour(juce::Colour(0xfffcd34d));
            g.setFont(AnalogLookAndFeel::makeMonoFont(9.5f, juce::Font::bold));
            g.drawText(hexStr, juce::Rectangle<float>(cx - hubR, cy - 7.0f, hubR * 2.0f, 14.0f), juce::Justification::centred);
            break;
        }

        case SequencerEngineType::DoublePendulum:
        {
            const float px = ox + w * 0.5f;
            const float py = oy + h * 0.34f;
            const float armLen = juce::jmin(w, h) * 0.28f;
            const float x1 = px + armLen * std::sin(snap.pendulumAngle1);
            const float y1 = py + armLen * std::cos(snap.pendulumAngle1);
            const float x2 = x1 + armLen * std::sin(snap.pendulumAngle2);
            const float y2 = y1 + armLen * std::cos(snap.pendulumAngle2);

            // Dashed vertical amber trigger plane crosshair
            g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.35f));
            for (float dy = oy + 2.0f; dy < oy + h - 2.0f; dy += 8.0f)
                g.drawLine(px, dy, px, std::min(oy + h, dy + 4.0f), 1.1f);

            // Decaying phosphor teal lower-bob trace
            for (size_t i = 1; i < kTrailLen; ++i)
            {
                const auto& p0 = primaryTrail[i - 1];
                const auto& p1 = primaryTrail[i];
                if (p0.alpha > 0.02f && p1.alpha > 0.02f)
                {
                    g.setColour(juce::Colour(0xff5eead4).withAlpha(p1.alpha * 0.68f));
                    g.drawLine(ox + p0.x * w, oy + p0.y * h,
                               ox + p1.x * w, oy + p1.y * h, 1.0f + p1.alpha * 1.4f);
                }
            }

            // Machined brass/steel arms
            g.setColour(juce::Colour(0xffd4b27a));
            g.drawLine(px, py, x1, y1, 2.8f);
            g.drawLine(x1, y1, x2, y2, 2.8f);

            drawGlowOrb(g, px, py, 4.0f, juce::Colour(0xff94a3b8));
            drawGlowOrb(g, x1, y1, 6.5f, juce::Colour(0xfff59e0b));
            drawGlowOrb(g, x2, y2, 8.5f, juce::Colour(0xfffde047));
            break;
        }

        case SequencerEngineType::GravityFlock:
        {
            // 6 pulsing teal gravity well rings
            for (size_t i = 0; i < 6; ++i)
            {
                const float ax = ox + snap.attractorX[i] * w;
                const float ay = oy + snap.attractorY[i] * h;
                g.setColour(juce::Colour(0xff5eead4).withAlpha(0.32f));
                g.drawEllipse(ax - 13.0f, ay - 13.0f, 26.0f, 26.0f, 1.4f);
                g.setColour(juce::Colour(0xff5eead4).withAlpha(0.14f));
                g.drawEllipse(ax - 21.0f, ay - 21.0f, 42.0f, 42.0f, 0.9f);
            }

            // Constellation tethers, phosphor trails & glowing boids
            const int count = juce::jmin(snap.particleCount, 8);
            for (int i = 0; i < count; ++i)
            {
                const auto& b = snap.particles[static_cast<size_t>(i)];
                const float bx = ox + b.x * w;
                const float by = oy + b.y * h;
                const float ax = ox + snap.attractorX[static_cast<size_t>(i % 6)] * w;
                const float ay = oy + snap.attractorY[static_cast<size_t>(i % 6)] * h;

                g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.24f));
                g.drawLine(bx, by, ax, ay, 1.0f);

                const auto& tr = multiTrails[static_cast<size_t>(i)];
                for (size_t k = 1; k < tr.size(); ++k)
                {
                    if (tr[k - 1].alpha > 0.04f && tr[k].alpha > 0.04f)
                    {
                        g.setColour(juce::Colour(0xfffbbf24).withAlpha(tr[k].alpha * 0.40f));
                        g.drawLine(ox + tr[k - 1].x * w, oy + tr[k - 1].y * h,
                                   ox + tr[k].x * w, oy + tr[k].y * h, 1.4f);
                    }
                }
                drawGlowOrb(g, bx, by, 5.2f, b.energy > 0.65f ? juce::Colour(0xfffde047) : juce::Colour(0xff5eead4));
            }
            break;
        }

        case SequencerEngineType::BallisticRails:
        {
            for (size_t i = 0; i < 4; ++i)
            {
                const float y = oy + (0.18f + static_cast<float>(i) * 0.21f) * h;
                const float fl = snap.railFlash[i];

                // Horizontal glowing rail
                g.setColour(juce::Colour(0xff5eead4).withAlpha(0.32f + fl * 0.52f));
                g.drawLine(ox + w * 0.06f, y, ox + w * 0.94f, y, 2.0f);

                // Elastic end bumpers
                g.setColour(fl > 0.2f ? juce::Colour(0xfffbbf24) : juce::Colour(0xff4a6b5e));
                g.fillRect(ox + w * 0.048f, y - 9.0f, 5.0f, 18.0f);
                g.fillRect(ox + w * 0.94f,  y - 9.0f, 5.0f, 18.0f);

                // Center ratchet trigger zone
                g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.36f));
                g.drawRect(ox + w * 0.44f, y - 11.0f, w * 0.12f, 22.0f, 1.0f);

                drawGlowOrb(g, ox + snap.railPos[i] * w, y, 7.0f,
                            i == 0 ? juce::Colour(0xfffde047) : juce::Colour(0xfff59e0b));
            }
            break;
        }

        case SequencerEngineType::RippleTank:
        {
            const float cw = w * 0.25f;
            const float ch = h * 0.25f;
            const float maxR = juce::jmin(cw, ch) * 0.44f;
            for (int i = 0; i < 16; ++i)
            {
                const int r = i / 4;
                const int c = i % 4;
                const float amp = snap.waveHeight[static_cast<size_t>(i)];
                const float mag = std::abs(amp);
                const float cellX = ox + static_cast<float>(c) * cw;
                const float cellY = oy + static_cast<float>(r) * ch;
                const float cx = cellX + cw * 0.5f;
                const float cy = cellY + ch * 0.5f;

                const juce::Colour baseCol = (amp >= 0.0f) ? juce::Colour(0xfff59e0b) : juce::Colour(0xff5eead4);
                g.setColour(baseCol.withAlpha(0.08f + mag * 0.52f));
                g.fillRect(cellX + 3.5f, cellY + 3.5f, cw - 7.0f, ch - 7.0f);

                g.setColour(baseCol.withAlpha(0.68f));
                const float rad = juce::jmin(maxR, 5.5f + mag * (maxR - 5.5f));
                g.drawEllipse(cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, 1.5f);
            }
            break;
        }

        case SequencerEngineType::LissajousLoom:
        {
            // Smooth continuous multi-segment Lissajous ribbon curve
            juce::Path ribbon;
            constexpr int kSegments = 64;
            for (int i = 0; i <= kSegments; ++i)
            {
                const float t = static_cast<float>(i) / static_cast<float>(kSegments);
                const float x = ox + (0.5f + 0.38f * std::sin(snap.phase + t * 2.4f)) * w;
                const float y = oy + (0.5f + 0.36f * std::cos(snap.lissajousPhaseB * 1.5f + t * 3.1f)) * h;
                if (i == 0)
                    ribbon.startNewSubPath(x, y);
                else
                    ribbon.lineTo(x, y);
            }
            g.setColour(juce::Colour(0xff5eead4).withAlpha(0.24f));
            g.strokePath(ribbon, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(juce::Colour(0xff5eead4));
            g.strokePath(ribbon, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // 12 traveling harmonic spline nodes
            for (int i = 0; i < 12; ++i)
            {
                const float t = static_cast<float>(i) / 11.0f;
                const float x = ox + (0.5f + 0.38f * std::sin(snap.phase + t * 2.4f)) * w;
                const float y = oy + (0.5f + 0.36f * std::cos(snap.lissajousPhaseB * 1.5f + t * 3.1f)) * h;
                drawGlowOrb(g, x, y, i == 0 ? 7.8f : 4.0f,
                            i == 0 ? juce::Colour(0xfffde047) : juce::Colour(0xfff59e0b));
            }
            break;
        }

        case SequencerEngineType::PlanetaryGears:
        {
            const float cx = ox + w * 0.5f;
            const float cy = oy + h * 0.52f;
            const float minDim = juce::jmin(w, h);
            const float radii[3] = { minDim * 0.17f, minDim * 0.29f, minDim * 0.41f };

            // Fixed 12-o'clock amber striker sensor
            g.setColour(juce::Colour(0xfffbbf24));
            g.drawLine(cx, cy - radii[2] - 10.0f, cx, cy, 2.0f);

            for (size_t ring = 0; ring < 3; ++ring)
            {
                const float r = radii[ring];
                const float fl = snap.gearFlash[ring];
                g.setColour(juce::Colour(0xffdaae66).withAlpha(0.36f + fl * 0.64f));
                g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 2.0f);

                const int pulses = juce::jlimit(2, 16, snap.gearPulses[ring]);
                for (int k = 0; k < pulses; ++k)
                {
                    const float a = snap.gearAngles[ring] + static_cast<float>(k) * (juce::MathConstants<float>::twoPi / static_cast<float>(pulses));
                    const float px = cx + std::cos(a) * r;
                    const float py = cy + std::sin(a) * r;
                    drawGlowOrb(g, px, py, k == 0 ? 5.6f : 3.6f,
                                ring == 1 ? juce::Colour(0xff5eead4) : juce::Colour(0xfffbbf24));
                }
            }
            break;
        }

        case SequencerEngineType::MarkovWeb:
        {
            const float cx = ox + w * 0.5f;
            const float cy = oy + h * 0.5f;
            const float r = juce::jmin(w, h) * 0.36f;

            std::array<juce::Point<float>, 8> nodes {};
            for (int i = 0; i < 8; ++i)
            {
                const float a = static_cast<float>(i) * (juce::MathConstants<float>::twoPi / 8.0f) - juce::MathConstants<float>::halfPi;
                nodes[static_cast<size_t>(i)] = { cx + std::cos(a) * r, cy + std::sin(a) * r };
            }

            // Weighted primary + secondary probability filaments
            for (size_t i = 0; i < 8; ++i)
            {
                const auto& a = nodes[i];
                const auto& n1 = nodes[(i + 1) % 8];
                const auto& n2 = nodes[(i + 2) % 8];
                g.setColour(juce::Colour(0xff469176).withAlpha(0.38f));
                g.drawLine(a.x, a.y, n1.x, n1.y, 1.2f);
                g.setColour(juce::Colour(0xfff59e0b).withAlpha(0.18f));
                g.drawLine(a.x, a.y, n2.x, n2.y, 1.0f);
            }

            const int srcIdx = juce::jlimit(0, 7, snap.markovNode);
            const int dstIdx = juce::jlimit(0, 7, snap.markovTarget);

            for (int i = 0; i < 8; ++i)
            {
                const bool active = (i == dstIdx);
                drawGlowOrb(g, nodes[static_cast<size_t>(i)].x, nodes[static_cast<size_t>(i)].y,
                            active ? 6.8f : 4.5f, active ? juce::Colour(0xfffde047) : juce::Colour(0xff34d399));
            }

            const auto& src = nodes[static_cast<size_t>(srcIdx)];
            const auto& dst = nodes[static_cast<size_t>(dstIdx)];
            const float t = snap.markovLerp * snap.markovLerp * (3.0f - 2.0f * snap.markovLerp);
            const float bx = src.x + (dst.x - src.x) * t;
            const float by = src.y + (dst.y - src.y) * t;

            g.setColour(juce::Colour(0xfffbbf24).withAlpha(0.75f));
            g.drawLine(src.x, src.y, bx, by, 2.0f);
            drawGlowOrb(g, bx, by, 7.6f, juce::Colour(0xfffbbf24));
            break;
        }

        case SequencerEngineType::RicochetChamber:
        default:
        {
            const float sideW = w * RicochetLayout::minX;
            const float topH  = h * RicochetLayout::minY;
            const float innerX = ox + sideW;
            const float innerY = oy + topH;
            const float innerW = w - sideW * 2.0f;
            const float innerH = h - topH * 2.0f;
            const int keyCount = juce::jlimit(2, 16, snap.wallKeyCount);
            refreshCachedWallLabels(snap, keyCount);

            // Inner chamber border
            g.setColour(juce::Colour(0xff487e66).withAlpha(0.45f));
            g.drawRect(innerX, innerY, innerW, innerH, 1.0f);

            // 4 corner machined brass posts separating the independent wall keyboards
            const float cornerCoords[4][2] = {
                { ox, oy },
                { ox + w - sideW, oy },
                { ox, oy + h - topH },
                { ox + w - sideW, oy + h - topH }
            };
            for (const auto& cc : cornerCoords)
            {
                g.setColour(juce::Colour(0xff18241f));
                g.fillRect(cc[0] + 1.0f, cc[1] + 1.0f, sideW - 2.0f, topH - 2.0f);
                g.setColour(juce::Colour(0xff3c5a4d));
                g.drawRect(cc[0] + 1.0f, cc[1] + 1.0f, sideW - 2.0f, topH - 2.0f, 1.0f);
            }

            auto drawKeyRect = [&](juce::Rectangle<float> r, int wallIdx, int keyIdx) {
                const auto& cfg = snap.wallConfigs[static_cast<size_t>(wallIdx)];
                const bool keyOn = ((cfg.keyMask >> static_cast<unsigned>(keyIdx)) & 1u) != 0u;
                const float flash = snap.wallKeyFlash[static_cast<size_t>(wallIdx)][static_cast<size_t>(keyIdx)];
                const bool isVert = (wallIdx == 1 || wallIdx == 3);
                const juce::Colour baseCol = isVert ? juce::Colour(0xff5eead4) : juce::Colour(0xfff5a623);

                const auto kr = r.reduced(1.0f);
                if (!cfg.enabled)
                {
                    g.setColour(juce::Colour(0xff161c1e).withAlpha(0.85f));
                    g.fillRect(kr);
                    g.setColour(juce::Colour(0xff364246).withAlpha(0.5f));
                    g.drawRect(kr, 0.8f);
                    return;
                }

                if (!keyOn)
                {
                    g.setColour(juce::Colour(0xff121a18).withAlpha(0.90f));
                    g.fillRect(kr);
                    g.setColour(juce::Colour(0xff385048).withAlpha(0.4f));
                    g.drawRect(kr, 0.8f);
                    // Subtle muted diagonal crosshatch
                    g.setColour(juce::Colour(0xff5a6e66).withAlpha(0.32f));
                    g.drawLine(kr.getX() + 2.0f, kr.getY() + 2.0f, kr.getRight() - 2.0f, kr.getBottom() - 2.0f, 0.9f);
                    return;
                }

                g.setColour(baseCol.withAlpha(0.14f + flash * 0.72f));
                g.fillRect(kr);
                g.setColour(flash > 0.12f ? juce::Colour(0xfffffbeb).withAlpha(0.55f + flash * 0.45f)
                                          : baseCol.withAlpha(0.46f));
                g.drawRect(kr, flash > 0.12f ? 1.4f : 0.9f);

                const bool canFitLabel = isVert ? (kr.getHeight() >= 11.5f) : (kr.getWidth() >= 20.0f);
                if (canFitLabel)
                {
                    const float fontSz = (isVert && kr.getHeight() < 16.0f) ? 7.5f : 8.5f;
                    g.setFont(AnalogLookAndFeel::makeMonoFont(fontSz, juce::Font::bold));
                    g.setColour(flash > 0.25f ? juce::Colour(0xff07100c) : juce::Colour(0xffe2ece6).withAlpha(0.88f));
                    g.drawText(cachedWallLabels[static_cast<size_t>(wallIdx)][static_cast<size_t>(keyIdx)],
                               kr, juce::Justification::centred, false);
                }
            };

            const float hStep = innerW / static_cast<float>(keyCount);
            const float vStep = innerH / static_cast<float>(keyCount);
            for (int k = 0; k < keyCount; ++k)
            {
                drawKeyRect({ innerX + static_cast<float>(k) * hStep, oy, hStep, topH }, 0, k);
                drawKeyRect({ innerX + static_cast<float>(k) * hStep, innerY + innerH, hStep, topH }, 2, k);
                const float vy = innerY + innerH - static_cast<float>(k + 1) * vStep;
                drawKeyRect({ ox, vy, sideW, vStep }, 3, k);
                drawKeyRect({ innerX + innerW, vy, sideW, vStep }, 1, k);
            }

            // 3 glowing bouncing balls + phosphor trails
            const juce::Colour ballCols[3] = {
                juce::Colour(0xfffde047),
                juce::Colour(0xfff59e0b),
                juce::Colour(0xff5eead4)
            };
            const int count = juce::jmin(snap.particleCount, 3);
            for (int i = 0; i < count; ++i)
            {
                const auto& tr = multiTrails[static_cast<size_t>(i)];
                for (size_t k = 1; k < tr.size(); ++k)
                {
                    if (tr[k - 1].alpha > 0.04f && tr[k].alpha > 0.04f)
                    {
                        g.setColour(ballCols[i].withAlpha(tr[k].alpha * 0.45f));
                        g.drawLine(ox + tr[k - 1].x * w, oy + tr[k - 1].y * h,
                                   ox + tr[k].x * w, oy + tr[k].y * h, 1.8f);
                    }
                }
                const auto& p = snap.particles[static_cast<size_t>(i)];
                drawGlowOrb(g, ox + p.x * w, oy + p.y * h, 6.2f, ballCols[i]);
            }
            break;
        }
    }
}

void MidiLensComponent::paintMidiRollPanel(juce::Graphics& g, juce::Rectangle<float> panelBounds)
{
    g.setColour(juce::Colour(0xff0a0d10));
    g.fillRoundedRectangle(panelBounds, 4.0f);

    const float headerH = 22.0f;
    const float footerH = 19.0f;
    const auto headerBounds = panelBounds.withHeight(headerH);
    const auto footerBounds = panelBounds.withTrimmedTop(panelBounds.getHeight() - footerH);
    const auto rollArea = panelBounds.withTrimmedTop(headerH).withTrimmedBottom(footerH);

    // Header bar (#0d1115)
    g.setColour(juce::Colour(0xff0d1115));
    g.fillRect(headerBounds.reduced(1.0f, 1.0f));
    g.setColour(juce::Colour(0xff1d232b));
    g.drawHorizontalLine(static_cast<int>(headerBounds.getBottom()), panelBounds.getX() + 1.0f, panelBounds.getRight() - 1.0f);

    g.setFont(AnalogLookAndFeel::makeMonoFont(10.5f, juce::Font::bold));
    g.setColour(juce::Colour(0xfff3b64c));
    g.drawText("Real-Time MIDI Lens", headerBounds.reduced(8.0f, 0.0f).withWidth(headerBounds.getWidth() * 0.54f),
               juce::Justification::centredLeft, true);

    juce::String liveStr = "Awaiting MIDI";
    if (hasReceivedMidi)
    {
        liveStr = ScaleQuantizer::midiToNoteName(lastMidiNote) + " · VEL " + juce::String(lastVelocity);
        if (lastRatchets > 1)
            liveStr += " · " + juce::String(lastRatchets) + "x";
        if (lastGlide)
            liveStr += " · GLIDE";
    }
    g.setFont(AnalogLookAndFeel::makeMonoFont(9.5f, juce::Font::plain));
    g.setColour(juce::Colour(0xffcfd6de));
    g.drawText(liveStr, headerBounds.reduced(8.0f, 0.0f).withTrimmedLeft(headerBounds.getWidth() * 0.44f),
               juce::Justification::centredRight, true);

    // Centered playhead piano roll
    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(rollArea.toNearestInt());
        paintMidiRoll(g, rollArea);
    }

    // Footer bar (#0d1115)
    g.setColour(juce::Colour(0xff0d1115));
    g.fillRect(footerBounds.reduced(1.0f, 1.0f));
    g.setColour(juce::Colour(0xff1d232b));
    g.drawHorizontalLine(static_cast<int>(footerBounds.getY()), panelBounds.getX() + 1.0f, panelBounds.getRight() - 1.0f);

    const int gateInt = static_cast<int>(std::round(cachedCtx.gatePct));
    const juce::String gateStr = "GATE " + juce::String(gateInt) + "%" + (gateInt > 100 ? " (LEGATO)" : "");
    const juce::String durStr = "DUR " + juce::String(ScaleQuantizer::formatDurationLabel(cachedCtx.durationBeats));

    g.setFont(AnalogLookAndFeel::makeMonoFont(9.2f, juce::Font::plain));
    g.setColour(juce::Colour(0xff909ca8));
    g.drawText(gateStr, footerBounds.reduced(8.0f, 0.0f), juce::Justification::centredLeft, true);
    g.drawText(durStr,  footerBounds.reduced(8.0f, 0.0f), juce::Justification::centredRight, true);

    // Outer border (highlights sky-blue when loop frozen)
    const bool frozen = loopFrozen.load(std::memory_order_relaxed);
    g.setColour(frozen ? juce::Colour(0xff60a5fa).withAlpha(0.55f) : juce::Colour(0xff29313a));
    g.drawRoundedRectangle(panelBounds.reduced(0.5f), 4.0f, frozen ? 1.4f : 1.0f);
}

void MidiLensComponent::paintMidiRoll(juce::Graphics& g, juce::Rectangle<float> area)
{
    const float centerX = area.getCentreX();
    const float halfW = area.getWidth() * 0.5f - 4.0f;
    const float halfWindowSec = 2.4f;

    // Left (past) dark CRT glass + right (upcoming lookahead) subtly tinted glass
    g.setColour(juce::Colour(0xff090c0f));
    g.fillRect(area);

    g.setColour(juce::Colour(0xff0d1418));
    g.fillRect(centerX, area.getY(), area.getRight() - centerX, area.getHeight());

    // Scrolling beat grid lines
    const double beatSec = 60.0 / std::max(40.0, cachedBpm);
    const double firstLine = std::floor((displaySimTimeSec - halfWindowSec) / beatSec) * beatSec;
    g.setColour(juce::Colour(0xff26303a).withAlpha(0.42f));
    for (double t = firstLine; t <= displaySimTimeSec + halfWindowSec + beatSec; t += beatSec)
    {
        const float gx = centerX + static_cast<float>((t - displaySimTimeSec) / halfWindowSec) * halfW;
        if (gx > area.getX() + 1.0f && gx < area.getRight() - 1.0f)
            g.drawVerticalLine(static_cast<int>(gx), area.getY(), area.getBottom());
    }

    // Horizontal octave guide lines
    g.setColour(juce::Colour(0xff1e262e));
    for (int oct = 0; oct < 5; ++oct)
    {
        const float y = area.getBottom() - (static_cast<float>(oct + 1) / 6.0f) * area.getHeight();
        g.drawHorizontalLine(static_cast<int>(y), area.getX(), area.getRight());
    }

    // 1) Played / currently sounding note bars (scrolling left from centerX)
    for (const auto& ev : history)
    {
        if (!ev.active)
            continue;

        const float xStart = centerX - (ev.ageSeconds / halfWindowSec) * halfW;
        const float barW = juce::jmax(6.0f, (ev.durationSeconds / halfWindowSec) * halfW);
        const float xEnd = xStart + barW;
        if (xEnd < area.getX() || xStart > area.getRight())
            continue;

        const float normNote = juce::jlimit(0.0f, 1.0f, static_cast<float>(ev.midiNote - 24) / 72.0f);
        const float y = area.getBottom() - 12.0f - normNote * (area.getHeight() - 26.0f);
        const float velAlpha = juce::jlimit(0.40f, 1.0f, static_cast<float>(ev.velocity) / 127.0f);
        const bool crossing = (xStart <= centerX && xEnd >= centerX);

        const auto barColor = ev.fromLoop ? juce::Colour(0xff60a5fa)
                            : ev.accent   ? juce::Colour(0xfffde047)
                            : ev.glide    ? juce::Colour(0xff5eead4)
                                          : juce::Colour(0xffe09026);

        const float drawL = juce::jmax(area.getX(), xStart);
        const float drawR = juce::jmin(area.getRight(), xEnd);
        if (drawR > drawL)
        {
            g.setColour(barColor.withAlpha(velAlpha));
            g.fillRoundedRectangle(drawL, y - 3.5f, drawR - drawL, 7.0f, 2.0f);

            if (crossing)
            {
                g.setColour(juce::Colour(0xfffffbeb).withAlpha(0.92f));
                g.drawRoundedRectangle(drawL, y - 3.5f, drawR - drawL, 7.0f, 2.0f, 1.0f);
            }
        }

        if (ev.ratchets > 1)
        {
            g.setColour(juce::Colour(0xff090c0f));
            for (int r = 1; r < ev.ratchets; ++r)
            {
                const float rx = xStart + (barW * static_cast<float>(r) / static_cast<float>(ev.ratchets));
                if (rx > area.getX() && rx < area.getRight())
                    g.drawVerticalLine(static_cast<int>(rx), y - 3.5f, y + 3.5f);
            }
        }
    }

    // 2) Upcoming lookahead note bars (right of centerX approaching playhead)
    for (size_t i = 0; i < upcomingCount; ++i)
    {
        const auto& ev = upcoming[i];
        const float remSec = ev.offsetSeconds - upcomingElapsedSec;
        if (remSec <= 0.005f || remSec > halfWindowSec + 0.25f)
            continue;

        const float xStart = centerX + (remSec / halfWindowSec) * halfW;
        const float barW = juce::jmax(6.0f, (ev.durationSeconds / halfWindowSec) * halfW);
        const float xEnd = xStart + barW;
        if (xStart > area.getRight() || xEnd < centerX)
            continue;

        const float normNote = juce::jlimit(0.0f, 1.0f, static_cast<float>(ev.midiNote - 24) / 72.0f);
        const float y = area.getBottom() - 12.0f - normNote * (area.getHeight() - 26.0f);
        const float velAlpha = juce::jlimit(0.40f, 1.0f, static_cast<float>(ev.velocity) / 127.0f);

        const auto barColor = ev.fromLoop ? juce::Colour(0xff60a5fa)
                            : ev.accent   ? juce::Colour(0xfffde047)
                            : ev.glide    ? juce::Colour(0xff5eead4)
                                          : juce::Colour(0xfff59e0b);

        const float drawL = juce::jmax(centerX, xStart);
        const float drawR = juce::jmin(area.getRight(), xEnd);
        if (drawR > drawL)
        {
            g.setColour(barColor.withAlpha(velAlpha * 0.40f));
            g.fillRoundedRectangle(drawL, y - 3.5f, drawR - drawL, 7.0f, 2.0f);

            g.setColour(barColor.withAlpha(juce::jmin(1.0f, velAlpha * 0.85f)));
            g.drawRoundedRectangle(drawL, y - 3.5f, drawR - drawL, 7.0f, 2.0f, 1.0f);

            // Bright leading strike edge
            g.fillRect(drawL, y - 3.5f, 2.0f, 7.0f);
        }

        if (ev.ratchets > 1)
        {
            g.setColour(juce::Colour(0xff090c0f));
            for (int r = 1; r < ev.ratchets; ++r)
            {
                const float rx = xStart + (barW * static_cast<float>(r) / static_cast<float>(ev.ratchets));
                if (rx > centerX && rx < area.getRight())
                    g.drawVerticalLine(static_cast<int>(rx), y - 3.5f, y + 3.5f);
            }
        }
    }

    // 3) Center Playhead Glow + Reticle Line + Top/Bottom Triangles
    juce::ColourGradient beamGlow(juce::Colour(0xfff59e0b).withAlpha(0.18f), centerX, area.getCentreY(),
                                  juce::Colour(0x00f59e0b), centerX + 11.0f, area.getCentreY(), true);
    g.setGradientFill(beamGlow);
    g.fillRect(centerX - 11.0f, area.getY(), 22.0f, area.getHeight());

    g.setColour(juce::Colour(0xfffbbf24).withAlpha(0.90f));
    g.drawLine(centerX, area.getY(), centerX, area.getBottom(), 1.6f);

    juce::Path topTri, botTri;
    topTri.addTriangle(centerX - 4.5f, area.getY(), centerX + 4.5f, area.getY(), centerX, area.getY() + 6.0f);
    botTri.addTriangle(centerX - 4.5f, area.getBottom(), centerX + 4.5f, area.getBottom(), centerX, area.getBottom() - 6.0f);
    g.fillPath(topTri);
    g.fillPath(botTri);

    // Subtle PAST / UPCOMING legends
    g.setFont(AnalogLookAndFeel::makeMonoFont(8.5f, juce::Font::bold));
    g.setColour(juce::Colour(0xff94a3b8).withAlpha(0.62f));
    g.drawText("PAST",     area.reduced(6.0f, 3.0f).withHeight(11.0f), juce::Justification::centredLeft);
    g.drawText("UPCOMING", area.reduced(6.0f, 3.0f).withHeight(11.0f), juce::Justification::centredRight);
}

void MidiLensComponent::refreshCachedWallLabels(const VisualSnapshot& snap, int keyCount)
{
    const int activeBar = cachedChordSnap.enabled ? cachedChordSnap.getBarIndexForBeat(cachedCtx.chordBeatPosition) : -1;
    uint64_t hash = 1469598103934665603ULL;
    auto mix = [&](uint64_t v) noexcept {
        hash ^= v;
        hash *= 1099511628211ULL;
    };
    mix(static_cast<uint64_t>(keyCount));
    mix(static_cast<uint64_t>(cachedCtx.rootSemi));
    mix(static_cast<uint64_t>(cachedCtx.scaleType));
    mix(static_cast<uint64_t>(cachedCtx.baseOct));
    mix(static_cast<uint64_t>(cachedCtx.octSpan));
    mix(static_cast<uint64_t>(activeBar + 2));
    mix(static_cast<uint64_t>(cachedChordSnap.revision));
    mix(static_cast<uint64_t>(cachedChordSnap.enabled ? 1 : 0));
    mix(static_cast<uint64_t>(cachedChordSnap.chordTonesOnly ? 1 : 0));
    for (size_t w = 0; w < 4; ++w)
    {
        mix(static_cast<uint64_t>(snap.wallConfigs[w].octaveOffset + 8));
        mix(static_cast<uint64_t>(snap.wallConfigs[w].orderMode));
    }

    if (hash == cachedWallLabelsKey)
        return;
    cachedWallLabelsKey = hash;

    for (int w = 0; w < 4; ++w)
    {
        const auto& cfg = snap.wallConfigs[static_cast<size_t>(w)];
        const int shiftedOct = juce::jlimit(1, 6, cachedCtx.baseOct + cfg.octaveOffset);
        for (int k = 0; k < keyCount; ++k)
        {
            const float pitchNorm = RicochetLayout::computeWallKeyPitchNorm(k, keyCount, cfg.orderMode);
            const int midi = cachedChordSnap.quantizeForBeat(
                pitchNorm, cachedCtx.chordBeatPosition, cachedCtx.rootSemi, cachedCtx.scaleType,
                shiftedOct, cachedCtx.octSpan, keyCount);
            cachedWallLabels[static_cast<size_t>(w)][static_cast<size_t>(k)] = ScaleQuantizer::midiToNoteName(midi);
        }
    }
}

/** Renders the backlit 1970s VU meter dial face into an offscreen cache at physical Retina resolution. */
void MidiLensComponent::ensureVuDialCache(juce::Image& cache, int w, int h, bool isVel, float backingScale)
{
    if (w <= 4 || h <= 4)
        return;

    const float scale = juce::jlimit(1.0f, 3.0f, backingScale);
    const int pxW = juce::jmax(1, juce::roundToInt(static_cast<float>(w) * scale));
    const int pxH = juce::jmax(1, juce::roundToInt(static_cast<float>(h) * scale));

    if (cache.isValid() && cache.getWidth() == pxW && cache.getHeight() == pxH)
        return;

    cache = juce::Image(juce::Image::ARGB, pxW, pxH, true);
    juce::Graphics g(cache);
    g.addTransform(juce::AffineTransform::scale(scale));
    const auto dialArea = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h));

    // Warm incandescent 1970s amber-cream backlit meter face
    juce::ColourGradient glow(juce::Colour(0xffffebb8), dialArea.getCentreX(), dialArea.getBottom(),
                              juce::Colour(0xffc9963e), dialArea.getCentreX(), dialArea.getY(), true);
    glow.addColour(0.55, juce::Colour(0xfff5cb74));
    g.setGradientFill(glow);
    g.fillRoundedRectangle(dialArea, 2.5f);

    const float pivotX = dialArea.getCentreX();
    const float pivotY = dialArea.getBottom() + dialArea.getHeight() * 0.16f;
    const float arcR = juce::jmin(dialArea.getWidth() * 0.45f, dialArea.getHeight() * 0.80f);
    const float startAngle = -0.86f;
    const float endAngle   =  0.86f;

    const float splitAngle = isVel ? (startAngle + (96.0f / 127.0f) * (endAngle - startAngle)) : endAngle;
    juce::Path mainArc;
    mainArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, startAngle, splitAngle, true);
    g.setColour(juce::Colour(0xff26190c));
    g.strokePath(mainArc, juce::PathStrokeType(1.4f));

    if (isVel)
    {
        juce::Path accentArc;
        accentArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, splitAngle, endAngle, true);
        g.setColour(juce::Colour(0xffa61e16));
        g.strokePath(accentArc, juce::PathStrokeType(2.2f));
    }

    static const char* velLabels[5]   = { "0", "32", "64", "96", "127" };
    static const char* pitchLabels[5] = { "C1", "C2", "C4", "C6", "C7" };

    g.setFont(AnalogLookAndFeel::makeMonoFont(7.5f, juce::Font::bold));
    for (int i = 0; i <= 8; ++i)
    {
        const float t = static_cast<float>(i) / 8.0f;
        const float a = startAngle + t * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
        const bool isMajor = (i % 2 == 0);
        const bool isAccent = isVel && (t >= 0.74f);
        g.setColour(isAccent ? juce::Colour(0xffa61e16) : juce::Colour(0xff26190c));

        const float rIn  = isMajor ? arcR - 4.5f : arcR - 2.8f;
        const float rOut = isMajor ? arcR + 3.0f : arcR + 1.6f;
        g.drawLine(pivotX + std::cos(a) * rIn,  pivotY + std::sin(a) * rIn,
                   pivotX + std::cos(a) * rOut, pivotY + std::sin(a) * rOut,
                   isMajor ? 1.3f : 0.85f);

        if (isMajor)
        {
            const float lx = pivotX + std::cos(a) * (arcR + 9.5f);
            const float ly = pivotY + std::sin(a) * (arcR + 9.5f);
            const char* txt = isVel ? velLabels[i / 2] : pitchLabels[i / 2];
            g.drawText(txt, juce::Rectangle<float>(lx - 11.0f, ly - 4.5f, 22.0f, 9.0f), juce::Justification::centred);
        }
    }

    g.setColour(juce::Colour(0xff423422));
    g.drawRoundedRectangle(dialArea, 2.5f, 1.0f);
}

void MidiLensComponent::paintAnalogVu(juce::Graphics& g, juce::Rectangle<float> area, float level,
                                      const juce::String& label, const juce::String& readout,
                                      juce::Image& dialCache)
{
    // Dark recessed meter housing with bottom readout bar (matching VuMeter.tsx)
    g.setColour(juce::Colour(0xff191c20));
    g.fillRoundedRectangle(area, 3.5f);

    const float footerH = 16.0f;
    const auto dialArea = area.reduced(2.5f).withTrimmedBottom(footerH);
    const auto barArea  = area.reduced(4.0f, 1.0f).withTrimmedTop(area.getHeight() - footerH - 1.0f);
    const bool isVel = (label == "MIDI VEL");

    const auto dialInt = dialArea.toNearestInt();
    const float backingScale = juce::jlimit(1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    ensureVuDialCache(dialCache, dialInt.getWidth(), dialInt.getHeight(), isVel, backingScale);
    if (dialCache.isValid())
        g.drawImage(dialCache, dialInt.toFloat(), juce::RectanglePlacement::stretchToFit);

    const float pivotX = dialArea.getCentreX();
    const float pivotY = dialArea.getBottom() + dialArea.getHeight() * 0.16f;
    const float arcR = juce::jmin(dialArea.getWidth() * 0.45f, dialArea.getHeight() * 0.80f);
    const float startAngle = -0.86f;
    const float endAngle   =  0.86f;

    {
        juce::Graphics::ScopedSaveState clipState(g);
        g.reduceClipRegion(dialInt);

        // Live calibrated needle
        const float needleAngle = startAngle + juce::jlimit(0.0f, 1.0f, level) * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
        g.setColour(juce::Colour(0xff1a1108));
        g.drawLine(pivotX, pivotY,
                   pivotX + std::cos(needleAngle) * (arcR + 2.5f),
                   pivotY + std::sin(needleAngle) * (arcR + 2.5f), 1.55f);

        // Dark pivot dome
        g.setColour(juce::Colour(0xff221910));
        g.fillEllipse(pivotX - 6.0f, pivotY - 6.0f, 12.0f, 12.0f);
    }

    // Bottom dark bezel readout bar (Label left, live value right)
    g.setFont(AnalogLookAndFeel::makeSansFont(8.2f, juce::Font::bold));
    g.setColour(juce::Colour(0xff9aa3ae));
    g.drawText(label, barArea, juce::Justification::centredLeft, true);

    g.setFont(AnalogLookAndFeel::makeMonoFont(8.5f, juce::Font::bold));
    g.setColour(juce::Colour(0xfff3be59));
    g.drawText(readout, barArea, juce::Justification::centredRight, true);

    g.setColour(juce::Colour(0xff383e47));
    g.drawRoundedRectangle(area.reduced(0.5f), 3.5f, 1.0f);
}

} // namespace dazcorp
