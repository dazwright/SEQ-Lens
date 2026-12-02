/**
 * Bidirectional JUCE 8 WebBrowserComponent bridge for SEQ Lens.
 *
 * When running inside the embedded AU / VST3 / Standalone JUCE 8 WebView
 * (`window.__JUCE__.backend`), this module routes all UI edits directly to the
 * C++ `SEQLensAudioProcessor` via `emitEvent` and translates incoming C++
 * `stateSync` and `telemetry` events into React `SeqLensParams`,
 * `PhysicsStateSnapshot`, and scrolling `MidiNoteEvent` timelines.
 *
 * When running in the standalone Web Studio browser preview, `isJucePluginMode()`
 * returns false and the local TypeScript physics + Web Audio synth engine runs as usual.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */
import { midiToNoteName, SCALES } from './scales';
import { PhysicsStateSnapshot, ParticleBody, TrailPoint } from './physicsSequencers';
import {
  ChordBlock,
  ChordGridBars,
  ChordMatchMode,
  DEFAULT_PARAMS,
  DURATION_OPTIONS,
  DurationKey,
  GateTriggerType,
  LogicGateMode,
  MidiNoteEvent,
  RangeableParamKey,
  ScaleId,
  SeqLensParams,
  SEQUENCER_LIST,
  SequencerId,
  VoicingMode,
  WallId,
  WallOrder,
} from './types';

declare const __JUCE_PLUGIN_BUILD__: boolean;

interface JuceBackendApi {
  addEventListener: (eventId: string, fn: (payload: unknown) => void) => unknown;
  removeEventListener?: (token: unknown) => void;
  emitEvent: (eventId: string, payload: unknown) => void;
}

declare global {
  interface Window {
    __JUCE__?: {
      backend?: JuceBackendApi;
    };
  }
}

/** True when compiled as the embedded plugin UI or running inside JUCE 8's WebBrowserComponent. */
export function isJucePluginMode(): boolean {
  const buildFlag = typeof __JUCE_PLUGIN_BUILD__ !== 'undefined' && Boolean(__JUCE_PLUGIN_BUILD__);
  const runtimeBridge = typeof window !== 'undefined' && Boolean(window.__JUCE__?.backend);
  return buildFlag || runtimeBridge;
}

/** True when JUCE 8's native JS bridge (`window.__JUCE__.backend`) is live. */
export function hasJuceBackend(): boolean {
  return typeof window !== 'undefined' && Boolean(window.__JUCE__?.backend);
}

/** Emits a named event and JSON-serializable payload to C++ `Options::withEventListener`. */
export function emitToJuce(eventId: string, payload: unknown): void {
  try {
    window.__JUCE__?.backend?.emitEvent(eventId, payload);
  } catch {
    // Ignore transient bridge errors while WebView is tearing down
  }
}

/** Subscribes to events pushed from C++ `WebBrowserComponent::emitEventIfBrowserIsVisible`. */
export function subscribeFromJuce<T>(eventId: string, handler: (payload: T) => void): () => void {
  const backend = window.__JUCE__?.backend;
  if (!backend) {
    return () => {};
  }
  const token = backend.addEventListener(eventId, (payload) => {
    handler(payload as T);
  });
  return () => {
    try {
      backend.removeEventListener?.(token);
    } catch {
      // Ignore cleanup errors on host unload
    }
  };
}

/** Ordered lookup tables matching JUCE APVTS choice parameter indices 1:1. */
export const ENGINE_IDS: SequencerId[] = SEQUENCER_LIST.map((s) => s.id);
export const DURATION_KEYS: DurationKey[] = DURATION_OPTIONS.map((d) => d.key);
export const SCALE_IDS: ScaleId[] = SCALES.map((s) => s.id);
export const LOGIC_MODES: LogicGateMode[] = ['OFF', 'AND', 'OR', 'XOR'];
export const GATE_TYPES: GateTriggerType[] = ['Single', 'Multiple', 'Hold'];
export const VOICING_MODES: VoicingMode[] = ['polyphonic', 'monophonic'];
export const LOOP_BAR_VALUES: (1 | 2 | 4 | 8)[] = [1, 2, 4, 8];
export const RATCHET_VALUES: (1 | 2 | 3 | 4)[] = [1, 2, 3, 4];
export const CHORD_BAR_VALUES: ChordGridBars[] = [8, 16, 32];
export const CHORD_MATCH_MODES: ChordMatchMode[] = ['scale', 'chord-tones'];
export const WALL_ORDERS: WallOrder[] = ['asc', 'desc', 'center'];

