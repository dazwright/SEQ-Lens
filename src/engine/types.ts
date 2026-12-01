/**
 * Core domain types, parameter schemas, and default presets for the SEQ Lens
 * generative physics MIDI sequencer.
 */

/** Unique identifier for each of the 11 physics-driven sequencer engines. */
export type SequencerId =
  | 'vector-plane'
  | 'galton-drop'
  | 'flywheel-register'
  | 'double-pendulum'
  | 'gravity-flock'
  | 'ballistic-rails'
  | 'ripple-tank'
  | 'lissajous-loom'
  | 'planetary-gears'
  | 'markov-web'
  | 'ricochet-chamber';

/** Cardinal wall identifiers for the Ricochet Chamber 4-wall perimeter keyboard. */
export type WallId = 'top' | 'right' | 'bottom' | 'left';

/** Pitch layout ordering along a Ricochet Chamber perimeter wall. */
export type WallOrder = 'asc' | 'desc' | 'center';

/** Per-wall keyboard configuration used exclusively by the Ricochet Chamber engine. */
export interface WallKeyboardConfig {
  /** Whether ball collisions on this wall emit MIDI notes (balls always rebound). */
  enabled: boolean;
  /** Octave transposition relative to Base Octave (-2..+2). */
  octaveOffset: number;
  /** Scale degree ordering from start to end of the wall. */
  order: WallOrder;
  /** 16-key enable bitmask (the first `noteCount` entries are active on the wall). */
  activeKeys: boolean[];
}

/** Supported bar counts for the looping Chord Progression grid (4/4 time). */
export type ChordGridBars = 8 | 16 | 32;

/**
 * Harmonic quantization mode when Follow Chords is active:
 * - `'scale'`: switches root and scale mode to fit the active chord (e.g. G7 -> G Mixolydian).
 * - `'chord-tones'`: restricts quantized output strictly to the active chord's tones.
 */
export type ChordMatchMode = 'scale' | 'chord-tones';

/** A single resizable chord block placed on the bar-aligned Chord Track Grid. */
export interface ChordBlock {
  /** Unique React/UI identifier for the block. */
  id: string;
  /** User-entered chord symbol (e.g. "Am", "F#m7", "Cmaj7", "Bb", "G7"). */
  name: string;
  /** Zero-based starting bar index within the chord grid. */
  startBar: number;
  /** Bar duration of the chord block (clamped to grid bounds). */
  lengthBars: number;
}

/** Supported musical scale identifiers for pitch quantization. */
export type ScaleId =
  | 'chromatic'
  | 'major'
  | 'natural-minor'
  | 'dorian'
  | 'phrygian'
  | 'lydian'
  | 'mixolydian'
  | 'pentatonic-maj'
  | 'pentatonic-min'
  | 'harmonic-minor'
  | 'whole-tone'
  | 'hirajoshi';

/** Musical step duration divisions from 1/64th retriggers up to 4-bar drones. */
export type DurationKey =
  | '1/64'
  | '1/32'
  | '1/16'
  | '1/16T'
  | '1/8'
  | '1/8T'
  | '1/4'
  | '1/2'
  | '1 Bar'
  | '2 Bars'
  | '4 Bars';

/** Boolean logic gate applied to internal physics trigger streams Bit A & Bit B. */
export type LogicGateMode = 'OFF' | 'AND' | 'OR' | 'XOR';

/** How consecutive active logic gate states emit or sustain notes. */
export type GateTriggerType = 'Single' | 'Multiple' | 'Hold';

/** Polyphonic vs. monophonic voice allocation (monophonic chokes overlapping notes). */
export type VoicingMode = 'polyphonic' | 'monophonic';

/** Built-in Web Audio preview synthesizer voice timbre presets. */
export type SynthVoiceMode = 'analog-poly' | 'acid-mono' | 'tape-keys';

/** Descriptive metadata for a sequencer engine displayed in selectors and tooltips. */
export interface SequencerMeta {
  id: SequencerId;
  name: string;
  physicsModel: string;
  /** Physics dials that have no effect on this engine and should be visually dimmed. */
  disabledControls: ('gravity' | 'friction' | 'chaos')[];
}

