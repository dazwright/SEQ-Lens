#include "MidiLensComponent.h"
#include <cmath>
#include <algorithm>

namespace dazcorp {

MidiLensComponent::MidiLensComponent(SequencerEngineBank& engineBankRef,
                                     MidiVisualFifo& midiFifoRef,
                                     LookaheadStateBuffer& lookaheadRef,
                                     std::atomic<float>& vuLevelAtomic,
                                     std::atomic<bool>& loopFrozenAtomic,
                                     std::function<void(float, float)> onImpulseClick)
    : engineBank(engineBankRef),
      midiFifo(midiFifoRef),
      lookaheadBuffer(lookaheadRef),
      vuSource(vuLevelAtomic),
      loopFrozen(loopFrozenAtomic),
      impulseCallback(std::move(onImpulseClick))
{
    startTimerHz(60);
}

void MidiLensComponent::recomputeUpcomingEvents(const LookaheadSnapshot& ctx)
{
    upcomingCount = 0;
    upcomingElapsedSec = 0.0f;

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
                const float rawGate = ev.glide ? std::max(108.0f, ctx.gatePct) : ctx.gatePct;
                const float effGate = (ctx.isMonophonic && !ev.glide) ? std::min(96.0f, rawGate) : rawGate;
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

        // Deterministic local PRNG seeded from engine PRNG for consistent lookahead articulation
        uint32_t localRng = ctx.engineState.prngState ^ 0xA511E9B3u;
        auto nextFloat = [&localRng]() noexcept -> float {
            uint32_t x = localRng;
            x ^= x << 13u;
            x ^= x >> 17u;
            x ^= x << 5u;
            localRng = (x == 0u) ? 0x5E01E45u : x;
            return static_cast<float>(localRng & 0x00FFFFFFu) / 16777216.0f;
        };

        for (double t = dt; t <= horizonSec && upcomingCount < kMaxUpcoming; t += dt)
        {
            lookaheadEngine.stepPhysics(static_cast<float>(dt), ctx.speedMul, ctx.phys);
            stepAccum += dtBeats * static_cast<double>(ctx.speedMul);
            const bool clockTick = (stepAccum >= ctx.durationBeats);
            if (clockTick)
                stepAccum = std::fmod(stepAccum, ctx.durationBeats);

            const auto trig = lookaheadEngine.evaluateStep(ctx.phys, clockTick);
            if (!trig.fired)
                continue;

            const int effBaseOct = juce::jlimit(1, 6, ctx.baseOct + trig.octaveOffset);
            const int midiNote = ScaleQuantizer::quantizeNormalized(
                trig.pitchNormalized, ctx.rootSemi, ctx.scaleType, effBaseOct, ctx.octSpan, ctx.noteCount);

            int velocity = ctx.baseVel;
            if (ctx.accentBinary)
            {
                velocity = trig.accentHint ? juce::jlimit(1, 127, ctx.baseVel + 28)
                                           : juce::jlimit(1, 127, static_cast<int>(ctx.baseVel * 0.68f));
            }
            else
            {
                const float randSpread = (nextFloat() * 2.0f - 1.0f) * ctx.velVar * 48.0f;
                const float physBoost = trig.velocityMod * 36.0f;
                velocity = juce::jlimit(14, 127, static_cast<int>(std::round(static_cast<float>(ctx.baseVel) + randSpread + physBoost)));
            }

            int activeRatchets = 1;
            if (ctx.ratchetMax > 1 && nextFloat() < ctx.ratchetProb)
                activeRatchets = ctx.ratchetMax;
            else if (trig.ratchetHint > 1 && ctx.ratchetMax > 1)
                activeRatchets = std::min(ctx.ratchetMax, trig.ratchetHint);

            const bool enableGlide = trig.glideHint || (ctx.glideAmt > 0.05f && nextFloat() < ctx.glideAmt);
            const float rawGate = enableGlide ? std::max(108.0f, ctx.gatePct) : ctx.gatePct;
            const float effGate = (ctx.isMonophonic && !enableGlide) ? std::min(96.0f, rawGate) : rawGate;
            const float durSec = static_cast<float>((ctx.durationBeats / beatsPerSec) * (effGate / 100.0));

            upcoming[upcomingCount++] = {
                midiNote,
                velocity,
                static_cast<float>(t),
                std::max(0.02f, durSec),
                activeRatchets,
                enableGlide,
                trig.accentHint,
                false
            };
        }
    }