/** Maps React wall IDs to C++ `SequencerEngineBank` wall indices (0=Top, 1=Right, 2=Bottom, 3=Left). */
export const WALL_INDEX_BY_ID: Record<WallId, number> = {
  top: 0,
  right: 1,
  bottom: 2,
  left: 3,
};

/** Maps right-drag rangeable parameter keys to C++ `RangeParamSlot` indices (0..12). */
export const RANGE_SLOT_BY_KEY: Record<RangeableParamKey, number> = {
  bpm: 0,
  speedMult: 1,
  noteCount: 2,
  baseOctave: 3,
  octaveRange: 4,
  gravity: 5,
  friction: 6,
  chaos: 7,
  gateLengthPct: 8,
  velocityBase: 9,
  velocityVariety: 10,
  ratchetProb: 11,
  glideAmount: 12,
};

export const RANGE_KEY_BY_SLOT: RangeableParamKey[] = [
  'bpm',
  'speedMult',
  'noteCount',
  'baseOctave',
  'octaveRange',
  'gravity',
  'friction',
  'chaos',
  'gateLengthPct',
  'velocityBase',
  'velocityVariety',
  'ratchetProb',
  'glideAmount',
];

/** Converts a 16-element boolean key mask to a 16-bit unsigned bitmask for C++. */
export function wallKeysToMask(keys: boolean[]): number {
  let mask = 0;
  const len = Math.min(16, keys.length);
  for (let i = 0; i < len; i++) {
    if (keys[i]) mask |= 1 << i;
  }
  return mask;
}

/** Converts a 16-bit unsigned bitmask from C++ into a 16-element boolean array. */
export function maskToWallKeys(mask: number): boolean[] {
  const out = new Array<boolean>(16);
  for (let i = 0; i < 16; i++) {
    out[i] = ((mask >>> i) & 1) !== 0;
  }
  return out;
}

/** Payload sent by C++ via `emitEventIfBrowserIsVisible("stateSync", ...)`. */
export interface JuceStateSyncPayload {
  sequencerEngine: number;
  syncToDaw: boolean;
  tempoBpm: number;
  speedMult: number;
  durationDiv: number;
  noteCount: number;
  rootNote: number;
  scaleType: number;
  baseOctave: number;
  octaveRange: number;
  physicsGravity: number;
  physicsFriction: number;
  physicsChaos: number;
  gateLengthPct: number;
  velocityBase: number;
  velocityVariety: number;
  accentMode: boolean;
  ratchetCount: number;
  ratchetProb: number;
  glideAmount: number;
  mutationRate: number;
  loopFreeze: boolean;
  loopBars: number;
  logicMode: number;
  gateType: number;
  voicingMode: number;
  chordFollowOn: boolean;
  chordGridBars: number;
  chordMatchMode: number;
  showTooltips: boolean;
  walls: {
    enabled: boolean;
    octaveOffset: number;
    orderMode: number;
    keyMask: number;
  }[];
  paramRanges: {
    slot: number;
    active: boolean;
    endValue: number;
  }[];
  chords: {
    name: string;
    startBar: number;
    lengthBars: number;
  }[];
}