/** Ordered catalog of all 11 SEQ Lens physics sequencers (mirrors the JUCE enum order). */
export const SEQUENCER_LIST: SequencerMeta[] = [
  {
    id: 'vector-plane',
    name: 'Vector Plane',
    physicsModel: '2D Magnetic Spring-Plane & Orbital Momentum',
    disabledControls: [],
  },
  {
    id: 'galton-drop',
    name: 'Galton Drop',
    physicsModel: 'Pinboard Gravity Ballistics & Memory Bins',
    disabledControls: [],
  },
  {
    id: 'flywheel-register',
    name: 'Flywheel Register',
    physicsModel: '16-Bit Magnetic Shift Rotor & Bit-Flip Sparks',
    disabledControls: ['gravity'],
  },
  {
    id: 'double-pendulum',
    name: 'Double Pendulum',
    physicsModel: 'Coupled Lagrangian Two-Arm Pendulum',
    disabledControls: ['chaos'],
  },
  {
    id: 'gravity-flock',
    name: 'Gravity Flock',
    physicsModel: 'Harmonic Attractor Wells & Orbital Drift',
    disabledControls: [],
  },
  {
    id: 'ballistic-rails',
    name: 'Ballistic Rails',
    physicsModel: '4-Lane Kinetic Runners & Elastic Bumpers',
    disabledControls: ['friction', 'chaos'],
  },
  {
    id: 'ripple-tank',
    name: 'Ripple Tank',
    physicsModel: '2D Coupled Elastic Wave-Propagation Grid',
    disabledControls: [],
  },
  {
    id: 'lissajous-loom',
    name: 'Lissajous Loom',
    physicsModel: 'Dual Harmonic Phase-Tension Vector Ribbons',
    disabledControls: ['friction'],
  },
  {
    id: 'planetary-gears',
    name: 'Planetary Gears',
    physicsModel: 'Concentric Rotating Euclidean Striker Rings',
    disabledControls: ['gravity', 'friction', 'chaos'],
  },
  {
    id: 'markov-web',
    name: 'Markov Web',
    physicsModel: 'Probabilistic Spring-Filament State Graph',
    disabledControls: ['gravity', 'friction'],
  },
  {
    id: 'ricochet-chamber',
    name: 'Ricochet Chamber',
    physicsModel: '4-Wall Customizable Perimeter Keyboard & Elastic Balls',
    disabledControls: [],
  },
];

/**
 * Returns a map of control keys to human-readable disabled reasons based on
 * the active sequencer engine and DAW tempo-sync state.
 */
export function getDisabledControls(
  engine: SequencerId,
  syncToDaw: boolean
): Record<string, string> {
  const map: Record<string, string> = {};
  if (syncToDaw) {
    map.bpm = 'Locked to DAW host tempo while DAW Sync is ON';
  }
  const meta = SEQUENCER_LIST.find((s) => s.id === engine);
  if (meta) {
    for (const ctrl of meta.disabledControls) {
      map[ctrl] = `Not used by ${meta.name}`;
    }
  }
  return map;
}

/** Musical duration labels mapped to their equivalent length in quarter-note beats. */
export const DURATION_OPTIONS: { key: DurationKey; beats: number }[] = [
  { key: '1/64', beats: 0.0625 },
  { key: '1/32', beats: 0.125 },
  { key: '1/16', beats: 0.25 },
  { key: '1/16T', beats: 1 / 6 },
  { key: '1/8', beats: 0.5 },
  { key: '1/8T', beats: 1 / 3 },
  { key: '1/4', beats: 1.0 },
  { key: '1/2', beats: 2.0 },
  { key: '1 Bar', beats: 4.0 },
  { key: '2 Bars', beats: 8.0 },
  { key: '4 Bars', beats: 16.0 },
];

/** Subset of rotary parameters that support right-click random-range bands. */
export type RangeableParamKey =
  | 'bpm'
  | 'speedMult'
  | 'noteCount'
  | 'baseOctave'
  | 'octaveRange'
  | 'gravity'
  | 'friction'
  | 'chaos'
  | 'gateLengthPct'
  | 'velocityBase'
  | 'velocityVariety'
  | 'ratchetProb'
  | 'glideAmount';

/** Complete runtime parameter state shared between UI controls and the physics sequencer engine. */
export interface SeqLensParams {
  engine: SequencerId;
  syncToDaw: boolean;
  bpm: number;
  speedMult: number;
  duration: DurationKey;
  noteCount: number;
  /** Pitch-class root note: 0 = C through 11 = B. */
  rootNote: number;
  scale: ScaleId;
  /** Lowest octave anchor (1..6). */
  baseOctave: number;
  /** Number of octaves spanned above baseOctave (1..5). */
  octaveRange: number;

  // Physics Dynamics (normalized 0..1)
  gravity: number;
  friction: number;
  chaos: number;

  // Articulation & Expression
  /** Gate hold percentage (5..150; values >100 produce legato overlap). */
  gateLengthPct: number;
  /** Nominal MIDI velocity (1..127). */
  velocityBase: number;
  /** Humanization velocity spread (0..1). */
  velocityVariety: number;
  /** Binary two-level accent mode vs. continuous humanized velocity. */
  accentMode: boolean;
  /** Maximum ratchet burst subdivision per note event (1..4). */
  ratchetCount: 1 | 2 | 3 | 4;
  /** Probability of triggering a ratchet burst on a note (0..1). */
  ratchetProb: number;
  /** Probability and portamento time for MIDI CC65/CC5 glide (0..1). */
  glideAmount: number;

