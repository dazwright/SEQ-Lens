/**
 * @file PluginEditor.cpp
 * @brief Implementation of the JUCE 8 WebBrowserComponent editor for SEQ Lens.
 *
 * Serves the compiled offline React/Tailwind bundle (`WebUIData.h`) directly
 * from plugin binary data via `ResourceProvider`, configures Windows WebView2
 * with an explicit writable temp `UserDataFolder`, and bridges APVTS
 * parameters, right-drag ranges, Ricochet wall masks, Chord Track edits, and
 * 30 Hz physics/MIDI/lookahead telemetry between C++ and JavaScript.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */

#include "PluginEditor.h"
#include "WebUIData.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace dazcorp {

namespace {

/** Complete list of APVTS parameter IDs mirrored to the embedded React UI. */
static constexpr const char* kAllParamIds[] = {
    "sequencerEngine",
    "syncToDaw",
    "tempoBpm",
    "speedMult",
    "durationDiv",
    "noteCount",
    "rootNote",
    "scaleType",
    "baseOctave",
    "octaveRange",
    "physicsGravity",
    "physicsFriction",
    "physicsChaos",
    "gateLengthPct",
    "velocityBase",
    "velocityVariety",
    "accentMode",
    "ratchetCount",
    "ratchetProb",
    "glideAmount",
    "mutationRate",
    "loopFreeze",
    "loopBars",
    "logicMode",
    "gateType",
    "voicingMode",
    "wallTopOn",
    "wallTopOct",
    "wallTopOrder",
    "wallRightOn",
    "wallRightOct",
    "wallRightOrder",
    "wallBottomOn",
    "wallBottomOct",
    "wallBottomOrder",
    "wallLeftOn",
    "wallLeftOct",
    "wallLeftOrder",
    "chordFollowOn",
    "chordGridBars",
    "chordMatchMode",
    "showTooltips"
};

/** Parameter IDs ordered 1:1 with `RangeParamSlot` for accurate skewed denormalization. */
static constexpr const char* kRangeParamIds[static_cast<size_t>(RangeParamSlot::Count)] = {
    "tempoBpm",
    "speedMult",
    "noteCount",
    "baseOctave",
    "octaveRange",
    "physicsGravity",
    "physicsFriction",
    "physicsChaos",
    "gateLengthPct",
    "velocityBase",
    "velocityVariety",
    "ratchetProb",
    "glideAmount"
};

/** Copies a `juce_add_binary_data` buffer into a `WebBrowserComponent::Resource`. */
juce::WebBrowserComponent::Resource makeBinaryResource(const char* data, int sizeBytes, const char* mimeType)
{
    std::vector<std::byte> bytes(static_cast<size_t>(std::max(0, sizeBytes)));
    if (sizeBytes > 0 && data != nullptr)
        std::memcpy(bytes.data(), data, static_cast<size_t>(sizeBytes));
    return { std::move(bytes), std::string(mimeType) };
}

/**
 * In-memory offline `ResourceProvider` serving the embedded React/Tailwind bundle.
 * Normalizes query strings, fragments, and root `/` requests so WKWebView (macOS AU)
 * and WebView2 (Windows VST3/Standalone) never touch disk or external URLs.
 */
std::optional<juce::WebBrowserComponent::Resource> serveEmbeddedResource(const juce::String& urlPath)
{
    juce::String path = urlPath.upToFirstOccurrenceOf("?", false, false)
                               .upToFirstOccurrenceOf("#", false, false);

    if (path.isEmpty() || path == "/" || path == "/index.html" || path == "index.html")
        return makeBinaryResource(WebUIData::index_html, WebUIData::index_htmlSize, "text/html; charset=utf-8");

    if (path == "/app.js" || path == "app.js" || path.endsWithIgnoreCase("/app.js"))
        return makeBinaryResource(WebUIData::app_js, WebUIData::app_jsSize, "application/javascript; charset=utf-8");

    if (path == "/app.css" || path == "app.css" || path.endsWithIgnoreCase("/app.css"))
        return makeBinaryResource(WebUIData::app_css, WebUIData::app_cssSize, "text/css; charset=utf-8");

    return std::nullopt;
}

/** Helper to read a raw APVTS parameter value safely with a fallback. */
float readRawParam(juce::AudioProcessorValueTreeState& apvts, const char* id, float fallback = 0.0f) noexcept
{
    if (auto* v = apvts.getRawParameterValue(id))
        return v->load(std::memory_order_relaxed);
    return fallback;
}

/** Converts a fixed `std::array<float, N>` into a `juce::Array<juce::var>`. */
template <size_t N>
juce::Array<juce::var> floatArrayToVar(const std::array<float, N>& src)
{
    juce::Array<juce::var> arr;
    arr.ensureStorageAllocated(static_cast<int>(N));
    for (float v : src)
        arr.add(static_cast<double>(v));
    return arr;
}

} // namespace

