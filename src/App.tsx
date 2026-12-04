/**
 * Top-level SEQ Lens Web Studio application component.
 * Orchestrates the 1970s brushed-steel hardware faceplate UI, 60fps physics
 * simulation & Web Audio scheduler loop, expandable Follow Chords grid,
 * Ricochet Chamber 4-wall keyboard customizer, and JUCE source export modal.
 */
import React, { Suspense, useCallback, useEffect, useRef, useState } from 'react';
import { ChevronDown, ChevronUp, Code2, Play, RotateCcw, Square } from 'lucide-react';
import {
  ChordBlock,
  ChordGridBars,
  ChordMatchMode,
  DEFAULT_PARAMS,
  DURATION_OPTIONS,
  DurationKey,
  GateTriggerType,
  getDisabledControls,
  LogicGateMode,
  MidiNoteEvent,
  RangeableParamKey,
  ScaleId,
  SeqLensParams,
  SEQUENCER_LIST,
  SequencerId,
  SynthVoiceMode,
  VoicingMode,
  WallId,
  WallKeyboardConfig,
  WallOrder,
} from './engine/types';
import { ROOT_NAMES, SCALES } from './engine/scales';
import { buildChordBlocksFromPreset, CHORD_PROGRESSION_PRESETS } from './engine/chords';
import { applyMonophonicChoke, PhysicsSequencerEngine } from './engine/physicsSequencers';
import { AnalogSynthAndMidi } from './engine/audioSynth';
import {
  applyJuceStateSync,
  emitToJuce,
  hasJuceBackend,
  isJucePluginMode,
  JuceStateSyncPayload,
  JuceTelemetryPayload,
  JuceTelemetryStore,
  RANGE_SLOT_BY_KEY,
  sendChordsToJuce,
  sendParamUpdateToJuce,
  sendWallPatchToJuce,
  subscribeFromJuce,
} from './engine/juceBridge';
import { RotaryKnob } from './components/RotaryKnob';
import { ToggleSwitch } from './components/ToggleSwitch';
import { MidiLensCanvas } from './components/MidiLensCanvas';
import { ChordTrackGrid } from './components/ChordTrackGrid';
import { ControlTooltip, TooltipSettingsProvider } from './components/ControlTooltip';
import {
  getDialTooltip,
  getSequencerTooltip,
  getSwitchAndSelectorTooltips,
  getWallControlTooltips,
} from './engine/tooltips';

declare const __JUCE_PLUGIN_BUILD__: boolean;

const IS_JUCE_PLUGIN = isJucePluginMode();

/** Lazy-loaded only in Web Studio preview so offline JUCE plugin bundles omit raw C++ sources and installer images. */
const LazyCodeExportModal =
  typeof __JUCE_PLUGIN_BUILD__ !== 'undefined' && __JUCE_PLUGIN_BUILD__
    ? null
    : React.lazy(() => import('./components/CodeExportModal').then((m) => ({ default: m.CodeExportModal })));

/** O(1) lookup map from progression preset ID to its definition. */
const CHORD_PRESET_BY_ID = new Map(CHORD_PROGRESSION_PRESETS.map((p) => [p.id, p]));

const TOOLTIPS_STORAGE_KEY = 'seqlens_tooltips_enabled';

/** Reads the user's persisted tooltip preference from localStorage, defaulting to enabled. */
function readStoredTooltipsEnabled(): boolean {
  try {
    const raw = window.localStorage.getItem(TOOLTIPS_STORAGE_KEY);
    if (raw === 'false') return false;
  } catch {
    // Ignore storage access errors in restricted iframe sandboxes
  }
  return true;
}