/** Applies a full C++ APVTS + ChordTrack state snapshot onto React `SeqLensParams`. */
export function applyJuceStateSync(
  prev: SeqLensParams,
  data: JuceStateSyncPayload
): { params: SeqLensParams; showTooltips: boolean } {
  const clampIdx = <T,>(arr: T[], idx: number, fallback: T): T =>
    arr[Math.max(0, Math.min(arr.length - 1, Math.round(idx)))] ?? fallback;

  const wallOrder = (idx: number): WallOrder => clampIdx(WALL_ORDERS, idx, 'asc');
  const getWall = (wIdx: number, fallback: SeqLensParams['wallKeyboards']['top']) => {
    const w = data.walls?.[wIdx];
    if (!w) return fallback;
    return {
      enabled: Boolean(w.enabled),
      octaveOffset: Math.max(-2, Math.min(2, Math.round(w.octaveOffset))),
      order: wallOrder(w.orderMode),
      activeKeys: maskToWallKeys(w.keyMask ?? 0xffff),
    };
  };

  const nextRanges: Partial<Record<RangeableParamKey, number>> = {};
  if (Array.isArray(data.paramRanges)) {
    for (const r of data.paramRanges) {
      const key = RANGE_KEY_BY_SLOT[r.slot];
      if (key && r.active && Number.isFinite(r.endValue)) {
        nextRanges[key] = r.endValue;
      }
    }
  }

  const nextChords: ChordBlock[] = Array.isArray(data.chords)
    ? data.chords.map((c, i) => ({
        id: `juce-ch-${i}-${c.startBar}`,
        name: String(c.name ?? ''),
        startBar: Math.max(0, Math.round(c.startBar ?? 0)),
        lengthBars: Math.max(1, Math.round(c.lengthBars ?? 1)),
      }))
    : prev.chords;

  const nextParams: SeqLensParams = {
    ...prev,
    engine: clampIdx(ENGINE_IDS, data.sequencerEngine, DEFAULT_PARAMS.engine),
    syncToDaw: Boolean(data.syncToDaw),
    bpm: Number.isFinite(data.tempoBpm) ? data.tempoBpm : prev.bpm,
    speedMult: Number.isFinite(data.speedMult) ? data.speedMult : prev.speedMult,
    duration: clampIdx(DURATION_KEYS, data.durationDiv, DEFAULT_PARAMS.duration),
    noteCount: Number.isFinite(data.noteCount) ? Math.round(data.noteCount) : prev.noteCount,
    rootNote: Math.max(0, Math.min(11, Math.round(data.rootNote ?? prev.rootNote))),
    scale: clampIdx(SCALE_IDS, data.scaleType, DEFAULT_PARAMS.scale),
    baseOctave: Number.isFinite(data.baseOctave) ? Math.round(data.baseOctave) : prev.baseOctave,
    octaveRange: Number.isFinite(data.octaveRange) ? Math.round(data.octaveRange) : prev.octaveRange,
    gravity: Number.isFinite(data.physicsGravity) ? data.physicsGravity : prev.gravity,
    friction: Number.isFinite(data.physicsFriction) ? data.physicsFriction : prev.friction,
    chaos: Number.isFinite(data.physicsChaos) ? data.physicsChaos : prev.chaos,
    gateLengthPct: Number.isFinite(data.gateLengthPct) ? data.gateLengthPct : prev.gateLengthPct,
    velocityBase: Number.isFinite(data.velocityBase) ? Math.round(data.velocityBase) : prev.velocityBase,
    velocityVariety: Number.isFinite(data.velocityVariety) ? data.velocityVariety : prev.velocityVariety,
    accentMode: Boolean(data.accentMode),
    ratchetCount: clampIdx(RATCHET_VALUES, data.ratchetCount, 1),
    ratchetProb: Number.isFinite(data.ratchetProb) ? data.ratchetProb : prev.ratchetProb,
    glideAmount: Number.isFinite(data.glideAmount) ? data.glideAmount : prev.glideAmount,
    mutationRate: Number.isFinite(data.mutationRate) ? data.mutationRate : prev.mutationRate,
    loopFrozen: Boolean(data.loopFreeze),
    loopBars: clampIdx(LOOP_BAR_VALUES, data.loopBars, 2),
    logicMode: clampIdx(LOGIC_MODES, data.logicMode, 'OFF'),
    gateType: clampIdx(GATE_TYPES, data.gateType, 'Multiple'),
    voicingMode: clampIdx(VOICING_MODES, data.voicingMode, 'polyphonic'),
    chordFollowEnabled: Boolean(data.chordFollowOn),
    chordGridBars: clampIdx(CHORD_BAR_VALUES, data.chordGridBars, 8),
    chordMatchMode: clampIdx(CHORD_MATCH_MODES, data.chordMatchMode, 'scale'),
    paramRanges: nextRanges,
    chords: nextChords,
    wallKeyboards: {
      top: getWall(0, prev.wallKeyboards.top),
      right: getWall(1, prev.wallKeyboards.right),
      bottom: getWall(2, prev.wallKeyboards.bottom),
      left: getWall(3, prev.wallKeyboards.left),
    },
  };

  return {
    params: nextParams,
    showTooltips: data.showTooltips !== undefined ? Boolean(data.showTooltips) : true,
  };
}