  /** Optional right-click random-range secondary endpoints keyed by parameter name. */
  paramRanges: Partial<Record<RangeableParamKey, number>>;

  // Evolution & Loop Capture
  mutationRate: number;
  loopFrozen: boolean;
  loopBars: 1 | 2 | 4 | 8;
  logicMode: LogicGateMode;
  gateType: GateTriggerType;
  voicingMode: VoicingMode;

  /** 4-wall keyboard configurations used when engine === 'ricochet-chamber'. */
  wallKeyboards: Record<WallId, WallKeyboardConfig>;

  // Chord Follow Progression Grid
  chordFollowEnabled: boolean;
  chordGridBars: ChordGridBars;
  chordMatchMode: ChordMatchMode;
  chords: ChordBlock[];

  // Built-in Web Audio preview monitor
  voiceMode: SynthVoiceMode;
  masterVolume: number;
}

/**
 * Samples a rotary parameter value, returning either its fixed setting or a uniform
 * random value between the primary setting and its optional right-click range endpoint.
 */
export function sampleParamValue(
  params: SeqLensParams,
  key: RangeableParamKey,
  asInteger = false,
  randFn: () => number = Math.random
): number {
  const base = params[key];
  const end = params.paramRanges[key];
  if (end === undefined || Math.abs(end - base) < 1e-4) {
    return asInteger ? Math.round(base) : base;
  }
  const lo = Math.min(base, end);
  const hi = Math.max(base, end);
  if (asInteger) {
    const loInt = Math.round(lo);
    const hiInt = Math.round(hi);
    return loInt + Math.floor(randFn() * (hiInt - loInt + 1));
  }
  return lo + randFn() * (hi - lo);
}

/** Initial power-on faceplate configuration for SEQ Lens. */
export const DEFAULT_PARAMS: SeqLensParams = {
  engine: 'vector-plane',
  syncToDaw: true,
  bpm: 118,
  speedMult: 1.0,
  duration: '1/16',
  noteCount: 8,
  rootNote: 2, // D
  scale: 'dorian',
  baseOctave: 3,
  octaveRange: 2,

  gravity: 0.58,
  friction: 0.2,
  chaos: 0.34,

  gateLengthPct: 78,
  velocityBase: 98,
  velocityVariety: 0.28,
  accentMode: false,
  ratchetCount: 2,
  ratchetProb: 0.22,
  glideAmount: 0.24,

  paramRanges: {},

  mutationRate: 0.18,
  loopFrozen: false,
  loopBars: 2,
  logicMode: 'OFF',
  gateType: 'Multiple',
  voicingMode: 'polyphonic',

  wallKeyboards: {
    top: {
      enabled: true,
      octaveOffset: 1,
      order: 'asc',
      activeKeys: new Array(16).fill(true),
    },
    right: {
      enabled: true,
      octaveOffset: 0,
      order: 'desc',
      activeKeys: new Array(16).fill(true),
    },
    bottom: {
      enabled: true,
      octaveOffset: -1,
      order: 'asc',
      activeKeys: new Array(16).fill(true),
    },
    left: {
      enabled: true,
      octaveOffset: 0,
      order: 'asc',
      activeKeys: new Array(16).fill(true),
    },
  },

  chordFollowEnabled: false,
  chordGridBars: 8,
  chordMatchMode: 'scale',
  chords: [
    { id: 'ch-1', name: 'Dm', startBar: 0, lengthBars: 2 },
    { id: 'ch-2', name: 'Bb', startBar: 2, lengthBars: 2 },
    { id: 'ch-3', name: 'F', startBar: 4, lengthBars: 2 },
    { id: 'ch-4', name: 'C', startBar: 6, lengthBars: 2 },
  ],

  voiceMode: 'analog-poly',
  masterVolume: 0.72,
};

/** A single generated or predicted MIDI note event emitted for playback and visual timeline display. */
export interface MidiNoteEvent {
  id: number;
  /** Wall-clock timestamp (`performance.now()`) when the event was created. */
  timestampMs: number;
  /** Continuous simulation clock timestamp in seconds used to align the scrolling MIDI Lens. */
  simTimeSec: number;
  /** Musical beat position at trigger time. */
  beatPosition: number;
  midiNote: number;
  noteName: string;
  velocity: number;
  durationSec: number;
  gatePct: number;
  ratchets: number;
  glide: boolean;
  accent: boolean;
  /** True when replayed from the frozen Loop Capture buffer rather than live physics. */
  fromLoop: boolean;
  /** True when generated by the deterministic lookahead preview pass. */
  isUpcoming?: boolean;
}

/** A beat-relative MIDI note stored inside the rolling Loop Capture buffer. */
export interface CapturedLoopEvent {
  /** Position in beats relative to the start of the frozen loop window. */
  beatOffset: number;
  midiNote: number;
  velocity: number;
  durationBeats: number;
  gatePct: number;
  ratchets: number;
  glide: boolean;
  accent: boolean;
}