/** Main interactive SEQ Lens plugin preview host and faceplate UI. */
export default function App() {
  // Core sequencer parameter state & transport flags
  const [params, setParams] = useState<SeqLensParams>(DEFAULT_PARAMS);
  const [isPlaying, setIsPlaying] = useState(false);

  // Throttled UI telemetry synced ~20 Hz from the physics & audio engine
  const [vuLevel, setVuLevel] = useState(0);
  const [lastEvent, setLastEvent] = useState<MidiNoteEvent | null>(null);
  const [loopInfo, setLoopInfo] = useState({ captured: 0, progress: 0 });
  const [playheadBeat, setPlayheadBeat] = useState(0);
  const [chordGridExpanded, setChordGridExpanded] = useState(false);
  const [selectedChordPresetId, setSelectedChordPresetId] = useState('');
  const [sampledValues, setSampledValues] = useState<Partial<Record<RangeableParamKey, number>>>({});
  const [showCodeModal, setShowCodeModal] = useState(false);
  const [tooltipsEnabled, setTooltipsEnabled] = useState<boolean>(readStoredTooltipsEnabled);

  /** Updates the global tooltips toggle and persists the preference in localStorage or JUCE APVTS. */
  const handleToggleTooltips = useCallback((checked: boolean) => {
    setTooltipsEnabled(checked);
    if (IS_JUCE_PLUGIN && hasJuceBackend()) {
      emitToJuce('setParam', { id: 'showTooltips', value: checked ? 1 : 0 });
      return;
    }
    try {
      window.localStorage.setItem(TOOLTIPS_STORAGE_KEY, String(checked));
    } catch {
      // Ignore storage access errors in restricted iframe sandboxes
    }
  }, []);

  // Mutable refs allow the 60fps requestAnimationFrame loop to read fresh state without re-subscribing
  const paramsRef = useRef(params);
  paramsRef.current = params;

  const isPlayingRef = useRef(isPlaying);
  isPlayingRef.current = isPlaying;

  const engineRef = useRef<PhysicsSequencerEngine | null>(null);
  if (!IS_JUCE_PLUGIN && !engineRef.current) {
    engineRef.current = new PhysicsSequencerEngine();
  }

  const audioRef = useRef<AnalogSynthAndMidi | null>(null);
  if (!IS_JUCE_PLUGIN && !audioRef.current) {
    audioRef.current = new AnalogSynthAndMidi();
  }

  const juceTelemetryRef = useRef<JuceTelemetryStore | null>(null);
  if (IS_JUCE_PLUGIN && !juceTelemetryRef.current) {
    juceTelemetryRef.current = new JuceTelemetryStore();
  }

  /** Rolling ring of recently emitted MIDI note events rendered on the past half of the MIDI Lens. */
  const recentEventsRef = useRef<MidiNoteEvent[]>([]);

  /** Updates a single top-level field on `SeqLensParams` and forwards to JUCE APVTS in plugin mode. */
  const updateParam = useCallback(<K extends keyof SeqLensParams>(key: K, value: SeqLensParams[K]) => {
    setParams((prev) => ({ ...prev, [key]: value }));
    if (IS_JUCE_PLUGIN && hasJuceBackend()) {
      sendParamUpdateToJuce(key, value);
    }
  }, []);

  /** Assigns or clears the secondary random-range endpoint for a right-dragged rotary dial. */
  const updateRange = useCallback((key: RangeableParamKey, end: number | undefined) => {
    setParams((prev) => {
      const nextRanges = { ...prev.paramRanges };
      if (end === undefined) {
        delete nextRanges[key];
      } else {
        nextRanges[key] = end;
      }
      return { ...prev, paramRanges: nextRanges };
    });
    if (IS_JUCE_PLUGIN && hasJuceBackend()) {
      emitToJuce('setParamRange', {
        slot: RANGE_SLOT_BY_KEY[key],
        active: end !== undefined,
        endValue: end ?? paramsRef.current[key],
      });
    }
  }, []);

  /** Patches configuration (enabled, octaveOffset, order, activeKeys) on one Ricochet Chamber wall. */
  const updateWallKeyboard = useCallback((wall: WallId, patch: Partial<WallKeyboardConfig>) => {
    setParams((prev) => ({
      ...prev,
      wallKeyboards: {
        ...prev.wallKeyboards,
        [wall]: {
          ...prev.wallKeyboards[wall],
          ...patch,
        },
      },
    }));
    if (IS_JUCE_PLUGIN && hasJuceBackend()) {
      sendWallPatchToJuce(wall, patch);
    }
  }, []);

  /** Toggles an individual key on or off when clicked directly on a Ricochet Chamber wall. */
  const handleToggleWallKey = useCallback((wall: WallId, keyIdx: number) => {
    setParams((prev) => {
      const curr = prev.wallKeyboards[wall];
      const nextKeys = [...curr.activeKeys];
      nextKeys[keyIdx] = !nextKeys[keyIdx];
      if (IS_JUCE_PLUGIN && hasJuceBackend()) {
        sendWallPatchToJuce(wall, { activeKeys: nextKeys });
      }
      return {
        ...prev,
        wallKeyboards: {
          ...prev.wallKeyboards,
          [wall]: {
            ...curr,
            activeKeys: nextKeys,
          },
        },
      };
    });
  }, []);

  /** Toggles Follow Chords mode and expands/collapses the chord progression grid accordingly. */
  const handleToggleChordFollow = useCallback(() => {
    setParams((prev) => {
      const nextEnabled = !prev.chordFollowEnabled;
      setChordGridExpanded(nextEnabled);
      if (IS_JUCE_PLUGIN && hasJuceBackend()) {
        sendParamUpdateToJuce('chordFollowEnabled', nextEnabled);
        sendChordsToJuce(prev.chords, prev.chordGridBars, nextEnabled, prev.chordMatchMode);
      }
      return { ...prev, chordFollowEnabled: nextEnabled };
    });
  }, []);

  /** Populates the chord grid from a popular progression preset transposed to the current Root key. */
  const handleSelectChordPreset = useCallback((presetId: string) => {
    const preset = CHORD_PRESET_BY_ID.get(presetId);
    if (!preset) return;
    setSelectedChordPresetId(preset.id);
    setParams((prev) => {
      const nextChords = buildChordBlocksFromPreset(preset, prev.rootNote, prev.chordGridBars);
      if (IS_JUCE_PLUGIN && hasJuceBackend()) {
        sendChordsToJuce(nextChords, prev.chordGridBars, prev.chordFollowEnabled, prev.chordMatchMode);
      }
      return {
        ...prev,
        chords: nextChords,
      };
    });
  }, []);

  /** Updates the global Root note and automatically re-transposes any active progression preset. */
  const handleChangeRootNote = useCallback(
    (nextRoot: number) => {
      if (IS_JUCE_PLUGIN && hasJuceBackend()) {
        sendParamUpdateToJuce('rootNote', nextRoot);
      }
      setParams((prev) => {
        const preset = selectedChordPresetId ? CHORD_PRESET_BY_ID.get(selectedChordPresetId) : undefined;
        if (preset) {
          const nextChords = buildChordBlocksFromPreset(preset, nextRoot, prev.chordGridBars);
          if (IS_JUCE_PLUGIN && hasJuceBackend()) {
            sendChordsToJuce(nextChords, prev.chordGridBars, prev.chordFollowEnabled, prev.chordMatchMode);
          }
          return {
            ...prev,
            rootNote: nextRoot,
            chords: nextChords,
          };
        }
        return { ...prev, rootNote: nextRoot };
      });
    },
    [selectedChordPresetId]
  );

  /** Changes the chord grid length (8, 16, or 32 bars), rebuilding presets or clamping custom chords. */
  const handleChangeChordBars = useCallback(
    (nextBars: ChordGridBars) => {
      if (IS_JUCE_PLUGIN && hasJuceBackend()) {
        sendParamUpdateToJuce('chordGridBars', nextBars);
      }
      setParams((prev) => {
        const preset = selectedChordPresetId ? CHORD_PRESET_BY_ID.get(selectedChordPresetId) : undefined;
        if (preset) {
          const nextChords = buildChordBlocksFromPreset(preset, prev.rootNote, nextBars);
          if (IS_JUCE_PLUGIN && hasJuceBackend()) {
            sendChordsToJuce(nextChords, nextBars, prev.chordFollowEnabled, prev.chordMatchMode);
          }
          return {
            ...prev,
            chordGridBars: nextBars,
            chords: nextChords,
          };
        }
        const clampedChords: ChordBlock[] = [];
        for (const ch of prev.chords) {
          if (ch.startBar >= nextBars) continue;
          const maxLen = nextBars - ch.startBar;
          clampedChords.push({
            ...ch,
            lengthBars: Math.max(1, Math.min(ch.lengthBars, maxLen)),
          });
        }
        if (IS_JUCE_PLUGIN && hasJuceBackend()) {
          sendChordsToJuce(clampedChords, nextBars, prev.chordFollowEnabled, prev.chordMatchMode);
        }
        return {
          ...prev,
          chordGridBars: nextBars,
          chords: clampedChords,
        };
      });
    },
    [selectedChordPresetId]
  );

  /** Applies manual chord grid edits and switches the preset dropdown back to Custom. */
  const handleChangeChords = useCallback((nextChords: ChordBlock[]) => {
    setSelectedChordPresetId('');
    setParams((prev) => {
      if (IS_JUCE_PLUGIN && hasJuceBackend()) {
        sendChordsToJuce(nextChords, prev.chordGridBars, prev.chordFollowEnabled, prev.chordMatchMode);
      }
      return { ...prev, chords: nextChords };
    });
  }, []);

  // Forward monitor volume dial updates to the Web Audio master gain node (web preview only)
  useEffect(() => {
    if (!IS_JUCE_PLUGIN) {
      audioRef.current?.setMasterVolume(params.masterVolume);
    }
  }, [params.masterVolume]);

  // Subscribe to C++ JUCE 8 WebBrowserComponent stateSync and live telemetry when hosted in AU/VST3/Standalone
  useEffect(() => {
    if (!IS_JUCE_PLUGIN || !hasJuceBackend()) return;

    const unsubState = subscribeFromJuce<JuceStateSyncPayload>('stateSync', (payload) => {
      setParams((prev) => {
        const { params: next, showTooltips } = applyJuceStateSync(prev, payload);
        setTooltipsEnabled(showTooltips);
        if (next.chordFollowEnabled && !prev.chordFollowEnabled) {
          setChordGridExpanded(true);
        }
        return next;
      });
    });

    const unsubTelemetry = subscribeFromJuce<JuceTelemetryPayload>('telemetry', (payload) => {
      const store = juceTelemetryRef.current;
      if (!store) return;

      const emitted = store.ingest(payload);
      if (emitted.length > 0) {
        const isMono = paramsRef.current.voicingMode === 'monophonic';
        for (const ev of emitted) {
          if (isMono && recentEventsRef.current.length > 0) {
            applyMonophonicChoke(recentEventsRef.current[recentEventsRef.current.length - 1], ev.simTimeSec);
          }
          recentEventsRef.current.push(ev);
        }
        if (recentEventsRef.current.length > 90) {
          recentEventsRef.current.splice(0, recentEventsRef.current.length - 90);
        }
        setLastEvent(emitted[emitted.length - 1]);
      }

      setIsPlaying(Boolean(payload.isPlaying));
      setVuLevel(payload.vuLevel);
      setPlayheadBeat(payload.beatPosition);
      setLoopInfo({ captured: payload.loopCaptured, progress: payload.loopProgress });
    });

    emitToJuce('uiReady', {});
    return () => {
      unsubState();
      unsubTelemetry();
    };
  }, []);

  // Real-time 60fps simulation + audio scheduler loop (Web Studio preview only)
  useEffect(() => {
    if (IS_JUCE_PLUGIN) return;
    let rafId = 0;
    let lastTime = performance.now();
    let uiSyncAccum = 0;

    const tick = (now: number) => {
      const dt = Math.min(0.04, (now - lastTime) / 1000);
      lastTime = now;

      const eng = engineRef.current!;
      const p = paramsRef.current;
      const newEvents = eng.advance(dt, isPlayingRef.current, p);

      if (newEvents.length > 0) {
        for (const ev of newEvents) {
          // In Monophonic mode, visually choke the previous bar on the MIDI Lens so bars never overlap
          if (p.voicingMode === 'monophonic' && recentEventsRef.current.length > 0) {
            applyMonophonicChoke(recentEventsRef.current[recentEventsRef.current.length - 1], ev.simTimeSec);
          }

          recentEventsRef.current.push(ev);
          const effGlide = eng.getLastSampledValues().glideAmount ?? p.glideAmount;
          audioRef.current?.triggerNote(
            ev.midiNote,
            ev.velocity,
            ev.durationSec,
            ev.gatePct,
            ev.ratchets,
            ev.glide,
            effGlide,
            ev.accent,
            p.voiceMode,
            p.voicingMode
          );
        }
        if (recentEventsRef.current.length > 90) {
          recentEventsRef.current.splice(0, recentEventsRef.current.length - 90);
        }
        setLastEvent(newEvents[newEvents.length - 1]);
      }

      // Sync React HUD telemetry (VU needle, loop progress, chord playhead, sampled range dots) at 20 Hz
      uiSyncAccum += dt;
      if (uiSyncAccum >= 0.05) {
        uiSyncAccum = 0;
        const level = audioRef.current?.sampleVuLevel() ?? 0;
        setVuLevel(level);
        const snap = eng.getSnapshot();
        setLoopInfo({ captured: snap.capturedCount, progress: snap.loopProgress01 });
        setPlayheadBeat(snap.beatPosition);
        setSampledValues({ ...eng.getLastSampledValues() });
      }

      rafId = requestAnimationFrame(tick);
    };

    rafId = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(rafId);
  }, []);

  /** Starts or stops the preview transport and unlocks the browser AudioContext on first play. */
  const handleTogglePlay = async () => {
    if (!isPlaying) {
      await audioRef.current?.initAudio();
      audioRef.current?.setMasterVolume(params.masterVolume);
      setIsPlaying(true);
    } else {
      setIsPlaying(false);
      audioRef.current?.stopAll();
    }
  };

  /** Resets all physics simulations, clears the MIDI timeline, and rewinds the playhead to bar 1. */
  const handleResetPhysics = () => {
    engineRef.current?.reset();
    recentEventsRef.current = [];
    setLastEvent(null);
    setPlayheadBeat(0);
    updateParam('loopFrozen', false);
  };

  /** Jumps the preview transport to the start of a specific zero-based bar index. */
  const handleSeekBar = useCallback((barIndex: number) => {
    const targetBeat = Math.max(0, barIndex) * 4;
    engineRef.current?.setBeatPosition(targetBeat);
    setPlayheadBeat(targetBeat);
  }, []);

  /** Erases the rolling Loop Capture buffer and returns to live generative mode. */
  const handleClearLoopBuffer = () => {
    if (IS_JUCE_PLUGIN && hasJuceBackend()) {
      emitToJuce('clearLoop', {});
      updateParam('loopFrozen', false);
      return;
    }
    engineRef.current?.clearLoopBuffer();
    updateParam('loopFrozen', false);
  };

  // Stable canvas callbacks avoiding unnecessary MidiLensCanvas effect restarts
  const getSnapshot = useCallback(
    () => (IS_JUCE_PLUGIN ? juceTelemetryRef.current!.getInterpolatedSnapshot() : engineRef.current!.getSnapshot()),
    []
  );
  const getUpcomingEvents = useCallback(
    (horizonSec: number) =>
      IS_JUCE_PLUGIN
        ? juceTelemetryRef.current!.getUpcomingEvents()
        : engineRef.current!.getUpcomingEvents(horizonSec, paramsRef.current),
    []
  );
  const handleCanvasImpulse = useCallback((nx: number, ny: number, isClick: boolean) => {
    if (IS_JUCE_PLUGIN && hasJuceBackend()) {
      emitToJuce('injectImpulse', { x: nx, y: ny });
      return;
    }
    engineRef.current?.injectImpulse(paramsRef.current.engine, nx, ny, isClick);
  }, []);

  const activeRangeCount = Object.keys(params.paramRanges).length;
  const disabledControls = getDisabledControls(params.engine, params.syncToDaw);
  const ctrlTooltips = getSwitchAndSelectorTooltips(params);
  const sequencerTooltip = getSequencerTooltip(params);

  return (
    <TooltipSettingsProvider enabled={tooltipsEnabled}>
    <div
      onContextMenu={(e) => {
        if (IS_JUCE_PLUGIN) e.preventDefault();
      }}
      className={
        IS_JUCE_PLUGIN
          ? 'h-screen w-full overflow-y-auto p-0 flex flex-col items-stretch justify-start bg-[#171513] select-none'
          : 'min-h-screen w-full py-3 px-3 sm:px-5 flex flex-col items-center justify-center gap-2.5'
      }
    >
      {/* Discreet Preview-Host Utility Strip (only rendered in standalone Web Studio preview) */}
      {!IS_JUCE_PLUGIN && (
      <div className="w-full max-w-[1380px] flex flex-wrap items-center justify-between gap-3 px-2 text-xs text-[#a8a29a]">
        <span className="font-mono-tech text-[11px]">
          Preview Host · Right-click and drag any Clock, Pitch, or Articulation dial to assign a random range
        </span>
        <div className="flex flex-wrap items-center gap-2">
          <label className="flex items-center gap-1.5 mr-1">
            <span className="font-mono-tech text-[11px] text-[#9b958d]">DAW Bar</span>
            <select
              value={Math.floor((((playheadBeat + 1e-6) % (params.chordGridBars * 4)) + params.chordGridBars * 4) % (params.chordGridBars * 4) / 4)}
              onChange={(e) => handleSeekBar(Number(e.target.value))}
              title={tooltipsEnabled ? 'Jump simulated DAW playhead to a specific bar before or during playback' : undefined}
              className="bg-[#252321] text-[#f3be59] font-mono-tech text-[11px] px-2 py-1.5 rounded-[3px] border border-[#45403b] cursor-pointer"
            >
              {Array.from({ length: params.chordGridBars }, (_, idx) => (
                <option key={idx} value={idx}>
                  Bar {idx + 1}
                </option>
              ))}
            </select>
          </label>

          <label className="flex items-center gap-1.5 mr-1">
            <span className="font-mono-tech text-[11px] text-[#9b958d]">Preview Voice</span>
            <select
              value={params.voiceMode}
              onChange={(e) => updateParam('voiceMode', e.target.value as SynthVoiceMode)}
              className="bg-[#252321] text-[#f3be59] font-mono-tech text-[11px] px-2.5 py-1.5 rounded-[3px] border border-[#45403b] cursor-pointer"
            >
              <option value="analog-poly">Analog Poly</option>
              <option value="acid-mono">Acid Mono</option>
              <option value="tape-keys">Tape Keys</option>
            </select>
          </label>

          <button
            type="button"
            onClick={handleTogglePlay}
            className={`flex items-center gap-1.5 px-3 py-1.5 rounded-[3px] text-[11px] font-semibold border transition-colors whitespace-nowrap cursor-pointer ${
              isPlaying
                ? 'bg-[#c96e16] hover:bg-[#b56110] text-[#fff8eb] border-[#783e06]'
                : 'bg-[#252321] hover:bg-[#322f2c] text-[#f3be59] border-[#45403b]'
            }`}
          >
            {isPlaying ? <Square className="w-3 h-3 fill-current" /> : <Play className="w-3 h-3 fill-current" />}
            {isPlaying ? 'Stop Preview' : 'Play Preview'}
          </button>

          <button
            type="button"
            onClick={handleResetPhysics}
            className="flex items-center gap-1.5 px-2.5 py-1.5 rounded-[3px] bg-[#252321] hover:bg-[#322f2c] border border-[#45403b] text-[#d6d2cc] text-[11px] font-medium transition-colors whitespace-nowrap cursor-pointer"
          >
            <RotateCcw className="w-3 h-3" />
            Reset
          </button>

          <button
            type="button"
            onClick={() => setShowCodeModal(true)}
            className="flex items-center gap-1.5 px-3 py-1.5 rounded-[3px] bg-[#252321] hover:bg-[#322f2c] border border-[#45403b] text-[#ece8e1] text-[11px] font-medium transition-colors whitespace-nowrap cursor-pointer"
          >
            <Code2 className="w-3.5 h-3.5 text-[#f3b64c]" />
            VST / AU Source
          </button>
        </div>
      </div>
      )}

      {/* Main 1970s Stereo Plugin Chassis framed by Oiled Walnut Side Cheeks */}
      <main
        className={
          IS_JUCE_PLUGIN
            ? 'w-full min-h-full flex items-stretch overflow-x-hidden border border-[#2b241d]'
            : 'w-full max-w-[1380px] flex items-stretch rounded-[8px] overflow-hidden shadow-[0_32px_80px_rgba(0,0,0,0.82)] border border-[#2b241d]'
        }
      >
        {/* Left Oiled Walnut Cheek */}
        <div className="walnut-cheek w-4 sm:w-6 shrink-0 hidden sm:block" aria-hidden="true" />

        {/* Brushed Steel Main Faceplate */}
        <div className="brushed-steel flex-1 min-w-0 relative px-3.5 sm:px-5 py-2.5 flex flex-col gap-2.5">
          {/* Corner Machined Screws */}
          <span className="chassis-screw absolute top-2 left-2 w-2.5 h-2.5 rounded-full pointer-events-none" aria-hidden="true" />
          <span className="chassis-screw absolute top-2 right-2 w-2.5 h-2.5 rounded-full pointer-events-none" aria-hidden="true" />
          <span className="chassis-screw absolute bottom-2 left-2 w-2.5 h-2.5 rounded-full pointer-events-none" aria-hidden="true" />
          <span className="chassis-screw absolute bottom-2 right-2 w-2.5 h-2.5 rounded-full pointer-events-none" aria-hidden="true" />

          {/* Clean Hardware Plugin Top Bar */}
          <header className="flex flex-wrap items-center justify-between gap-3 pb-2 border-b border-[#8c929a]">
            <div className="flex items-baseline gap-2.5 shrink-0">
              <h1 className="font-display text-2xl font-bold tracking-[0.06em] text-[#1b1d20] leading-none whitespace-nowrap">
                SEQ LENS
              </h1>
              <span className="font-mono-tech text-[10.5px] font-semibold tracking-[0.12em] text-[#494e55] whitespace-nowrap">
                DAZ CORP
              </span>
            </div>

            <div className="flex flex-wrap items-center gap-2.5 shrink-0">
              <ControlTooltip
                tooltip={{
                  title: 'Control Tooltips',
                  body: 'Turns context-aware hover and focus help popups on or off for every dial, switch, and menu on the faceplate.',
                  context: tooltipsEnabled ? 'Tooltips are ON.' : 'Tooltips are OFF.',
                  tone: tooltipsEnabled ? 'default' : 'muted',
                }}
              >
                <label className="inline-flex items-center gap-1.5 px-2 py-1 rounded-[3px] hover:bg-black/[0.05] transition-colors cursor-pointer select-none">
                  <input
                    type="checkbox"
                    checked={tooltipsEnabled}
                    onChange={(e) => handleToggleTooltips(e.target.checked)}
                    className="sr-only peer"
                  />
                  <span
                    aria-hidden="true"
                    className={`w-3.5 h-3.5 rounded-[2px] border flex items-center justify-center shadow-[inset_0_1px_3px_rgba(0,0,0,0.75)] transition-colors peer-focus-visible:outline-2 peer-focus-visible:outline-amber-600 ${
                      tooltipsEnabled
                        ? 'bg-[#17191c] border-[#8c5e18]'
                        : 'bg-[#17191c] border-[#565c64]'
                    }`}
                  >
                    {tooltipsEnabled && (
                      <svg viewBox="0 0 12 12" className="w-2.5 h-2.5 text-[#f3be59]" fill="none">
                        <path
                          d="M2.2 6.2L4.9 8.9L9.8 3.2"
                          stroke="currentColor"
                          strokeWidth="1.9"
                          strokeLinecap="round"
                          strokeLinejoin="round"
                        />
                      </svg>
                    )}
                  </span>
                  <span className="text-[11px] font-semibold tracking-[0.04em] text-[#2b2e32] whitespace-nowrap">
                    Tooltips
                  </span>
                </label>
              </ControlTooltip>

              <ControlTooltip tooltip={sequencerTooltip}>
                <label className="flex items-center gap-2">
                  <span className="text-[11px] font-semibold tracking-[0.05em] text-[#2b2e32] whitespace-nowrap">
                    Sequencer
                  </span>
                  <select
                    value={params.engine}
                    onChange={(e) => updateParam('engine', e.target.value as SequencerId)}
                    className="bg-[#17191c] text-[#f3be59] font-mono-tech text-xs font-medium px-2.5 py-1 rounded-[3px] border border-[#565c64] shadow-[inset_0_2px_4px_rgba(0,0,0,0.7)] focus-visible:outline-2 focus-visible:outline-amber-600 min-w-[205px] cursor-pointer"
                  >
                    {SEQUENCER_LIST.map((seq) => (
                      <option key={seq.id} value={seq.id} className="bg-[#1a1c1f] text-[#eceff3]">
                        {seq.name}
                      </option>
                    ))}
                  </select>
                </label>
              </ControlTooltip>

              {activeRangeCount > 0 && (
                <ControlTooltip
                  tooltip={{
                    title: 'Clear All Parameter Ranges',
                    body: 'Removes every active right-click randomization bar and returns all dials to fixed single values.',
                    context: `${activeRangeCount} active random ${activeRangeCount === 1 ? 'range' : 'ranges'}.`,
                    tone: 'amber',
                  }}
                >
                  <button
                    type="button"
                    onClick={() => updateParam('paramRanges', {})}
                    className="px-2.5 py-1 rounded-[3px] bg-[#c0c4ca] hover:bg-[#d0d4da] border border-[#767c84] font-mono-tech text-[10.5px] font-semibold text-[#6c2b06] transition-colors whitespace-nowrap cursor-pointer"
                  >
                    Clear {activeRangeCount} {activeRangeCount === 1 ? 'Range' : 'Ranges'}
                  </button>
                </ControlTooltip>
              )}
            </div>
          </header>

          {/* Centerpiece: Recessed CRT Physics & Real-Time MIDI Lens + Calibrated Analog MIDI Meters */}
          <MidiLensCanvas
            params={params}
            getSnapshot={getSnapshot}
            getUpcomingEvents={getUpcomingEvents}
            recentEventsRef={recentEventsRef}
            vuLevel={vuLevel}
            lastEvent={lastEvent}
            isPlaying={isPlaying}
            onCanvasImpulse={handleCanvasImpulse}
            onToggleWallKey={handleToggleWallKey}
          />

          {/* Ricochet Chamber: Independent 4-Wall Perimeter Keyboard Customizer */}
          {params.engine === 'ricochet-chamber' && (
            <section className="brushed-steel-recessed rounded-[4px] border border-[#8c929a] px-3.5 py-2">
              <div className="flex flex-wrap items-center justify-between gap-2 pb-1.5 mb-2 border-b border-[#9da3ab]">
                <h2 className="font-display text-xs font-bold tracking-[0.1em] text-[#282b2f] uppercase">
                  4-Wall Perimeter Keyboards
                </h2>
                <span className="font-mono-tech text-[9.5px] text-[#4c5158]">
                  Click any key on the chamber walls above to mute or enable individual notes
                </span>
              </div>

              <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-4 gap-2">
                {(
                  [
                    { id: 'top', label: 'Top Wall', accent: 'text-[#9c4c07]' },
                    { id: 'bottom', label: 'Bottom Wall', accent: 'text-[#9c4c07]' },
                    { id: 'left', label: 'Left Wall', accent: 'text-[#115e59]' },
                    { id: 'right', label: 'Right Wall', accent: 'text-[#115e59]' },
                  ] as { id: WallId; label: string; accent: string }[]
                ).map((wall) => {
                  const cfg = params.wallKeyboards[wall.id];
                  const activeCount = cfg.activeKeys
                    .slice(0, Math.round(params.noteCount))
                    .filter(Boolean).length;
                  const wallTips = getWallControlTooltips(wall.id, params);

                  return (
                    <div
                      key={wall.id}
                      className={`min-w-0 overflow-hidden rounded-[3px] border px-2.5 py-1.5 flex flex-col gap-1.5 transition-opacity ${
                        cfg.enabled
                          ? 'bg-[#c5c9cf]/75 border-[#8b9199]'
                          : 'bg-[#b7bcc3]/55 border-[#9aa0a8] opacity-65'
                      }`}
                    >
                      {/* Row 1: Wall Title, Active Key Count & Enable Toggle */}
                      <div className="flex items-center justify-between gap-2 min-w-0">
                        <div className="flex items-baseline gap-1.5 min-w-0">
                          <span className={`font-display text-xs font-bold tracking-[0.07em] uppercase whitespace-nowrap ${wall.accent}`}>
                            {wall.label}
                          </span>
                          <span className="font-mono-tech text-[10px] text-[#454a52] whitespace-nowrap">
                            {activeCount}/{Math.round(params.noteCount)}
                          </span>
                        </div>
                        <ControlTooltip tooltip={wallTips.toggle} className="shrink-0">
                          <button
                            type="button"
                            onClick={() => updateWallKeyboard(wall.id, { enabled: !cfg.enabled })}
                            className={`px-2 py-0.5 rounded-[2px] font-mono-tech text-[10px] font-semibold border cursor-pointer transition-colors ${
                              cfg.enabled
                                ? 'bg-[#1a1c1f] text-[#f3b64c] border-[#3d424a]'
                                : 'bg-[#a6acb4] text-[#35393f] border-[#7c828a]'
                            }`}
                          >
                            {cfg.enabled ? 'ON' : 'MUTE'}
                          </button>
                        </ControlTooltip>
                      </div>

                      {/* Row 2: Octave & Key Mapping Selectors */}
                      <div className="grid grid-cols-2 gap-2 min-w-0">
                        <ControlTooltip tooltip={wallTips.octave} className="w-full min-w-0">
                          <label className="flex flex-col gap-0.5 w-full min-w-0">
                            <span className="font-mono-tech text-[9.5px] font-semibold text-[#31353a] leading-tight">
                              Octave
                            </span>
                            <select
                              value={cfg.octaveOffset}
                              disabled={!cfg.enabled}
                              onChange={(e) =>
                                updateWallKeyboard(wall.id, { octaveOffset: Number(e.target.value) })
                              }
                              className="w-full min-w-0 bg-[#181a1d] text-[#f3be59] font-mono-tech text-[10.5px] px-1.5 py-1 rounded-[2px] border border-[#555b63] cursor-pointer disabled:opacity-45"
                            >
                              {[-2, -1, 0, 1, 2].map((oct) => (
                                <option key={oct} value={oct}>
                                  {oct > 0 ? `+${oct} Oct` : oct === 0 ? '0 Oct' : `${oct} Oct`}
                                </option>
                              ))}
                            </select>
                          </label>
                        </ControlTooltip>

                        <ControlTooltip tooltip={wallTips.order} className="w-full min-w-0">
                          <label className="flex flex-col gap-0.5 w-full min-w-0">
                            <span className="font-mono-tech text-[9.5px] font-semibold text-[#31353a] leading-tight">
                              Key Order
                            </span>
                            <select
                              value={cfg.order}
                              disabled={!cfg.enabled}
                              onChange={(e) =>
                                updateWallKeyboard(wall.id, { order: e.target.value as WallOrder })
                              }
                              className="w-full min-w-0 bg-[#181a1d] text-[#f3be59] font-mono-tech text-[10.5px] px-1.5 py-1 rounded-[2px] border border-[#555b63] cursor-pointer disabled:opacity-45"
                            >
                              <option value="asc">Low → Hi</option>
                              <option value="desc">Hi → Low</option>
                              <option value="center">Center</option>
                            </select>
                          </label>
                        </ControlTooltip>
                      </div>

                      {/* Row 3: Quick Key Mask Presets */}
                      <div className="flex items-center justify-between gap-2 pt-1.5 border-t border-[#9fa5ad]/70 min-w-0">
                        <span className="font-mono-tech text-[9.5px] font-semibold text-[#31353a] whitespace-nowrap">
                          Keys
                        </span>
                        <div className="grid grid-cols-2 gap-1.5 flex-1 max-w-[140px]">
                          <ControlTooltip tooltip={wallTips.allKeys} className="w-full">
                            <button
                              type="button"
                              disabled={!cfg.enabled}
                              onClick={() =>
                                updateWallKeyboard(wall.id, { activeKeys: new Array(16).fill(true) })
                              }
                              className="w-full px-2 py-0.5 rounded-[2px] bg-[#b8bec5] hover:bg-[#cfd4da] border border-[#80868e] font-mono-tech text-[9.5px] font-semibold text-[#23262b] whitespace-nowrap text-center cursor-pointer disabled:opacity-40"
                            >
                              All
                            </button>
                          </ControlTooltip>
                          <ControlTooltip tooltip={wallTips.triadKeys} className="w-full">
                            <button
                              type="button"
                              disabled={!cfg.enabled}
                              onClick={() =>
                                updateWallKeyboard(wall.id, {
                                  activeKeys: Array.from({ length: 16 }, (_, i) => i % 2 === 0),
                                })
                              }
                              className="w-full px-2 py-0.5 rounded-[2px] bg-[#b8bec5] hover:bg-[#cfd4da] border border-[#80868e] font-mono-tech text-[9.5px] font-semibold text-[#23262b] whitespace-nowrap text-center cursor-pointer disabled:opacity-40"
                            >
                              Triad
                            </button>
                          </ControlTooltip>
                        </div>
                      </div>
                    </div>
                  );
                })}
              </div>
            </section>
          )}

          {/* Expandable 8 / 16 / 32 Bar Chord Progression Grid (hidden by default until Chord Follow is selected) */}
          {params.chordFollowEnabled && chordGridExpanded && (
            <ChordTrackGrid
              chords={params.chords}
              totalBars={params.chordGridBars}
              matchMode={params.chordMatchMode}
              beatPosition={playheadBeat}
              fallbackRoot={params.rootNote}
              fallbackScale={params.scale}
              selectedPresetId={selectedChordPresetId}
              onSelectPreset={handleSelectChordPreset}
              onChangeTotalBars={handleChangeChordBars}
              onChangeMatchMode={(m: ChordMatchMode) => updateParam('chordMatchMode', m)}
              onChangeChords={handleChangeChords}
              onSeekBar={handleSeekBar}
              barsTooltip={ctrlTooltips.chordGridBars}
              matchModeTooltip={ctrlTooltips.chordMatchMode}
              presetTooltip={ctrlTooltips.chordProgressionPreset}
            />
          )}

          {/* Section 1: Clock, Pitch Quantizer & Physics Dynamics */}
          <section className="brushed-steel-recessed rounded-[4px] border border-[#8c929a] px-3.5 py-2">
            <div className="flex flex-wrap items-center justify-between gap-2 pb-1.5 mb-2 border-b border-[#9da3ab]">
              <div className="flex items-baseline gap-2.5">
                <h2 className="font-display text-xs font-bold tracking-[0.1em] text-[#282b2f] uppercase">
                  Clock, Pitch Quantizer & Physics Dynamics
                </h2>
                <span className="font-mono-tech text-[9.5px] text-[#4c5158] hidden lg:inline">
                  Right-drag dial to set random range
                </span>
              </div>

              {/* Inline Scale, Root, Duration & Chord Follow Controls */}
              <div className="flex flex-wrap items-center gap-2.5">
                <ControlTooltip tooltip={ctrlTooltips.duration}>
                  <label className="flex items-center gap-1.5">
                    <span className="text-[10px] font-semibold text-[#31353a]">Duration</span>
                    <select
                      value={params.duration}
                      onChange={(e) => updateParam('duration', e.target.value as DurationKey)}
                      className="bg-[#181a1d] text-[#f3be59] font-mono-tech text-[11px] px-2 py-0.5 rounded-[3px] border border-[#555b63] cursor-pointer"
                    >
                      {DURATION_OPTIONS.map((d) => (
                        <option key={d.key} value={d.key}>
                          {d.key}
                        </option>
                      ))}
                    </select>
                  </label>
                </ControlTooltip>

                <ControlTooltip tooltip={ctrlTooltips.root}>
                  <label className="flex items-center gap-1.5">
                    <span className="text-[10px] font-semibold text-[#31353a]">Root</span>
                    <select
                      value={params.rootNote}
                      onChange={(e) => handleChangeRootNote(Number(e.target.value))}
                      className="bg-[#181a1d] text-[#f3be59] font-mono-tech text-[11px] px-2 py-0.5 rounded-[3px] border border-[#555b63] cursor-pointer"
                    >
                      {ROOT_NAMES.map((r, idx) => (
                        <option key={r} value={idx}>
                          {r}
                        </option>
                      ))}
                    </select>
                  </label>
                </ControlTooltip>

                <ControlTooltip tooltip={ctrlTooltips.scale}>
                  <label className="flex items-center gap-1.5">
                    <span className="text-[10px] font-semibold text-[#31353a]">Scale</span>
                    <select
                      value={params.scale}
                      onChange={(e) => updateParam('scale', e.target.value as ScaleId)}
                      className="bg-[#181a1d] text-[#f3be59] font-mono-tech text-[11px] px-2 py-0.5 rounded-[3px] border border-[#555b63] cursor-pointer"
                    >
                      {SCALES.map((s) => (
                        <option key={s.id} value={s.id}>
                          {s.name}
                        </option>
                      ))}
                    </select>
                  </label>
                </ControlTooltip>

                <div className="flex items-center gap-1">
                  <ControlTooltip tooltip={ctrlTooltips.chordFollow}>
                    <button
                      type="button"
                      onClick={handleToggleChordFollow}
                      className={`px-2 py-0.5 rounded-[3px] font-mono-tech text-[10.5px] font-semibold border transition-colors whitespace-nowrap cursor-pointer ${
                        params.chordFollowEnabled
                          ? 'bg-[#1a1c1f] text-[#f3be59] border-[#b4690e] shadow-[inset_0_1px_4px_rgba(0,0,0,0.65)]'
                          : 'bg-[#c5c9cf] hover:bg-[#d3d7dd] text-[#282b30] border-[#787e86]'
                      }`}
                    >
                      {params.chordFollowEnabled
                        ? `Chord Follow · ${params.chordGridBars}B`
                        : 'Follow Chords'}
                    </button>
                  </ControlTooltip>

                  {params.chordFollowEnabled && (
                    <button
                      type="button"
                      onClick={() => setChordGridExpanded((v) => !v)}
                      title={tooltipsEnabled ? (chordGridExpanded ? 'Collapse Chord Grid' : 'Expand Chord Grid') : undefined}
                      aria-label={chordGridExpanded ? 'Collapse Chord Grid' : 'Expand Chord Grid'}
                      className="p-0.5 rounded-[3px] bg-[#1a1c1f] hover:bg-[#2a2e34] text-[#f3be59] border border-[#555b63] cursor-pointer"
                    >
                      {chordGridExpanded ? (
                        <ChevronUp className="w-3.5 h-3.5" />
                      ) : (
                        <ChevronDown className="w-3.5 h-3.5" />
                      )}
                    </button>
                  )}
                </div>
              </div>
            </div>

            <div className="grid grid-cols-3 sm:grid-cols-5 lg:grid-cols-9 gap-2 items-center justify-items-center">
              <ToggleSwitch
                label="DAW Sync"
                checked={params.syncToDaw}
                onLabel="SYNC"
                offLabel="FREE"
                onChange={(v) => updateParam('syncToDaw', v)}
                tooltip={ctrlTooltips.dawSync}
              />
              <RotaryKnob
                label="Tempo"
                value={params.bpm}
                min={40}
                max={240}
                step={1}
                defaultValue={118}
                unit=" bpm"
                disabled={Boolean(disabledControls.bpm)}
                disabledReason={disabledControls.bpm}
                rangeEnd={params.paramRanges.bpm}
                sampledValue={sampledValues.bpm}
                onChange={(v) => updateParam('bpm', v)}
                onRangeChange={(end) => updateRange('bpm', end)}
                tooltip={getDialTooltip('bpm', params, disabledControls.bpm)}
              />
              <RotaryKnob
                label="Speed"
                value={params.speedMult}
                min={0.25}
                max={4}
                step={0.05}
                defaultValue={1}
                formatValue={(v) => `${v.toFixed(2)}x`}
                disabled={Boolean(disabledControls.speedMult)}
                disabledReason={disabledControls.speedMult}
                rangeEnd={params.paramRanges.speedMult}
                sampledValue={sampledValues.speedMult}
                onChange={(v) => updateParam('speedMult', v)}
                onRangeChange={(end) => updateRange('speedMult', end)}
                tooltip={getDialTooltip('speedMult', params, disabledControls.speedMult)}
              />
              <RotaryKnob
                label="Notes"
                value={params.noteCount}
                min={1}
                max={16}
                step={1}
                defaultValue={8}
                disabled={Boolean(disabledControls.noteCount)}
                disabledReason={disabledControls.noteCount}
                rangeEnd={params.paramRanges.noteCount}
                sampledValue={sampledValues.noteCount}
                onChange={(v) => updateParam('noteCount', v)}
                onRangeChange={(end) => updateRange('noteCount', end)}
                tooltip={getDialTooltip('noteCount', params, disabledControls.noteCount)}
              />
              <RotaryKnob
                label="Base Oct"
                value={params.baseOctave}
                min={1}
                max={6}
                step={1}
                defaultValue={3}
                formatValue={(v) => `C${Math.round(v)}`}
                disabled={Boolean(disabledControls.baseOctave)}
                disabledReason={disabledControls.baseOctave}
                rangeEnd={params.paramRanges.baseOctave}
                sampledValue={sampledValues.baseOctave}
                onChange={(v) => updateParam('baseOctave', v)}
                onRangeChange={(end) => updateRange('baseOctave', end)}
                tooltip={getDialTooltip('baseOctave', params, disabledControls.baseOctave)}
              />
              <RotaryKnob
                label="Oct Range"
                value={params.octaveRange}
                min={1}
                max={5}
                step={1}
                defaultValue={2}
                formatValue={(v) => `${Math.round(v)} oct`}
                disabled={Boolean(disabledControls.octaveRange)}
                disabledReason={disabledControls.octaveRange}
                rangeEnd={params.paramRanges.octaveRange}
                sampledValue={sampledValues.octaveRange}
                onChange={(v) => updateParam('octaveRange', v)}
                onRangeChange={(end) => updateRange('octaveRange', end)}
                tooltip={getDialTooltip('octaveRange', params, disabledControls.octaveRange)}
              />
              <RotaryKnob
                label="Gravity"
                value={params.gravity}
                min={0}
                max={1}
                step={0.01}
                defaultValue={0.58}
                formatValue={(v) => `${Math.round(v * 100)}%`}
                disabled={Boolean(disabledControls.gravity)}
                disabledReason={disabledControls.gravity}
                rangeEnd={params.paramRanges.gravity}
                sampledValue={sampledValues.gravity}
                onChange={(v) => updateParam('gravity', v)}
                onRangeChange={(end) => updateRange('gravity', end)}
                tooltip={getDialTooltip('gravity', params, disabledControls.gravity)}
              />
              <RotaryKnob
                label="Damping"
                value={params.friction}
                min={0}
                max={1}
                step={0.01}
                defaultValue={0.2}
                formatValue={(v) => `${Math.round(v * 100)}%`}
                disabled={Boolean(disabledControls.friction)}
                disabledReason={disabledControls.friction}
                rangeEnd={params.paramRanges.friction}
                sampledValue={sampledValues.friction}
                onChange={(v) => updateParam('friction', v)}
                onRangeChange={(end) => updateRange('friction', end)}
                tooltip={getDialTooltip('friction', params, disabledControls.friction)}
              />
              <RotaryKnob
                label="Chaos"
                value={params.chaos}
                min={0}
                max={1}
                step={0.01}
                defaultValue={0.34}
                formatValue={(v) => `${Math.round(v * 100)}%`}
                disabled={Boolean(disabledControls.chaos)}
                disabledReason={disabledControls.chaos}
                rangeEnd={params.paramRanges.chaos}
                sampledValue={sampledValues.chaos}
                onChange={(v) => updateParam('chaos', v)}
                onRangeChange={(end) => updateRange('chaos', end)}
                tooltip={getDialTooltip('chaos', params, disabledControls.chaos)}
              />
            </div>
          </section>

          {/* Bottom Split: Section 2 (Articulation & Expression) + Section 3 (Evolution, Loop Capture & Logic) */}
          <div className="grid grid-cols-1 lg:grid-cols-12 gap-2.5 items-stretch">
            {/* Section 2: Articulation & Expression */}
            <section className="lg:col-span-6 brushed-steel-recessed rounded-[4px] border border-[#8c929a] px-3.5 py-2 flex flex-col justify-between">
              <div className="flex items-center justify-between gap-2 pb-1.5 mb-2 border-b border-[#9da3ab]">
                <h2 className="font-display text-xs font-bold tracking-[0.1em] text-[#282b2f] uppercase">
                  Articulation & Expression
                </h2>
                <span className="font-mono-tech text-[9.5px] text-[#454a52]">
                  Right-drag for range · &gt;100% Gate = legato
                </span>
              </div>

              <div className="grid grid-cols-3 sm:grid-cols-5 gap-2 items-center justify-items-center">
                <RotaryKnob
                  label="Gate Length"
                  value={params.gateLengthPct}
                  min={5}
                  max={150}
                  step={1}
                  defaultValue={78}
                  formatValue={(v) => `${Math.round(v)}%`}
                  rangeEnd={params.paramRanges.gateLengthPct}
                  sampledValue={sampledValues.gateLengthPct}
                  onChange={(v) => updateParam('gateLengthPct', v)}
                  onRangeChange={(end) => updateRange('gateLengthPct', end)}
                  tooltip={getDialTooltip('gateLengthPct', params)}
                />
                <RotaryKnob
                  label="Velocity"
                  value={params.velocityBase}
                  min={1}
                  max={127}
                  step={1}
                  defaultValue={98}
                  rangeEnd={params.paramRanges.velocityBase}
                  sampledValue={sampledValues.velocityBase}
                  onChange={(v) => updateParam('velocityBase', v)}
                  onRangeChange={(end) => updateRange('velocityBase', end)}
                  tooltip={getDialTooltip('velocityBase', params)}
                />
                <RotaryKnob
                  label="Vel Variety"
                  value={params.velocityVariety}
                  min={0}
                  max={1}
                  step={0.01}
                  defaultValue={0.28}
                  formatValue={(v) => `${Math.round(v * 100)}%`}
                  rangeEnd={params.paramRanges.velocityVariety}
                  sampledValue={sampledValues.velocityVariety}
                  onChange={(v) => updateParam('velocityVariety', v)}
                  onRangeChange={(end) => updateRange('velocityVariety', end)}
                  tooltip={getDialTooltip('velocityVariety', params)}
                />
                <RotaryKnob
                  label="Ratchet Prob"
                  value={params.ratchetProb}
                  min={0}
                  max={1}
                  step={0.01}
                  defaultValue={0.22}
                  formatValue={(v) => `${Math.round(v * 100)}%`}
                  rangeEnd={params.paramRanges.ratchetProb}
                  sampledValue={sampledValues.ratchetProb}
                  onChange={(v) => updateParam('ratchetProb', v)}
                  onRangeChange={(end) => updateRange('ratchetProb', end)}
                  tooltip={getDialTooltip('ratchetProb', params)}
                />
                <RotaryKnob
                  label="Glide / Slide"
                  value={params.glideAmount}
                  min={0}
                  max={1}
                  step={0.01}
                  defaultValue={0.24}
                  formatValue={(v) => `${Math.round(v * 100)}%`}
                  rangeEnd={params.paramRanges.glideAmount}
                  sampledValue={sampledValues.glideAmount}
                  onChange={(v) => updateParam('glideAmount', v)}
                  onRangeChange={(end) => updateRange('glideAmount', end)}
                  tooltip={getDialTooltip('glideAmount', params)}
                />
              </div>

              <div className="mt-2 pt-1.5 border-t border-[#9da3ab] flex flex-wrap items-center justify-between gap-2">
                {/* Ratchet Multiplier Selector */}
                <ControlTooltip tooltip={ctrlTooltips.ratchets}>
                  <div className="flex items-center gap-2">
                    <span className="text-[10px] font-semibold tracking-[0.05em] text-[#2a2c2f]">
                      Ratchets
                    </span>
                    <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
                      {([1, 2, 3, 4] as const).map((r) => (
                        <button
                          key={r}
                          type="button"
                          onClick={() => updateParam('ratchetCount', r)}
                          className={`px-2 py-0.5 text-[10.5px] font-mono-tech font-semibold rounded-[2px] transition-colors cursor-pointer ${
                            params.ratchetCount === r
                              ? 'bg-[#1a1c1f] text-[#f3b64c]'
                              : 'text-[#282b30] hover:bg-[#b8bec5]'
                          }`}
                        >
                          {r}x
                        </button>
                      ))}
                    </div>
                  </div>
                </ControlTooltip>

                {/* Binary Accent Toggle */}
                <ToggleSwitch
                  label="Accent Mode"
                  checked={params.accentMode}
                  onLabel="BINARY"
                  offLabel="HUMAN"
                  onChange={(v) => updateParam('accentMode', v)}
                  tooltip={ctrlTooltips.accentMode}
                />
              </div>
            </section>

            {/* Section 3: Evolution, Loop Capture & Boolean Logic */}
            <section className="lg:col-span-6 brushed-steel-recessed rounded-[4px] border border-[#8c929a] px-3.5 py-2 flex flex-col justify-between">
              <div className="flex items-center justify-between gap-2 pb-1.5 mb-2 border-b border-[#9da3ab]">
                <h2 className="font-display text-xs font-bold tracking-[0.1em] text-[#282b2f] uppercase">
                  Evolution, Loop Capture & Boolean Logic
                </h2>
                <span className="font-mono-tech text-[10px] text-[#454a52]">
                  Buffer: {loopInfo.captured} notes
                </span>
              </div>

              <div className="flex items-center justify-between gap-3">
                <RotaryKnob
                  label="Mutation Rate"
                  value={params.mutationRate}
                  min={0}
                  max={1}
                  step={0.01}
                  defaultValue={0.18}
                  formatValue={(v) => `${Math.round(v * 100)}%`}
                  onChange={(v) => updateParam('mutationRate', v)}
                  tooltip={getDialTooltip('mutationRate', params)}
                />

                {/* Loop Capture Freeze Controls */}
                <div className="flex flex-col gap-1.5 flex-1 min-w-[185px]">
                  <ControlTooltip tooltip={ctrlTooltips.looperWindow} className="w-full">
                    <div className="flex items-center justify-between gap-2 w-full">
                      <span className="text-[10.5px] font-semibold tracking-[0.05em] text-[#2a2c2f]">
                        Looper Window
                      </span>
                      <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
                        {([1, 2, 4, 8] as const).map((bars) => (
                          <button
                            key={bars}
                            type="button"
                            onClick={() => updateParam('loopBars', bars)}
                            className={`px-2 py-0.5 text-[10.5px] font-mono-tech font-semibold rounded-[2px] transition-colors cursor-pointer ${
                              params.loopBars === bars
                                ? 'bg-[#1a1c1f] text-[#f3b64c]'
                                : 'text-[#282b30] hover:bg-[#b8bec5]'
                            }`}
                          >
                            {bars}B
                          </button>
                        ))}
                      </div>
                    </div>
                  </ControlTooltip>

                  {/* Loop Buffer Progress Bar */}
                  <div className="h-2 w-full rounded-[2px] bg-[#1b1e22] border border-[#5f656d] overflow-hidden">
                    <div
                      className={`h-full transition-all duration-75 ${
                        params.loopFrozen ? 'bg-[#60a5fa]' : 'bg-[#d98722]'
                      }`}
                      style={{ width: `${Math.round(loopInfo.progress * 100)}%` }}
                    />
                  </div>

                  <div className="flex items-center gap-1.5">
                    <ControlTooltip tooltip={ctrlTooltips.freezeCapture} className="flex-1">
                      <button
                        type="button"
                        onClick={() => updateParam('loopFrozen', !params.loopFrozen)}
                        className={`w-full py-1 px-2.5 rounded-[3px] text-[10.5px] font-mono-tech font-semibold border transition-colors whitespace-nowrap cursor-pointer ${
                          params.loopFrozen
                            ? 'bg-[#1d4ed8] text-white border-[#1e3a8a]'
                            : 'bg-[#cfd3d9] hover:bg-[#dde0e5] text-[#1d2024] border-[#737981]'
                        }`}
                      >
                        {params.loopFrozen ? 'Unfreeze Loop' : 'Freeze Capture'}
                      </button>
                    </ControlTooltip>
                    <ControlTooltip tooltip={ctrlTooltips.clearBuffer}>
                      <button
                        type="button"
                        onClick={handleClearLoopBuffer}
                        className="py-1 px-2 rounded-[3px] text-[10.5px] font-mono-tech font-semibold bg-[#c2c6cc] hover:bg-[#d1d5db] text-[#282b30] border border-[#787e86] transition-colors whitespace-nowrap cursor-pointer"
                      >
                        Clear
                      </button>
                    </ControlTooltip>
                  </div>
                </div>

                {/* Internal Synth Monitor Volume (Web Preview only — MIDI FX plugin routes directly to DAW) */}
                {!IS_JUCE_PLUGIN && (
                  <RotaryKnob
                    label="Monitor Vol"
                    value={params.masterVolume}
                    min={0}
                    max={1}
                    step={0.01}
                    defaultValue={0.72}
                    size="sm"
                    formatValue={(v) => `${Math.round(v * 100)}%`}
                    onChange={(v) => updateParam('masterVolume', v)}
                    tooltip={getDialTooltip('masterVolume', params)}
                  />
                )}
              </div>

              {/* Boolean Logic Gates + Gate Types + Poly/Mono Voicing */}
              <div className="mt-2 pt-1.5 border-t border-[#9da3ab] flex flex-wrap items-center justify-between gap-1.5">
                <ControlTooltip tooltip={ctrlTooltips.logicMode}>
                  <div className="flex items-center gap-1">
                    <span className="text-[10px] font-semibold text-[#2a2c2f]">Logic</span>
                    <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
                      {(['OFF', 'AND', 'OR', 'XOR'] as LogicGateMode[]).map((mode) => (
                        <button
                          key={mode}
                          type="button"
                          onClick={() => updateParam('logicMode', mode)}
                          className={`px-1.5 py-0.5 text-[10px] font-mono-tech font-semibold rounded-[2px] transition-colors cursor-pointer ${
                            params.logicMode === mode
                              ? 'bg-[#1a1c1f] text-[#f3b64c]'
                              : 'text-[#282b30] hover:bg-[#b8bec5]'
                          }`}
                        >
                          {mode}
                        </button>
                      ))}
                    </div>
                  </div>
                </ControlTooltip>

                <ControlTooltip tooltip={ctrlTooltips.gateType}>
                  <div className="flex items-center gap-1">
                    <span className="text-[10px] font-semibold text-[#2a2c2f]">Gate</span>
                    <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
                      {(['Single', 'Multiple', 'Hold'] as GateTriggerType[]).map((gt) => (
                        <button
                          key={gt}
                          type="button"
                          onClick={() => updateParam('gateType', gt)}
                          className={`px-1.5 py-0.5 text-[10px] font-mono-tech font-semibold rounded-[2px] transition-colors cursor-pointer ${
                            params.gateType === gt
                              ? 'bg-[#1a1c1f] text-[#f3b64c]'
                              : 'text-[#282b30] hover:bg-[#b8bec5]'
                          }`}
                        >
                          {gt}
                        </button>
                      ))}
                    </div>
                  </div>
                </ControlTooltip>

                <ControlTooltip tooltip={ctrlTooltips.voicingMode}>
                  <div className="flex items-center gap-1">
                    <span className="text-[10px] font-semibold text-[#2a2c2f]">Voice</span>
                    <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
                      {(
                        [
                          { id: 'polyphonic', label: 'Poly' },
                          { id: 'monophonic', label: 'Mono' },
                        ] as { id: VoicingMode; label: string }[]
                      ).map((vm) => (
                        <button
                          key={vm.id}
                          type="button"
                          onClick={() => updateParam('voicingMode', vm.id)}
                          className={`px-2 py-0.5 text-[10px] font-mono-tech font-semibold rounded-[2px] transition-colors cursor-pointer ${
                            params.voicingMode === vm.id
                              ? 'bg-[#1a1c1f] text-[#f3b64c]'
                              : 'text-[#282b30] hover:bg-[#b8bec5]'
                          }`}
                        >
                          {vm.label}
                        </button>
                      ))}
                    </div>
                  </div>
                </ControlTooltip>
              </div>
            </section>
          </div>
        </div>

        {/* Right Oiled Walnut Cheek */}
        <div className="walnut-cheek w-4 sm:w-6 shrink-0 hidden sm:block" aria-hidden="true" />
      </main>

      {LazyCodeExportModal && showCodeModal && (
        <Suspense fallback={null}>
          <LazyCodeExportModal open={showCodeModal} onClose={() => setShowCodeModal(false)} />
        </Suspense>
      )}
    </div>
    </TooltipSettingsProvider>
  );
}