/** Sends a single top-level React parameter update to the matching JUCE APVTS parameter ID. */
export function sendParamUpdateToJuce<K extends keyof SeqLensParams>(
  key: K,
  value: SeqLensParams[K]
): void {
  switch (key) {
    case 'engine':
      emitToJuce('setParam', { id: 'sequencerEngine', value: Math.max(0, ENGINE_IDS.indexOf(value as SequencerId)) });
      return;
    case 'syncToDaw':
      emitToJuce('setParam', { id: 'syncToDaw', value: Boolean(value) ? 1 : 0 });
      return;
    case 'bpm':
      emitToJuce('setParam', { id: 'tempoBpm', value: Number(value) });
      return;
    case 'speedMult':
      emitToJuce('setParam', { id: 'speedMult', value: Number(value) });
      return;
    case 'duration':
      emitToJuce('setParam', { id: 'durationDiv', value: Math.max(0, DURATION_KEYS.indexOf(value as DurationKey)) });
      return;
    case 'noteCount':
      emitToJuce('setParam', { id: 'noteCount', value: Number(value) });
      return;
    case 'rootNote':
      emitToJuce('setParam', { id: 'rootNote', value: Number(value) });
      return;
    case 'scale':
      emitToJuce('setParam', { id: 'scaleType', value: Math.max(0, SCALE_IDS.indexOf(value as ScaleId)) });
      return;
    case 'baseOctave':
      emitToJuce('setParam', { id: 'baseOctave', value: Number(value) });
      return;
    case 'octaveRange':
      emitToJuce('setParam', { id: 'octaveRange', value: Number(value) });
      return;
    case 'gravity':
      emitToJuce('setParam', { id: 'physicsGravity', value: Number(value) });
      return;
    case 'friction':
      emitToJuce('setParam', { id: 'physicsFriction', value: Number(value) });
      return;
    case 'chaos':
      emitToJuce('setParam', { id: 'physicsChaos', value: Number(value) });
      return;
    case 'gateLengthPct':
      emitToJuce('setParam', { id: 'gateLengthPct', value: Number(value) });
      return;
    case 'velocityBase':
      emitToJuce('setParam', { id: 'velocityBase', value: Number(value) });
      return;
    case 'velocityVariety':
      emitToJuce('setParam', { id: 'velocityVariety', value: Number(value) });
      return;
    case 'accentMode':
      emitToJuce('setParam', { id: 'accentMode', value: Boolean(value) ? 1 : 0 });
      return;
    case 'ratchetCount':
      emitToJuce('setParam', { id: 'ratchetCount', value: Math.max(0, RATCHET_VALUES.indexOf(value as 1 | 2 | 3 | 4)) });
      return;
    case 'ratchetProb':
      emitToJuce('setParam', { id: 'ratchetProb', value: Number(value) });
      return;
    case 'glideAmount':
      emitToJuce('setParam', { id: 'glideAmount', value: Number(value) });
      return;
    case 'mutationRate':
      emitToJuce('setParam', { id: 'mutationRate', value: Number(value) });
      return;
    case 'loopFrozen':
      emitToJuce('setParam', { id: 'loopFreeze', value: Boolean(value) ? 1 : 0 });
      return;
    case 'loopBars':
      emitToJuce('setParam', { id: 'loopBars', value: Math.max(0, LOOP_BAR_VALUES.indexOf(value as 1 | 2 | 4 | 8)) });
      return;
    case 'logicMode':
      emitToJuce('setParam', { id: 'logicMode', value: Math.max(0, LOGIC_MODES.indexOf(value as LogicGateMode)) });
      return;
    case 'gateType':
      emitToJuce('setParam', { id: 'gateType', value: Math.max(0, GATE_TYPES.indexOf(value as GateTriggerType)) });
      return;
    case 'voicingMode':
      emitToJuce('setParam', { id: 'voicingMode', value: Math.max(0, VOICING_MODES.indexOf(value as VoicingMode)) });
      return;
    case 'chordFollowEnabled':
      emitToJuce('setParam', { id: 'chordFollowOn', value: Boolean(value) ? 1 : 0 });
      return;
    case 'chordGridBars':
      emitToJuce('setParam', { id: 'chordGridBars', value: Math.max(0, CHORD_BAR_VALUES.indexOf(value as ChordGridBars)) });
      return;
    case 'chordMatchMode':
      emitToJuce('setParam', { id: 'chordMatchMode', value: Math.max(0, CHORD_MATCH_MODES.indexOf(value as ChordMatchMode)) });
      return;
    case 'paramRanges':
      if (Object.keys(value as Record<string, unknown>).length === 0) {
        emitToJuce('clearAllRanges', {});
      }
      return;
    default:
      return;
  }
}