    // Apply Monophonic visual choking across consecutive upcoming notes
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
    const auto ctx = lookaheadBuffer.read();
    cachedBpm = ctx.bpm;
    cachedIsPlaying = ctx.isPlaying;

    MidiLensEvent ev;
    while (midiFifo.pop(ev))
    {
        if (ctx.isMonophonic && historyHead > 0)
        {
            auto& prev = history[(historyHead - 1) % history.size()];
            if (prev.active && prev.durationSeconds > prev.ageSeconds)
                prev.durationSeconds = std::max(0.015f, prev.ageSeconds);
        }

        history[historyHead % history.size()] = ev;
        ++historyHead;
        lastMidiNote = ev.midiNote;
        lastVelocity = ev.velocity;
    }

    const float dt = 1.0f / 60.0f;
    if (ctx.isPlaying)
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

    ++lookaheadRefreshCounter;
    if (lookaheadRefreshCounter >= 6 || upcomingCount == 0)
    {
        lookaheadRefreshCounter = 0;
        recomputeUpcomingEvents(ctx);
    }

    const float targetVu = vuSource.load(std::memory_order_relaxed);
    smoothedVu += (targetVu - smoothedVu) * (targetVu > smoothedVu ? 0.35f : 0.08f);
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
        constexpr float minX = 0.095f;
        constexpr float maxX = 0.905f;
        constexpr float minY = 0.145f;
        constexpr float maxY = 0.855f;
        const auto snap = engineBank.getVisualSnapshot();
        const int keyCount = juce::jlimit(2, 16, snap.wallKeyCount);

        if (ny < minY && nx >= minX && nx <= maxX)
        {
            const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(((nx - minX) / (maxX - minX)) * static_cast<float>(keyCount)));
            engineBank.toggleWallKey(0, keyIdx);
            lookaheadRefreshCounter = 6;
            return;
        }
        if (ny > maxY && nx >= minX && nx <= maxX)
        {
            const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(((nx - minX) / (maxX - minX)) * static_cast<float>(keyCount)));
            engineBank.toggleWallKey(2, keyIdx);
            lookaheadRefreshCounter = 6;
            return;
        }
        if (nx < minX && ny >= minY && ny <= maxY)
        {
            const float along = 1.0f - (ny - minY) / (maxY - minY);
            const int keyIdx = juce::jlimit(0, keyCount - 1, static_cast<int>(along * static_cast<float>(keyCount)));
            engineBank.toggleWallKey(3, keyIdx);
            lookaheadRefreshCounter = 6;
            return;
        }
        if (nx > maxX && ny >= minY && ny <= maxY)
        {
            const float along = 1.0f - (ny - minY) / (maxY - minY);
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

    const float nx = (e.position.x - physicsStageBounds.getX()) / physicsStageBounds.getWidth();
    const float ny = (e.position.y - physicsStageBounds.getY()) / physicsStageBounds.getHeight();
    if (engineBank.getEngine() == SequencerEngineType::RicochetChamber)
    {
        if (nx < 0.095f || nx > 0.905f || ny < 0.145f || ny > 0.855f)
            return;
    }

    impulseCallback(nx, ny);
    lookaheadRefreshCounter = 6;
}