SEQLensAudioProcessorEditor::SEQLensAudioProcessorEditor(SEQLensAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processorRef(p)
{
    lookaheadEngine.setVisualPublishingEnabled(false);
    processorRef.setEditorOpen(true);
    lastSyncedHostRevision = processorRef.getHostStateRevision();

    registerParamListeners(true);

    webView = std::make_unique<juce::WebBrowserComponent>(makeWebViewOptions());
    addAndMakeVisible(*webView);
    webView->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());

    setResizable(true, true);
    setResizeLimits(1040, 640, 1600, 1080);
    setSize(1220, 690);

    startTimerHz(30);
}

SEQLensAudioProcessorEditor::~SEQLensAudioProcessorEditor()
{
    stopTimer();
    registerParamListeners(false);
    processorRef.setEditorOpen(false);
    webView.reset();
}

juce::WebBrowserComponent::Options SEQLensAudioProcessorEditor::makeWebViewOptions()
{
    auto options = juce::WebBrowserComponent::Options{}
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider([](const juce::String& url) { return serveEmbeddedResource(url); })
        .withEventListener(juce::Identifier("uiReady"), [this](const juce::var&) {
            uiReadyReceived = true;
            hostStateDirty.store(false, std::memory_order_relaxed);
            lastSyncedHostRevision = processorRef.getHostStateRevision();
            pushFullStateToWebView();
        })
        .withEventListener(juce::Identifier("setParam"), [this](const juce::var& payload) {
            handleSetParamFromWeb(payload);
        })
        .withEventListener(juce::Identifier("setParamRange"), [this](const juce::var& payload) {
            handleSetParamRangeFromWeb(payload);
        })
        .withEventListener(juce::Identifier("clearAllRanges"), [this](const juce::var&) {
            handleClearAllRangesFromWeb();
        })
        .withEventListener(juce::Identifier("setWallKeyMask"), [this](const juce::var& payload) {
            handleSetWallKeyMaskFromWeb(payload);
        })
        .withEventListener(juce::Identifier("setChords"), [this](const juce::var& payload) {
            handleSetChordsFromWeb(payload);
        })
        .withEventListener(juce::Identifier("injectImpulse"), [this](const juce::var& payload) {
            handleInjectImpulseFromWeb(payload);
        })
        .withEventListener(juce::Identifier("clearLoop"), [this](const juce::var&) {
            processorRef.triggerClearLoopCapture();
        });

#if JUCE_WINDOWS
    // Explicit writable UserDataFolder in temp storage so DAW sandboxes & Program Files installs
    // never fail WebView2 initialization with E_ACCESSDENIED.
    const auto webViewDataDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                    .getChildFile("DazCorp_SEQLens_WebView2");
    webViewDataDir.createDirectory();

    options = options
        .withBackend(juce::WebBrowserComponent::Options::Backend::webview2)
        .withWinWebView2Options(
            juce::WebBrowserComponent::Options::WinWebView2{}
                .withUserDataFolder(webViewDataDir)
                .withStatusBarDisabled());
#endif

    return options;
}

void SEQLensAudioProcessorEditor::registerParamListeners(bool shouldAttach)
{
    for (const char* id : kAllParamIds)
    {
        if (shouldAttach)
            processorRef.apvts.addParameterListener(id, this);
        else
            processorRef.apvts.removeParameterListener(id, this);
    }
}

void SEQLensAudioProcessorEditor::parameterChanged(const juce::String&, float)
{
    if (!applyingFromWebView.load(std::memory_order_relaxed))
        hostStateDirty.store(true, std::memory_order_release);
}

