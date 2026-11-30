export type SequencerId =
  | 'rene-cartesian'
  | 'marbles-gravity'
  | 'turing-orbit'
  | 'rozeta-pendulum'
  | 'wotja-drift'
  | 'sq64-kinetic'
  | 'play-chance-grid'
  | 'hapax-vector'
  | 't1-euclidean'
  | 'stochas-markov'
  | 'ricochet-chamber';

export type WallId = 'top' | 'right' | 'bottom' | 'left';
export type WallOrder = 'asc' | 'desc' | 'center';

export interface WallKeyboardConfig {
  enabled: boolean;
  octaveOffset: number; // -2..+2 relative to Base Octave
  order: WallOrder;
  activeKeys: boolean[]; // 16-key bitmask (first noteCount keys are active along the wall)
}

export type ChordGridBars = 8 | 16 | 32;
export type ChordMatchMode = 'scale' | 'chord-tones';

export interface ChordBlock {
  id: string;
  name: string;
  startBar: number;
  lengthBars: number;
}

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

export type LogicGateMode = 'OFF' | 'AND' | 'OR' | 'XOR';
export type GateTriggerType = 'Single' | 'Multiple' | 'Hold';
export type VoicingMode = 'polyphonic' | 'monophonic';
export type SynthVoiceMode = 'analog-poly' | 'acid-mono' | 'tape-keys';

export interface SequencerMeta {
  id: SequencerId;
  name: string;
  physicsModel: string;
  disabledControls: ('gravity' | 'friction' | 'chaos')[];
}

export const SEQUENCER_LIST: SequencerMeta[] = [
  {
    id: 'rene-cartesian',
    name: 'Vector Plane',
    physicsModel: '2D Magnetic Spring-Plane & Orbital Momentum',
    disabledControls: [],
  },
  {
    id: 'marbles-gravity',
    name: 'Galton Drop',
    physicsModel: 'Pinboard Gravity Ballistics & Memory Bins',
    disabledControls: [],
  },
  {
    id: 'turing-orbit',
    name: 'Flywheel Register',
    physicsModel: '16-Bit Magnetic Shift Rotor & Bit-Flip Sparks',
    disabledControls: ['gravity'],
  },
  {
    id: 'rozeta-pendulum',
    name: 'Double Pendulum',
    physicsModel: 'Coupled Lagrangian Two-Arm Pendulum',
    disabledControls: ['chaos'],
  },
  {
    id: 'wotja-drift',
    name: 'Gravity Flock',
    physicsModel: 'Harmonic Attractor Wells & Orbital Drift',
    disabledControls: [],
  },
  {
    id: 'sq64-kinetic',
    name: 'Ballistic Rails',
    physicsModel: '4-Lane Kinetic Runners & Elastic Bumpers',
    disabledControls: ['friction', 'chaos'],
  },
  {
    id: 'play-chance-grid',
    name: 'Ripple Tank',
    physicsModel: '2D Coupled Elastic Wave-Propagation Grid',
    disabledControls: [],
  },
  {
    id: 'hapax-vector',
    name: 'Lissajous Loom',
    physicsModel: 'Dual Harmonic Phase-Tension Vector Ribbons',
    disabledControls: ['friction'],
  },
  {
    id: 't1-euclidean',
    name: 'Planetary Gears',
    physicsModel: 'Concentric Rotating Euclidean Striker Rings',
    disabledControls: ['gravity', 'friction', 'chaos'],
  },
  {
    id: 'stochas-markov',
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

export interface SeqLensParams {
  engine: SequencerId;
  syncToDaw: boolean;
  bpm: number;
  speedMult: number;
  duration: DurationKey;
  noteCount: number;
  rootNote: number; // 0 = C .. 11 = B
  scale: ScaleId;
  baseOctave: number; // 1..6
  octaveRange: number; // 1..5

  // Physics Dynamics
  gravity: number; // 0..1
  friction: number; // 0..1
  chaos: number; // 0..1

  // Articulation & Expression
  gateLengthPct: number; // 5..150 (>100 = legato overlap)
  velocityBase: number; // 1..127
  velocityVariety: number; // 0..1
  accentMode: boolean;
  ratchetCount: 1 | 2 | 3 | 4;
  ratchetProb: number; // 0..1
  glideAmount: number; // 0..1

  // Optional right-click range endpoints per rotary control
  paramRanges: Partial<Record<RangeableParamKey, number>>;

  // Evolution & Loop Capture
  mutationRate: number; // 0..1
  loopFrozen: boolean;
  loopBars: 1 | 2 | 4 | 8;
  logicMode: LogicGateMode;
  gateType: GateTriggerType;
  voicingMode: VoicingMode;

  // 4-Wall Customizable Keyboard state for Ricochet Chamber
  wallKeyboards: Record<WallId, WallKeyboardConfig>;

  // Chord Follow Progression Grid
  chordFollowEnabled: boolean;
  chordGridBars: ChordGridBars;
  chordMatchMode: ChordMatchMode;
  chords: ChordBlock[];

  // Audio Monitor
  voiceMode: SynthVoiceMode;
  masterVolume: number; // 0..1
}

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

export const DEFAULT_PARAMS: SeqLensParams = {
  engine: 'rene-cartesian',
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

export interface MidiNoteEvent {
  id: number;
  timestampMs: number;
  simTimeSec: number;
  beatPosition: number;
  midiNote: number;
  noteName: string;
  velocity: number;
  durationSec: number;
  gatePct: number;
  ratchets: number;
  glide: boolean;
  accent: boolean;
  fromLoop: boolean;
  isUpcoming?: boolean;
}

export interface CapturedLoopEvent {
  beatOffset: number;
  midiNote: number;
  velocity: number;
  durationBeats: number;
  gatePct: number;
  ratchets: number;
  glide: boolean;
  accent: boolean;
}