void MidiLensComponent::paint(juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat();

    // Recessed smoked CRT bezel
    g.setColour(juce::Colour(0xff101315));
    g.fillRoundedRectangle(full, 6.0f);
    g.setColour(juce::Colour(0xff4f555e));
    g.drawRoundedRectangle(full.reduced(0.5f), 6.0f, 1.5f);

    const auto inner = full.reduced(8.0f);
    const float vuWidth = 112.0f;
    const float physicsWidth = (inner.getWidth() - vuWidth - 16.0f) * 0.50f;

    physicsStageBounds = inner.withWidth(physicsWidth);
    const auto rollBounds = inner.withX(physicsStageBounds.getRight() + 8.0f)
                                 .withWidth(inner.getWidth() - physicsWidth - vuWidth - 16.0f);
    const auto vuArea = inner.withX(rollBounds.getRight() + 8.0f).withWidth(vuWidth);

    const auto snap = engineBank.getVisualSnapshot();
    paintPhysicsStage(g, physicsStageBounds, snap);
    paintMidiRoll(g, rollBounds);

    const auto vuTop = vuArea.withHeight(vuArea.getHeight() * 0.5f - 3.0f);
    const auto vuBot = vuArea.withY(vuTop.getBottom() + 6.0f).withHeight(vuArea.getHeight() * 0.5f - 3.0f);
    paintAnalogVu(g, vuTop, juce::jlimit(0.0f, 1.0f, static_cast<float>(lastVelocity) / 127.0f), "MIDI VEL");
    paintAnalogVu(g, vuBot, juce::jlimit(0.0f, 1.0f, static_cast<float>(lastMidiNote - 24) / 72.0f), "MIDI PITCH");
}