void SEQLensAudioProcessorEditor::paint(juce::Graphics& g)
{
    // Dark chassis backdrop visible for a single frame while the embedded WebView initializes
    g.fillAll(juce::Colour(0xff141619));
}

void SEQLensAudioProcessorEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds(getLocalBounds());
}

void SEQLensAudioProcessorEditor::timerCallback()
{
    if (webView == nullptr || !uiReadyReceived)
        return;

    const uint64_t currentHostRev = processorRef.getHostStateRevision();
    if (currentHostRev != lastSyncedHostRevision || hostStateDirty.exchange(false, std::memory_order_acq_rel))
    {
        lastSyncedHostRevision = currentHostRev;
        pushFullStateToWebView();
    }

    pushTelemetryToWebView();
}

void SEQLensAudioProcessorEditor::pushFullStateToWebView()
{
    if (webView == nullptr)
        return;

    auto& apvts = processorRef.apvts;
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();

    obj->setProperty("sequencerEngine", static_cast<int>(readRawParam(apvts, "sequencerEngine", 0.0f)));
    obj->setProperty("syncToDaw",       readRawParam(apvts, "syncToDaw", 1.0f) > 0.5f);
    obj->setProperty("tempoBpm",        static_cast<double>(readRawParam(apvts, "tempoBpm", 118.0f)));
    obj->setProperty("speedMult",       static_cast<double>(readRawParam(apvts, "speedMult", 1.0f)));
    obj->setProperty("durationDiv",     static_cast<int>(readRawParam(apvts, "durationDiv", 2.0f)));
    obj->setProperty("noteCount",       static_cast<int>(std::round(readRawParam(apvts, "noteCount", 8.0f))));
    obj->setProperty("rootNote",        static_cast<int>(readRawParam(apvts, "rootNote", 0.0f)));
    obj->setProperty("scaleType",       static_cast<int>(readRawParam(apvts, "scaleType", 2.0f)));
    obj->setProperty("baseOctave",      static_cast<int>(std::round(readRawParam(apvts, "baseOctave", 3.0f))));
    obj->setProperty("octaveRange",     static_cast<int>(std::round(readRawParam(apvts, "octaveRange", 2.0f))));

    obj->setProperty("physicsGravity",  static_cast<double>(readRawParam(apvts, "physicsGravity", 0.58f)));
    obj->setProperty("physicsFriction", static_cast<double>(readRawParam(apvts, "physicsFriction", 0.20f)));
    obj->setProperty("physicsChaos",    static_cast<double>(readRawParam(apvts, "physicsChaos", 0.34f)));

    obj->setProperty("gateLengthPct",   static_cast<double>(readRawParam(apvts, "gateLengthPct", 78.0f)));
    obj->setProperty("velocityBase",    static_cast<int>(std::round(readRawParam(apvts, "velocityBase", 98.0f))));
    obj->setProperty("velocityVariety", static_cast<double>(readRawParam(apvts, "velocityVariety", 0.28f)));
    obj->setProperty("accentMode",      readRawParam(apvts, "accentMode", 0.0f) > 0.5f);
    obj->setProperty("ratchetCount",    static_cast<int>(readRawParam(apvts, "ratchetCount", 0.0f)));
    obj->setProperty("ratchetProb",     static_cast<double>(readRawParam(apvts, "ratchetProb", 0.22f)));
    obj->setProperty("glideAmount",     static_cast<double>(readRawParam(apvts, "glideAmount", 0.18f)));

    obj->setProperty("mutationRate",    static_cast<double>(readRawParam(apvts, "mutationRate", 0.18f)));
    obj->setProperty("loopFreeze",      readRawParam(apvts, "loopFreeze", 0.0f) > 0.5f);
    obj->setProperty("loopBars",        static_cast<int>(readRawParam(apvts, "loopBars", 1.0f)));
    obj->setProperty("logicMode",       static_cast<int>(readRawParam(apvts, "logicMode", 0.0f)));
    obj->setProperty("gateType",        static_cast<int>(readRawParam(apvts, "gateType", 1.0f)));
    obj->setProperty("voicingMode",     static_cast<int>(readRawParam(apvts, "voicingMode", 0.0f)));

    obj->setProperty("chordFollowOn",   readRawParam(apvts, "chordFollowOn", 0.0f) > 0.5f);
    obj->setProperty("chordGridBars",   static_cast<int>(readRawParam(apvts, "chordGridBars", 0.0f)));
    obj->setProperty("chordMatchMode",  static_cast<int>(readRawParam(apvts, "chordMatchMode", 0.0f)));
    obj->setProperty("showTooltips",    readRawParam(apvts, "showTooltips", 1.0f) > 0.5f);

    // 4 Ricochet Chamber perimeter walls (0=Top, 1=Right, 2=Bottom, 3=Left)
    static constexpr const char* kWallPrefixes[4] = { "wallTop", "wallRight", "wallBottom", "wallLeft" };
    juce::Array<juce::var> wallsArr;
    wallsArr.ensureStorageAllocated(4);
    for (int w = 0; w < 4; ++w)
    {
        juce::DynamicObject::Ptr wObj = new juce::DynamicObject();
        const juce::String pfx(kWallPrefixes[w]);
        wObj->setProperty("enabled",      readRawParam(apvts, (pfx + "On").toRawUTF8(), 1.0f) > 0.5f);
        wObj->setProperty("octaveOffset", static_cast<int>(std::round(readRawParam(apvts, (pfx + "Oct").toRawUTF8(), 0.0f))));
        wObj->setProperty("orderMode",    static_cast<int>(readRawParam(apvts, (pfx + "Order").toRawUTF8(), 0.0f)));
        wObj->setProperty("keyMask",      static_cast<int>(processorRef.getEngineBank().getWallKeyMask(w)));
        wallsArr.add(juce::var(wObj.get()));
    }
    obj->setProperty("walls", wallsArr);

    // 13 Right-Drag Dial Random Ranges (converted from [0..1] normalized back to exact denormalized values)
    juce::Array<juce::var> rangesArr;
    rangesArr.ensureStorageAllocated(static_cast<int>(RangeParamSlot::Count));
    for (int i = 0; i < static_cast<int>(RangeParamSlot::Count); ++i)
    {
        const auto slot = static_cast<RangeParamSlot>(i);
        const bool active = processorRef.isParamRangeActive(slot);
        const float endNorm = processorRef.getParamRangeEndNormalized(slot);
        float endDenorm = endNorm;
        if (auto* rp = apvts.getParameter(kRangeParamIds[static_cast<size_t>(i)]))
            endDenorm = rp->convertFrom0to1(endNorm);

        juce::DynamicObject::Ptr rObj = new juce::DynamicObject();
        rObj->setProperty("slot",     i);
        rObj->setProperty("active",   active);
        rObj->setProperty("endValue", static_cast<double>(endDenorm));
        rangesArr.add(juce::var(rObj.get()));
    }
    obj->setProperty("paramRanges", rangesArr);

    // Chord Progression Track blocks
    const auto chordSnap = processorRef.getChordTrackBuffer().read();
    juce::Array<juce::var> chordsArr;
    chordsArr.ensureStorageAllocated(chordSnap.count);
    for (int i = 0; i < chordSnap.count; ++i)
    {
        const auto& slot = chordSnap.slots[static_cast<size_t>(i)];
        juce::DynamicObject::Ptr cObj = new juce::DynamicObject();
        cObj->setProperty("name",       juce::String(slot.name));
        cObj->setProperty("startBar",   slot.startBar);
        cObj->setProperty("lengthBars", slot.lengthBars);
        chordsArr.add(juce::var(cObj.get()));
    }
    obj->setProperty("chords", chordsArr);

    webView->emitEventIfBrowserIsVisible(juce::Identifier("stateSync"), juce::var(obj.get()));
}