/** Sends a single Ricochet Chamber wall field update to JUCE APVTS or engine wall key mask. */
export function sendWallPatchToJuce(
  wall: WallId,
  patch: { enabled?: boolean; octaveOffset?: number; order?: WallOrder; activeKeys?: boolean[] }
): void {
  const prefix =
    wall === 'top' ? 'wallTop' : wall === 'right' ? 'wallRight' : wall === 'bottom' ? 'wallBottom' : 'wallLeft';

  if (patch.enabled !== undefined) {
    emitToJuce('setParam', { id: `${prefix}On`, value: patch.enabled ? 1 : 0 });
  }
  if (patch.octaveOffset !== undefined) {
    emitToJuce('setParam', { id: `${prefix}Oct`, value: patch.octaveOffset });
  }
  if (patch.order !== undefined) {
    emitToJuce('setParam', { id: `${prefix}Order`, value: Math.max(0, WALL_ORDERS.indexOf(patch.order)) });
  }
  if (patch.activeKeys !== undefined) {
    emitToJuce('setWallKeyMask', {
      wallIndex: WALL_INDEX_BY_ID[wall],
      mask: wallKeysToMask(patch.activeKeys),
    });
  }
}

/** Sends the full chord progression track to C++ `ChordTrackBuffer`. */
export function sendChordsToJuce(
  chords: ChordBlock[],
  totalBars: ChordGridBars,
  enabled: boolean,
  matchMode: ChordMatchMode
): void {
  emitToJuce('setChords', {
    totalBars,
    enabled,
    chordTonesOnly: matchMode === 'chord-tones',
    chords: chords.map((c) => ({
      name: c.name,
      startBar: c.startBar,
      lengthBars: c.lengthBars,
    })),
  });
}

/** Telemetry frame pushed ~30 Hz from C++ `SEQLensAudioProcessorEditor::timerCallback()`. */
export interface JuceTelemetryPayload {
  isPlaying: boolean;
  simTimeSec: number;
  beatPosition: number;
  vuLevel: number;
  loopFrozen: boolean;
  loopCaptured: number;
  loopProgress: number;
  gatePct: number;
  visual: {
    engineIndex: number;
    phase: number;
    lissajousPhaseB: number;
    secondaryPhase: number;
    shiftRegisterBits: number;
    regFlipFlash: number;
    activeIndex: number;
    particles: { x: number; y: number; vx: number; vy: number; energy: number; radius: number; state: number }[];
    cellValues: number[];
    cellFlash: number[];
    waveHeight: number[];
    pendulumAngle1: number;
    pendulumAngle2: number;
    attractorX: number[];
    attractorY: number[];
    railPos: number[];
    railFlash: number[];
    gearAngles: number[];
    gearPulses: number[];
    gearFlash: number[];
    markovNode: number;
    markovTarget: number;
    markovLerp: number;
    wallKeyFlash?: number[][];
    lastBitA: boolean;
    lastBitB: boolean;
    lastLogicOut: boolean;
  };
  newNotes?: {
    midiNote: number;
    velocity: number;
    durationSec: number;
    ratchets: number;
    glide: boolean;
    accent: boolean;
    fromLoop: boolean;
  }[];
  upcoming?: {
    midiNote: number;
    velocity: number;
    offsetSec: number;
    durationSec: number;
    ratchets: number;
    glide: boolean;
    accent: boolean;
    fromLoop: boolean;
  }[];
}