void MidiLensComponent::paintPhysicsStage(juce::Graphics& g, juce::Rectangle<float> area, const VisualSnapshot& snap)
{
    g.setColour(juce::Colour(0xff0b1210));
    g.fillRoundedRectangle(area, 4.0f);

    // Subtle CRT graticule grid
    g.setColour(juce::Colour(0xff1e3b30).withAlpha(0.45f));
    for (int i = 1; i < 4; ++i)
    {
        const float gx = area.getX() + area.getWidth() * (static_cast<float>(i) / 4.0f);
        const float gy = area.getY() + area.getHeight() * (static_cast<float>(i) / 4.0f);
        g.drawVerticalLine(static_cast<int>(gx), area.getY(), area.getBottom());
        g.drawHorizontalLine(static_cast<int>(gy), area.getX(), area.getRight());
    }

    const auto engine = static_cast<SequencerEngineType>(snap.engineIndex);

    // Draw 4x4 illuminated cells for grid-based engines
    if (engine == SequencerEngineType::ReneCartesian || engine == SequencerEngineType::PlayChanceGrid)
    {
        const float cw = area.getWidth() / 4.0f;
        const float ch = area.getHeight() / 4.0f;
        for (int i = 0; i < 16; ++i)
        {
            const int r = i / 4;
            const int c = i % 4;
            const float flash = snap.cellFlash[static_cast<size_t>(i)];
            if (flash > 0.02f)
            {
                g.setColour(juce::Colour(0xfff3a83b).withAlpha(flash * 0.35f));
                g.fillRect(area.getX() + c * cw + 2.0f, area.getY() + r * ch + 2.0f, cw - 4.0f, ch - 4.0f);
            }
        }
    }

    // Draw pendulum arms for Double Pendulum
    if (engine == SequencerEngineType::RozetaPendulum && snap.particleCount >= 2)
    {
        const float px = area.getX() + area.getWidth() * 0.5f;
        const float py = area.getY() + area.getHeight() * 0.36f;
        const float x1 = area.getX() + snap.particles[0].x * area.getWidth();
        const float y1 = area.getY() + snap.particles[0].y * area.getHeight();
        const float x2 = area.getX() + snap.particles[1].x * area.getWidth();
        const float y2 = area.getY() + snap.particles[1].y * area.getHeight();

        g.setColour(juce::Colour(0xfff2b24c).withAlpha(0.75f));
        g.drawLine(px, py, x1, y1, 2.0f);
        g.drawLine(x1, y1, x2, y2, 2.0f);
    }

    // Draw connecting edges for Markov Web
    if (engine == SequencerEngineType::StochasMarkov && snap.particleCount >= 8)
    {
        g.setColour(juce::Colour(0xff3c7e65).withAlpha(0.45f));
        for (int i = 0; i < 8; ++i)
        {
            const auto& a = snap.particles[static_cast<size_t>(i)];
            const auto& b = snap.particles[static_cast<size_t>((i + 1) % 8)];
            g.drawLine(area.getX() + a.x * area.getWidth(), area.getY() + a.y * area.getHeight(),
                       area.getX() + b.x * area.getWidth(), area.getY() + b.y * area.getHeight(), 1.2f);
        }
    }

    // Draw 4-sided customizable perimeter keyboards for Ricochet Chamber
    if (engine == SequencerEngineType::RicochetChamber)
    {
        const float sideW = area.getWidth() * 0.095f;
        const float topH = area.getHeight() * 0.145f;
        const float innerX = area.getX() + sideW;
        const float innerY = area.getY() + topH;
        const float innerW = area.getWidth() - sideW * 2.0f;
        const float innerH = area.getHeight() - topH * 2.0f;
        const int keyCount = juce::jlimit(2, 16, snap.wallKeyCount);

        auto drawKeyRect = [&](juce::Rectangle<float> r, int wallIdx, int keyIdx)
        {
            const auto& cfg = snap.wallConfigs[static_cast<size_t>(wallIdx)];
            const bool keyOn = ((cfg.keyMask >> static_cast<unsigned>(keyIdx)) & 1u) != 0u;
            const float flash = snap.wallKeyFlash[static_cast<size_t>(wallIdx)][static_cast<size_t>(keyIdx)];

            if (!cfg.enabled)
                g.setColour(juce::Colour(0xff14191c));
            else if (!keyOn)
                g.setColour(juce::Colour(0xff161d1b));
            else if (flash > 0.04f)
                g.setColour(juce::Colour(0xff2c3d36).interpolatedWith(juce::Colour(0xfff59e0b), flash));
            else
                g.setColour(juce::Colour(0xff1d312a));

            g.fillRoundedRectangle(r.reduced(1.0f), 2.0f);
            g.setColour((cfg.enabled && keyOn)
                            ? juce::Colour(0xff52d1a0).withAlpha(0.45f + flash * 0.55f)
                            : juce::Colour(0xff2a3338));
            g.drawRoundedRectangle(r.reduced(1.0f), 2.0f, flash > 0.1f ? 1.4f : 0.8f);
        };

        const float hStep = innerW / static_cast<float>(keyCount);
        const float vStep = innerH / static_cast<float>(keyCount);
        for (int k = 0; k < keyCount; ++k)
        {
            // Top wall (0)
            drawKeyRect({ innerX + static_cast<float>(k) * hStep, area.getY() + 1.0f, hStep, topH - 2.0f }, 0, k);
            // Bottom wall (2)
            drawKeyRect({ innerX + static_cast<float>(k) * hStep, innerY + innerH + 1.0f, hStep, topH - 2.0f }, 2, k);
            // Left wall (3): k=0 at bottom, k=keyCount-1 at top
            const float vy = innerY + innerH - static_cast<float>(k + 1) * vStep;
            drawKeyRect({ area.getX() + 1.0f, vy, sideW - 2.0f, vStep }, 3, k);
            // Right wall (1): k=0 at bottom, k=keyCount-1 at top
            drawKeyRect({ innerX + innerW + 1.0f, vy, sideW - 2.0f, vStep }, 1, k);
        }

        // Inner chamber frame
        g.setColour(juce::Colour(0xff3c5e50).withAlpha(0.7f));
        g.drawRect(innerX, innerY, innerW, innerH, 1.0f);
    }

    // Draw active physics bodies
    for (int i = 0; i < snap.particleCount && i < static_cast<int>(VisualSnapshot::kMaxParticles); ++i)
    {
        const auto& p = snap.particles[static_cast<size_t>(i)];
        const float px = area.getX() + p.x * area.getWidth();
        const float py = area.getY() + p.y * area.getHeight();
        const float pr = juce::jmax(3.5f, p.radius * juce::jmin(area.getWidth(), area.getHeight()));

        g.setColour(juce::Colour(0xfff5a623).withAlpha(0.24f * p.energy));
        g.fillEllipse(px - pr * 1.9f, py - pr * 1.9f, pr * 3.8f, pr * 3.8f);

        g.setColour(p.energy > 0.65f ? juce::Colour(0xffffcf6e) : juce::Colour(0xff52d1a0));
        g.fillEllipse(px - pr, py - pr, pr * 2.0f, pr * 2.0f);
    }

    // Logic Gate & Loop HUD overlay
    g.setColour(juce::Colour(0xffa7d8c3));
    g.setFont(juce::FontOptions(11.0f, juce::Font::plain));
    const juce::String hud = "BIT A:" + juce::String(snap.lastBitA ? "1" : "0")
                           + "  B:" + juce::String(snap.lastBitB ? "1" : "0")
                           + (loopFrozen.load() ? "  [LOOP LOCKED]" : "  [LIVE PHYSICS]");
    const auto hudBounds = (engine == SequencerEngineType::RicochetChamber)
        ? juce::Rectangle<float>(area.getX() + area.getWidth() * 0.095f + 5.0f,
                                 area.getY() + area.getHeight() * 0.145f + 3.0f,
                                 area.getWidth() * 0.81f - 10.0f, 14.0f)
        : area.reduced(6.0f).withHeight(14.0f);
    g.drawText(hud, hudBounds, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff2c3d36));
    g.drawRoundedRectangle(area, 4.0f, 1.0f);
}