void SEQLensAudioProcessorEditor::recomputeUpcomingEvents(const LookaheadSnapshot& ctx)
{
    upcomingCount = 0;
    upcomingElapsedSec = 0.0f;

    cachedChordSnap = processorRef.getChordTrackBuffer().read();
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

                const double deltaBeats = (static_cast<double>(cycle) * len + ev.beatOffset) - currPhase;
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

    // Visually choke overlapping bars in Monophonic mode
    if (ctx.isMonophonic && upcomingCount > 1)
    {
        for (size_t i = 1; i < upcomingCount; ++i)
        {
            auto& prev = upcoming[i - 1];
            const float gapSec = upcoming[i].offsetSeconds - prev.offsetSeconds;
            if (gapSec > 0.0f && prev.durationSeconds > gapSec)
                prev.durationSeconds = std::max(0.015f, gapSec);
        }
    }
}

void SEQLensAudioProcessorEditor::pushTelemetryToWebView()
{
    if (webView == nullptr)
        return;

    const auto latestCtx = processorRef.getLookaheadStateBuffer().read();
    const bool isPlaying = latestCtx.isPlaying;
    const float dt = 1.0f / 30.0f;

    if (latestCtx.revision != 0 && latestCtx.revision != cachedCtx.revision)
    {
        cachedCtx = latestCtx;
        displaySimTimeSec = latestCtx.simTimeSec;
        if (isPlaying || lookaheadRefreshCounter == 0)
            recomputeUpcomingEvents(cachedCtx);
        lookaheadRefreshCounter = (lookaheadRefreshCounter + 1) % 3;
    }
    else if (isPlaying)
    {
        displaySimTimeSec += static_cast<double>(dt);
        upcomingElapsedSec += dt;
    }

    // Smooth analog VU needle response
    const float targetVu = processorRef.getVuLevelAtomic().load(std::memory_order_relaxed);
    smoothedVu = targetVu > smoothedVu
        ? (smoothedVu + (targetVu - smoothedVu) * 0.55f)
        : (smoothedVu * 0.88f);

    // Drain newly emitted MIDI events from the lock-free audio-to-UI FIFO
    juce::Array<juce::var> newNotesArr;
    MidiLensEvent ev {};
    while (processorRef.getMidiVisualFifo().pop(ev))
    {
        juce::DynamicObject::Ptr nObj = new juce::DynamicObject();
        nObj->setProperty("midiNote",    ev.midiNote);
        nObj->setProperty("velocity",    ev.velocity);
        nObj->setProperty("durationSec", static_cast<double>(ev.durationSeconds));
        nObj->setProperty("ratchets",    ev.ratchets);
        nObj->setProperty("glide",       ev.glide);
        nObj->setProperty("accent",      ev.accent);
        nObj->setProperty("fromLoop",    ev.fromLoop);
        newNotesArr.add(juce::var(nObj.get()));
    }

    // Serialize active physics stage snapshot
    const auto snap = processorRef.getEngineBank().getVisualSnapshot();
    juce::DynamicObject::Ptr visObj = new juce::DynamicObject();
    visObj->setProperty("engineIndex",       snap.engineIndex);
    visObj->setProperty("phase",             static_cast<double>(snap.phase));
    visObj->setProperty("lissajousPhaseB",   static_cast<double>(snap.lissajousPhaseB));
    visObj->setProperty("secondaryPhase",    static_cast<double>(snap.secondaryPhase));
    visObj->setProperty("shiftRegisterBits", static_cast<int>(snap.shiftRegisterBits));
    visObj->setProperty("regFlipFlash",      static_cast<double>(snap.regFlipFlash));
    visObj->setProperty("activeIndex",       snap.activeIndex);
    visObj->setProperty("pendulumAngle1",    static_cast<double>(snap.pendulumAngle1));
    visObj->setProperty("pendulumAngle2",    static_cast<double>(snap.pendulumAngle2));
    visObj->setProperty("markovNode",        snap.markovNode);
    visObj->setProperty("markovTarget",      snap.markovTarget);
    visObj->setProperty("markovLerp",        static_cast<double>(snap.markovLerp));
    visObj->setProperty("lastBitA",          snap.lastBitA);
    visObj->setProperty("lastBitB",          snap.lastBitB);
    visObj->setProperty("lastLogicOut",      snap.lastLogicOut);

    juce::Array<juce::var> particlesArr;
    const int pCount = juce::jlimit(0, static_cast<int>(VisualSnapshot::kMaxParticles), snap.particleCount);
    particlesArr.ensureStorageAllocated(pCount);
    for (int i = 0; i < pCount; ++i)
    {
        const auto& pt = snap.particles[static_cast<size_t>(i)];
        juce::DynamicObject::Ptr pObj = new juce::DynamicObject();
        pObj->setProperty("x",      static_cast<double>(pt.x));
        pObj->setProperty("y",      static_cast<double>(pt.y));
        pObj->setProperty("vx",     static_cast<double>(pt.vx));
        pObj->setProperty("vy",     static_cast<double>(pt.vy));
        pObj->setProperty("energy", static_cast<double>(pt.energy));
        pObj->setProperty("radius", static_cast<double>(pt.radius));
        pObj->setProperty("state",  pt.state);
        particlesArr.add(juce::var(pObj.get()));
    }
    visObj->setProperty("particles",  particlesArr);
    visObj->setProperty("cellValues", floatArrayToVar(snap.cellValues));
    visObj->setProperty("cellFlash",  floatArrayToVar(snap.cellFlash));
    visObj->setProperty("waveHeight", floatArrayToVar(snap.waveHeight));
    visObj->setProperty("attractorX", floatArrayToVar(snap.attractorX));
    visObj->setProperty("attractorY", floatArrayToVar(snap.attractorY));
    visObj->setProperty("railPos",    floatArrayToVar(snap.railPos));
    visObj->setProperty("railFlash",  floatArrayToVar(snap.railFlash));
    visObj->setProperty("gearAngles", floatArrayToVar(snap.gearAngles));
    visObj->setProperty("gearFlash",  floatArrayToVar(snap.gearFlash));

    juce::Array<juce::var> gearPulsesArr;
    gearPulsesArr.ensureStorageAllocated(3);
    for (int gp : snap.gearPulses)
        gearPulsesArr.add(gp);
    visObj->setProperty("gearPulses", gearPulsesArr);

    if (snap.engineIndex == static_cast<int>(SequencerEngineType::RicochetChamber))
    {
        juce::Array<juce::var> wallFlashArr;
        wallFlashArr.ensureStorageAllocated(4);
        for (int w = 0; w < 4; ++w)
            wallFlashArr.add(floatArrayToVar(snap.wallKeyFlash[static_cast<size_t>(w)]));
        visObj->setProperty("wallKeyFlash", wallFlashArr);
    }

    // Serialize upcoming predicted MIDI events relative to current playhead
    juce::Array<juce::var> upcomingArr;
    upcomingArr.ensureStorageAllocated(static_cast<int>(upcomingCount));
    for (size_t i = 0; i < upcomingCount; ++i)
    {
        const auto& u = upcoming[i];
        const float remOffset = u.offsetSeconds - upcomingElapsedSec;
        if (remOffset <= 0.005f)
            continue;
        juce::DynamicObject::Ptr uObj = new juce::DynamicObject();
        uObj->setProperty("midiNote",    u.midiNote);
        uObj->setProperty("velocity",    u.velocity);
        uObj->setProperty("offsetSec",   static_cast<double>(remOffset));
        uObj->setProperty("durationSec", static_cast<double>(u.durationSeconds));
        uObj->setProperty("ratchets",    u.ratchets);
        uObj->setProperty("glide",       u.glide);
        uObj->setProperty("accent",      u.accent);
        uObj->setProperty("fromLoop",    u.fromLoop);
        upcomingArr.add(juce::var(uObj.get()));
    }

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("isPlaying",    isPlaying);
    root->setProperty("simTimeSec",   displaySimTimeSec);
    root->setProperty("beatPosition", processorRef.getBeatPositionAtomic().load(std::memory_order_relaxed));
    root->setProperty("vuLevel",      static_cast<double>(smoothedVu));
    root->setProperty("loopFrozen",   processorRef.getLoopFrozenAtomic().load(std::memory_order_relaxed));
    root->setProperty("loopCaptured", processorRef.getCapturedNoteCountAtomic().load(std::memory_order_relaxed));
    root->setProperty("loopProgress", static_cast<double>(processorRef.getLoopProgressAtomic().load(std::memory_order_relaxed)));
    root->setProperty("gatePct",      static_cast<double>(cachedCtx.gatePct));
    root->setProperty("visual",       juce::var(visObj.get()));
    root->setProperty("newNotes",     newNotesArr);
    root->setProperty("upcoming",     upcomingArr);

    webView->emitEventIfBrowserIsVisible(juce::Identifier("telemetry"), juce::var(root.get()));
}