/**
 * Stateful adapter converting C++ JUCE telemetry packets into the exact
 * `PhysicsStateSnapshot` + `MidiNoteEvent` arrays expected by `MidiLensCanvas`.
 * Maintains smooth phosphor trails and 60fps clock interpolation between telemetry frames.
 */
export class JuceTelemetryStore {
  private nextEventId = 1;
  private lastRecvMs = 0;
  private baseSimTimeSec = 0;
  private isPlaying = false;
  private lastEngineIdx = -1;

  private vecTrail: TrailPoint[] = [];
  private pendulumTrail: TrailPoint[] = [];
  private dropTrails: TrailPoint[][] = Array.from({ length: 12 }, () => []);
  private boidTrails: TrailPoint[][] = Array.from({ length: 12 }, () => []);
  private ricochetTrails: TrailPoint[][] = Array.from({ length: 4 }, () => []);
  private lissajousNodes: { x: number; y: number }[] = Array.from({ length: 72 }, () => ({ x: 0.5, y: 0.5 }));

  private upcomingEvents: MidiNoteEvent[] = [];
  private snapshot: PhysicsStateSnapshot;

  constructor() {
    this.snapshot = {
      vecX: 0.5,
      vecY: 0.5,
      vecVx: 0,
      vecVy: 0,
      vecTrail: this.vecTrail,
      gridPitch: new Array(16).fill(0.5),
      gridFlash: new Array(16).fill(0),
      dropBalls: [],
      dropBinsFlash: new Array(16).fill(0),
      shiftReg: 0xace1,
      flywheelAngle: 0,
      flywheelOmega: 0,
      regFlipFlash: 0,
      theta1: 1.65,
      theta2: 2.15,
      omega1: 0,
      omega2: 0,
      pendulumTrail: this.pendulumTrail,
      attractors: [
        { x: 0.22, y: 0.28, flash: 0 },
        { x: 0.5, y: 0.2, flash: 0 },
        { x: 0.78, y: 0.3, flash: 0 },
        { x: 0.32, y: 0.74, flash: 0 },
        { x: 0.68, y: 0.72, flash: 0 },
        { x: 0.5, y: 0.5, flash: 0 },
      ],
      boids: [],
      railPos: [0.1, 0.35, 0.6, 0.85],
      railVel: [0.5, -0.5, 0.5, -0.5],
      railFlash: [0, 0, 0, 0],
      waveHeight: new Array(16).fill(0),
      waveVel: new Array(16).fill(0),
      lissajousPhaseA: 0,
      lissajousPhaseB: 1.2,
      lissajousNodes: this.lissajousNodes,
      gearAngles: [0, 0, 0],
      gearPulses: [5, 7, 11],
      gearFlash: [0, 0, 0],
      markovNode: 0,
      markovTarget: 2,
      markovLerp: 0,
      markovWeights: new Array(8).fill(0.5),
      ricochetBalls: [],
      ricochetWallFlash: {
        top: new Array(16).fill(0),
        right: new Array(16).fill(0),
        bottom: new Array(16).fill(0),
        left: new Array(16).fill(0),
      },
      sparks: [],
      bitA: false,
      bitB: false,
      logicOut: false,
      loopProgress01: 0,
      capturedCount: 0,
      beatPosition: 0,
      simTimeSec: 0,
    };
  }

  /** Pushes a new trail coordinate while resetting long jump segments (e.g. respawned Galton spheres). */
  private pushTrail(trail: TrailPoint[], x: number, y: number, maxLen: number): void {
    const prev = trail[trail.length - 1];
    if (prev && Math.hypot(x - prev.x, y - prev.y) > 0.35) {
      trail.length = 0;
    }
    for (let i = 0; i < trail.length; i++) {
      trail[i].alpha = Math.max(0, trail[i].alpha - 1 / maxLen);
    }
    trail.push({ x, y, alpha: 1 });
    if (trail.length > maxLen) {
      trail.splice(0, trail.length - maxLen);
    }
  }