void MidiLensComponent::paintMidiRoll(juce::Graphics& g, juce::Rectangle<float> area)
{
    const float centerX = area.getCentreX();
    const float halfW = area.getWidth() * 0.5f - 6.0f;
    const float halfWindowSec = 2.4f;

    // Left (past) dark CRT glass + right (upcoming lookahead) tinted glass
    g.setColour(juce::Colour(0xff090c0f));
    g.fillRoundedRectangle(area, 4.0f);

    g.setColour(juce::Colour(0xff0d1317));
    g.fillRect(centerX, area.getY() + 1.0f, area.getRight() - centerX - 1.0f, area.getHeight() - 2.0f);

    // Scrolling beat grid lines
    const double beatSec = 60.0 / std::max(40.0, cachedBpm);
    const double firstLine = std::floor((displaySimTimeSec - halfWindowSec) / beatSec) * beatSec;
    g.setColour(juce::Colour(0xff26303a).withAlpha(0.45f));
    for (double t = firstLine; t <= displaySimTimeSec + halfWindowSec + beatSec; t += beatSec)
    {
        const float gx = centerX + static_cast<float>((t - displaySimTimeSec) / halfWindowSec) * halfW;
        if (gx > area.getX() + 2.0f && gx < area.getRight() - 2.0f)
            g.drawVerticalLine(static_cast<int>(gx), area.getY() + 2.0f, area.getBottom() - 2.0f);
    }

    // Horizontal octave reference lines
    g.setColour(juce::Colour(0xff222930));
    for (int oct = 0; oct < 5; ++oct)
    {
        const float y = area.getBottom() - (static_cast<float>(oct + 1) / 6.0f) * area.getHeight();
        g.drawHorizontalLine(static_cast<int>(y), area.getX(), area.getRight());
    }

    // 1) Draw played / currently sounding bars (scrolling left from centerX)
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
        const float y = area.getBottom() - 14.0f - normNote * (area.getHeight() - 32.0f);
        const float velAlpha = juce::jlimit(0.38f, 1.0f, static_cast<float>(ev.velocity) / 127.0f);
        const bool crossing = (xStart <= centerX && xEnd >= centerX);

        const auto barColor = ev.fromLoop ? juce::Colour(0xff60a5fa)
                            : ev.accent   ? juce::Colour(0xfffde047)
                            : ev.glide    ? juce::Colour(0xff5eead4)
                                          : juce::Colour(0xffe09026);

        const float drawL = juce::jmax(area.getX() + 1.0f, xStart);
        const float drawR = juce::jmin(area.getRight() - 1.0f, xEnd);
        if (drawR > drawL)
        {
            g.setColour(barColor.withAlpha(velAlpha));
            g.fillRoundedRectangle(drawL, y - 3.5f, drawR - drawL, 7.0f, 2.0f);

            if (crossing)
            {
                g.setColour(juce::Colour(0xfffffbeb).withAlpha(0.9f));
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

    // 2) Draw upcoming lookahead bars (right of centerX gliding toward center)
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
        const float y = area.getBottom() - 14.0f - normNote * (area.getHeight() - 32.0f);
        const float velAlpha = juce::jlimit(0.38f, 1.0f, static_cast<float>(ev.velocity) / 127.0f);

        const auto barColor = ev.fromLoop ? juce::Colour(0xff60a5fa)
                            : ev.accent   ? juce::Colour(0xfffde047)
                            : ev.glide    ? juce::Colour(0xff5eead4)
                                          : juce::Colour(0xfff59e0b);

        const float drawL = juce::jmax(centerX, xStart);
        const float drawR = juce::jmin(area.getRight() - 1.0f, xEnd);
        if (drawR > drawL)
        {
            g.setColour(barColor.withAlpha(velAlpha * 0.42f));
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

    // 3) Center Playhead Glow + Reticle Beam + Top/Bottom Pointer Triangles
    juce::ColourGradient beamGlow(juce::Colour(0xfff59e0b).withAlpha(0.18f), centerX, area.getCentreY(),
                                  juce::Colour(0x00f59e0b), centerX + 10.0f, area.getCentreY(), true);
    g.setGradientFill(beamGlow);
    g.fillRect(centerX - 10.0f, area.getY() + 1.0f, 20.0f, area.getHeight() - 2.0f);

    g.setColour(juce::Colour(0xfffbbf24).withAlpha(0.88f));
    g.drawLine(centerX, area.getY() + 1.0f, centerX, area.getBottom() - 1.0f, 1.6f);

    juce::Path topTri, botTri;
    topTri.addTriangle(centerX - 4.5f, area.getY() + 1.0f, centerX + 4.5f, area.getY() + 1.0f, centerX, area.getY() + 6.5f);
    botTri.addTriangle(centerX - 4.5f, area.getBottom() - 1.0f, centerX + 4.5f, area.getBottom() - 1.0f, centerX, area.getBottom() - 6.5f);
    g.fillPath(topTri);
    g.fillPath(botTri);

    // Subtle PAST / NOW / UPCOMING legends + live note readout
    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.setColour(juce::Colour(0xff94a3b8).withAlpha(0.6f));
    g.drawText("PAST", area.reduced(5.0f).withHeight(12.0f), juce::Justification::centredLeft);
    g.drawText("UPCOMING", area.reduced(5.0f).withHeight(12.0f), juce::Justification::centredRight);

    g.setColour(juce::Colour(0xfff3be5a));
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.drawText(ScaleQuantizer::midiToNoteName(lastMidiNote) + "  VEL " + juce::String(lastVelocity),
               area.reduced(5.0f).withTrimmedTop(area.getHeight() - 16.0f), juce::Justification::centredLeft);

    g.setColour(loopFrozen.load() ? juce::Colour(0xff60a5fa).withAlpha(0.55f) : juce::Colour(0xff30363e));
    g.drawRoundedRectangle(area, 4.0f, loopFrozen.load() ? 1.5f : 1.0f);
}

void MidiLensComponent::paintAnalogVu(juce::Graphics& g, juce::Rectangle<float> area, float level, const juce::String& label)
{
    // Warm incandescent 70s backlit panel meter
    juce::ColourGradient glow(juce::Colour(0xffffe29e), area.getCentreX(), area.getBottom(),
                              juce::Colour(0xffbd8a36), area.getCentreX(), area.getY(), true);
    g.setGradientFill(glow);
    g.fillRoundedRectangle(area, 3.0f);

    const bool isVel = (label == "MIDI VEL");
    const float pivotX = area.getCentreX();
    const float pivotY = area.getBottom() - 8.0f;
    const float arcR = juce::jmin(area.getWidth() * 0.44f, area.getHeight() * 0.64f);
    const float startAngle = -0.87f; // ~ -50 deg from 12 o'clock
    const float endAngle = 0.87f;    // ~ +50 deg from 12 o'clock

    // Exact concentric main arc
    juce::Path mainArc;
    const float splitAngle = isVel ? (startAngle + (96.0f / 127.0f) * (endAngle - startAngle)) : endAngle;
    mainArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, startAngle, splitAngle, true);
    g.setColour(juce::Colour(0xff26190c));
    g.strokePath(mainArc, juce::PathStrokeType(1.5f));

    if (isVel)
    {
        juce::Path accentArc;
        accentArc.addCentredArc(pivotX, pivotY, arcR, arcR, 0.0f, splitAngle, endAngle, true);
        g.setColour(juce::Colour(0xffa61e16));
        g.strokePath(accentArc, juce::PathStrokeType(2.1f));
    }

    // Concentric calibrated ticks & numeric/octave legends
    const char* velLabels[5]   = { "0", "32", "64", "96", "127" };
    const char* pitchLabels[5] = { "C1", "C2", "C4", "C6", "C7" };

    g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
    for (int i = 0; i <= 8; ++i)
    {
        const float t = static_cast<float>(i) / 8.0f;
        const float a = startAngle + t * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
        const bool isMajor = (i % 2 == 0);
        const bool isAccent = isVel && (t >= 0.74f);
        g.setColour(isAccent ? juce::Colour(0xffa61e16) : juce::Colour(0xff26190c));

        const float rIn = isMajor ? arcR - 5.0f : arcR - 3.0f;
        const float rOut = isMajor ? arcR + 3.5f : arcR + 1.8f;
        g.drawLine(pivotX + std::cos(a) * rIn, pivotY + std::sin(a) * rIn,
                   pivotX + std::cos(a) * rOut, pivotY + std::sin(a) * rOut,
                   isMajor ? 1.4f : 0.9f);

        if (isMajor)
        {
            const float lx = pivotX + std::cos(a) * (arcR + 10.5f);
            const float ly = pivotY + std::sin(a) * (arcR + 10.5f);
            const char* txt = isVel ? velLabels[i / 2] : pitchLabels[i / 2];
            g.drawText(txt, juce::Rectangle<float>(lx - 11.0f, ly - 5.0f, 22.0f, 10.0f), juce::Justification::centred);
        }
    }

    // Concentric analog pointer needle
    const float needleAngle = startAngle + juce::jlimit(0.0f, 1.0f, level) * (endAngle - startAngle)
                            - juce::MathConstants<float>::halfPi;
    g.setColour(juce::Colour(0xff1a1108));
    g.drawLine(pivotX, pivotY,
               pivotX + std::cos(needleAngle) * (arcR + 2.0f),
               pivotY + std::sin(needleAngle) * (arcR + 2.0f), 1.6f);

    g.setColour(juce::Colour(0xff221910));
    g.fillEllipse(pivotX - 4.0f, pivotY - 4.0f, 8.0f, 8.0f);

    g.setColour(juce::Colour(0xff3a2612));
    g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    g.drawText(label, area.reduced(4.0f).withTrimmedTop(area.getHeight() - 14.0f), juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xff423422));
    g.drawRoundedRectangle(area, 3.0f, 1.2f);
}

} // namespace dazcorp