void SEQLensAudioProcessorEditor::handleSetParamFromWeb(const juce::var& payload)
{
    if (!payload.isObject())
        return;

    const juce::String paramId = payload.getProperty("id", {}).toString();
    if (paramId.isEmpty())
        return;

    auto* param = processorRef.apvts.getParameter(paramId);
    if (param == nullptr)
        return;

    const float realVal = static_cast<float>(static_cast<double>(payload.getProperty("value", 0.0)));
    const float norm = juce::jlimit(0.0f, 1.0f, param->convertTo0to1(realVal));

    applyingFromWebView.store(true, std::memory_order_relaxed);
    param->beginChangeGesture();
    param->setValueNotifyingHost(norm);
    param->endChangeGesture();
    applyingFromWebView.store(false, std::memory_order_relaxed);
}

void SEQLensAudioProcessorEditor::handleSetParamRangeFromWeb(const juce::var& payload)
{
    if (!payload.isObject())
        return;

    const int slotIdx = static_cast<int>(payload.getProperty("slot", -1));
    if (slotIdx < 0 || slotIdx >= static_cast<int>(RangeParamSlot::Count))
        return;

    const bool active = static_cast<bool>(payload.getProperty("active", false));
    const float endVal = static_cast<float>(static_cast<double>(payload.getProperty("endValue", 0.0)));

    float endNorm = 0.5f;
    if (auto* rp = processorRef.apvts.getParameter(kRangeParamIds[static_cast<size_t>(slotIdx)]))
        endNorm = juce::jlimit(0.0f, 1.0f, rp->convertTo0to1(endVal));

    processorRef.setParamRange(static_cast<RangeParamSlot>(slotIdx), active, endNorm);
}