  /** Ingests a C++ telemetry frame and returns any newly emitted MIDI events for the rolling past lens. */
  ingest(t: JuceTelemetryPayload): MidiNoteEvent[] {
    const nowMs = performance.now();
    this.lastRecvMs = nowMs;
    this.baseSimTimeSec = t.simTimeSec;
    this.isPlaying = Boolean(t.isPlaying);

    const v = t.visual;
    if (v.engineIndex !== this.lastEngineIdx) {
      this.lastEngineIdx = v.engineIndex;
      this.vecTrail.length = 0;
      this.pendulumTrail.length = 0;
      for (const tr of this.dropTrails) tr.length = 0;
      for (const tr of this.boidTrails) tr.length = 0;
      for (const tr of this.ricochetTrails) tr.length = 0;
    }

    const s = this.snapshot;
    s.simTimeSec = t.simTimeSec;
    s.beatPosition = t.beatPosition;
    s.loopProgress01 = t.loopProgress;
    s.capturedCount = t.loopCaptured;
    s.bitA = Boolean(v.lastBitA);
    s.bitB = Boolean(v.lastBitB);
    s.logicOut = Boolean(v.lastLogicOut);

    if (Array.isArray(v.cellValues) && v.cellValues.length === 16) s.gridPitch = v.cellValues;
    if (Array.isArray(v.cellFlash) && v.cellFlash.length === 16) {
      s.gridFlash = v.cellFlash;
      s.dropBinsFlash = v.cellFlash;
    }
    if (Array.isArray(v.waveHeight) && v.waveHeight.length === 16) s.waveHeight = v.waveHeight;

    s.shiftReg = v.shiftRegisterBits ?? s.shiftReg;
    s.flywheelAngle = v.secondaryPhase ?? s.flywheelAngle;
    s.regFlipFlash = v.regFlipFlash ?? 0;

    s.theta1 = v.pendulumAngle1 ?? s.theta1;
    s.theta2 = v.pendulumAngle2 ?? s.theta2;

    if (Array.isArray(v.attractorX) && Array.isArray(v.attractorY)) {
      for (let i = 0; i < 6 && i < v.attractorX.length; i++) {
        s.attractors[i].x = v.attractorX[i];
        s.attractors[i].y = v.attractorY[i];
        s.attractors[i].flash = v.cellFlash?.[i] ?? 0;
      }
    }

    if (Array.isArray(v.railPos) && v.railPos.length === 4) s.railPos = v.railPos;
    if (Array.isArray(v.railFlash) && v.railFlash.length === 4) s.railFlash = v.railFlash;

    if (Array.isArray(v.gearAngles) && v.gearAngles.length === 3) s.gearAngles = v.gearAngles;
    if (Array.isArray(v.gearPulses) && v.gearPulses.length === 3) s.gearPulses = v.gearPulses;
    if (Array.isArray(v.gearFlash) && v.gearFlash.length === 3) s.gearFlash = v.gearFlash;

    s.markovNode = v.markovNode ?? 0;
    s.markovTarget = v.markovTarget ?? 0;
    s.markovLerp = v.markovLerp ?? 0;

    s.lissajousPhaseA = v.phase ?? 0;
    s.lissajousPhaseB = v.lissajousPhaseB ?? 1.2;

    const pts = Array.isArray(v.particles) ? v.particles : [];
    if (v.engineIndex === 0 && pts.length > 0) {
      s.vecX = pts[0].x;
      s.vecY = pts[0].y;
      s.vecVx = pts[0].vx;
      s.vecVy = pts[0].vy;
      if (this.isPlaying) this.pushTrail(this.vecTrail, s.vecX, s.vecY, 22);
    } else if (v.engineIndex === 1) {
      const balls: ParticleBody[] = [];
      for (let i = 0; i < pts.length && i < this.dropTrails.length; i++) {
        const p = pts[i];
        if (this.isPlaying) this.pushTrail(this.dropTrails[i], p.x, p.y, 10);
        balls.push({ x: p.x, y: p.y, vx: p.vx, vy: p.vy, energy: p.energy, radius: p.radius, trail: this.dropTrails[i] });
      }
      s.dropBalls = balls;
    } else if (v.engineIndex === 3) {
      const x1 = 0.5 + 0.21 * Math.sin(s.theta1);
      const y1 = 0.34 + 0.21 * Math.cos(s.theta1);
      const x2 = x1 + 0.21 * Math.sin(s.theta2);
      const y2 = y1 + 0.21 * Math.cos(s.theta2);
      if (this.isPlaying) this.pushTrail(this.pendulumTrail, x2, y2, 28);
    } else if (v.engineIndex === 4) {
      const boids: ParticleBody[] = [];
      for (let i = 0; i < pts.length && i < this.boidTrails.length; i++) {
        const p = pts[i];
        if (this.isPlaying) this.pushTrail(this.boidTrails[i], p.x, p.y, 12);
        boids.push({ x: p.x, y: p.y, vx: p.vx, vy: p.vy, energy: p.energy, radius: p.radius, trail: this.boidTrails[i] });
      }
      s.boids = boids;
    } else if (v.engineIndex === 7) {
      const n = this.lissajousNodes.length;
      for (let i = 0; i < n; i++) {
        const u = (i / (n - 1)) * Math.PI * 2;
        this.lissajousNodes[i].x = 0.5 + 0.36 * Math.sin(u * 2.0 + s.lissajousPhaseA);
        this.lissajousNodes[i].y = 0.5 + 0.34 * Math.sin(u * 3.0 + s.lissajousPhaseB);
      }
    } else if (v.engineIndex === 10) {
      const rBalls: ParticleBody[] = [];
      for (let i = 0; i < pts.length && i < this.ricochetTrails.length; i++) {
        const p = pts[i];
        if (this.isPlaying) this.pushTrail(this.ricochetTrails[i], p.x, p.y, 12);
        rBalls.push({ x: p.x, y: p.y, vx: p.vx, vy: p.vy, energy: p.energy, radius: p.radius, trail: this.ricochetTrails[i] });
      }
      s.ricochetBalls = rBalls;
      if (Array.isArray(v.wallKeyFlash) && v.wallKeyFlash.length === 4) {
        s.ricochetWallFlash = {
          top: v.wallKeyFlash[0] ?? s.ricochetWallFlash.top,
          right: v.wallKeyFlash[1] ?? s.ricochetWallFlash.right,
          bottom: v.wallKeyFlash[2] ?? s.ricochetWallFlash.bottom,
          left: v.wallKeyFlash[3] ?? s.ricochetWallFlash.left,
        };
      }
    }

    const upcoming: MidiNoteEvent[] = [];
    if (Array.isArray(t.upcoming)) {
      for (let i = 0; i < t.upcoming.length; i++) {
        const u = t.upcoming[i];
        upcoming.push({
          id: -(i + 1),
          timestampMs: nowMs + u.offsetSec * 1000,
          simTimeSec: t.simTimeSec + u.offsetSec,
          beatPosition: t.beatPosition,
          midiNote: u.midiNote,
          noteName: midiToNoteName(u.midiNote),
          velocity: u.velocity,
          durationSec: Math.max(0.02, u.durationSec),
          gatePct: 100,
          ratchets: u.ratchets,
          glide: Boolean(u.glide),
          accent: Boolean(u.accent),
          fromLoop: Boolean(u.fromLoop),
          isUpcoming: true,
        });
      }
    }
    this.upcomingEvents = upcoming;

    const emitted: MidiNoteEvent[] = [];
    if (Array.isArray(t.newNotes)) {
      for (const n of t.newNotes) {
        emitted.push({
          id: this.nextEventId++,
          timestampMs: nowMs,
          simTimeSec: t.simTimeSec,
          beatPosition: t.beatPosition,
          midiNote: n.midiNote,
          noteName: midiToNoteName(n.midiNote),
          velocity: n.velocity,
          durationSec: Math.max(0.02, n.durationSec),
          gatePct: 100,
          ratchets: n.ratchets,
          glide: Boolean(n.glide),
          accent: Boolean(n.accent),
          fromLoop: Boolean(n.fromLoop),
        });
      }
    }
    return emitted;
  }

  /** Returns the latest physics snapshot with 60fps interpolated `simTimeSec` for silky scrolling. */
  getInterpolatedSnapshot(): PhysicsStateSnapshot {
    if (this.isPlaying && this.lastRecvMs > 0) {
      const elapsedSec = Math.min(0.08, (performance.now() - this.lastRecvMs) / 1000);
      this.snapshot.simTimeSec = this.baseSimTimeSec + elapsedSec;
    }
    return this.snapshot;
  }

  /** Returns the latest C++-computed upcoming lookahead events. */
  getUpcomingEvents(): MidiNoteEvent[] {
    return this.upcomingEvents;
  }
}