void SEQLensAudioProcessorEditor::handleClearAllRangesFromWeb()
{
    for (int i = 0; i < static_cast<int>(RangeParamSlot::Count); ++i)
        processorRef.setParamRange(static_cast<RangeParamSlot>(i), false, 0.5f);
}

void SEQLensAudioProcessorEditor::handleSetWallKeyMaskFromWeb(const juce::var& payload)
{
    if (!payload.isObject())
        return;

    const int wallIndex = static_cast<int>(payload.getProperty("wallIndex", -1));
    const int maskVal = static_cast<int>(payload.getProperty("mask", 0xFFFF));
    if (wallIndex >= 0 && wallIndex < 4)
        processorRef.getEngineBank().setWallKeyMask(wallIndex, static_cast<uint16_t>(maskVal & 0xFFFF));
}

void SEQLensAudioProcessorEditor::handleSetChordsFromWeb(const juce::var& payload)
{
    if (!payload.isObject())
        return;

    ChordTrackSnapshot next = processorRef.getChordTrackBuffer().read();
    const int totalBars = static_cast<int>(payload.getProperty("totalBars", 8));
    next.totalBars = (totalBars == 16 || totalBars == 32) ? totalBars : 8;
    next.enabled = static_cast<bool>(payload.getProperty("enabled", next.enabled));
    next.chordTonesOnly = static_cast<bool>(payload.getProperty("chordTonesOnly", next.chordTonesOnly));
    next.count = 0;

    const auto chordsVar = payload.getProperty("chords", {});
    if (auto* arr = chordsVar.getArray())
    {
        for (const auto& item : *arr)
        {
            if (next.count >= ChordTrackSnapshot::kMaxChords)
                break;
            if (!item.isObject())
                continue;
            const juce::String name = item.getProperty("name", "").toString();
            const int startBar = static_cast<int>(item.getProperty("startBar", 0));
            const int lengthBars = static_cast<int>(item.getProperty("lengthBars", 1));
            next.slots[static_cast<size_t>(next.count++)].setFromName(name, startBar, lengthBars);
        }
    }

    processorRef.getChordTrackBuffer().publish(next);
}

void SEQLensAudioProcessorEditor::handleInjectImpulseFromWeb(const juce::var& payload)
{
    if (!payload.isObject())
        return;

    const float nx = juce::jlimit(0.0f, 1.0f, static_cast<float>(static_cast<double>(payload.getProperty("x", 0.5))));
    const float ny = juce::jlimit(0.0f, 1.0f, static_cast<float>(static_cast<double>(payload.getProperty("y", 0.5))));
    processorRef.getEngineBank().queueImpulse(nx, ny);
}

} // namespace dazcorp
