/**
 * Chord symbol parser, bar-synchronized harmony resolver, and transposable
 * popular chord progression preset library for the Follow Chords feature.
 */
import { ChordBlock, ChordMatchMode, ScaleId } from './types';
import { ROOT_NAMES } from './scales';

/** Result of parsing a user-entered chord symbol into intervals and matching scale metadata. */
export interface ParsedChord {
  valid: boolean;
  displayName: string;
  /** Pitch-class root semitone (0 = C .. 11 = B). */
  rootSemitone: number;
  qualityLabel: string;
  /** Chord-tone pitch classes relative to root (e.g. [0, 3, 7] for minor triad). */
  chordIntervals: number[];
  /** Harmonically aligned scale intervals relative to root for Follow Key mode. */
  scaleIntervals: number[];
  suggestedScaleId: ScaleId;
}

/** Maps natural note letters to their semitone offset above C. */
const NOTE_LETTER_TO_SEMI: Record<string, number> = {
  C: 0,
  D: 2,
  E: 4,
  F: 5,
  G: 7,
  A: 9,
  B: 11,
};

interface QualityDef {
  label: string;
  chordIntervals: number[];
  scaleIntervals: number[];
  scaleId: ScaleId;
}

/** Lookup dictionary mapping normalized chord suffixes to chord tones and compatible scales. */
const QUALITY_MAP: Record<string, QualityDef> = {
  '': {
    label: 'Major',
    chordIntervals: [0, 4, 7],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 11],
    scaleId: 'major',
  },
  maj: {
    label: 'Major',
    chordIntervals: [0, 4, 7],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 11],
    scaleId: 'major',
  },
  m: {
    label: 'Minor',
    chordIntervals: [0, 3, 7],
    scaleIntervals: [0, 2, 3, 5, 7, 8, 10],
    scaleId: 'natural-minor',
  },
  min: {
    label: 'Minor',
    chordIntervals: [0, 3, 7],
    scaleIntervals: [0, 2, 3, 5, 7, 8, 10],
    scaleId: 'natural-minor',
  },
  '-': {
    label: 'Minor',
    chordIntervals: [0, 3, 7],
    scaleIntervals: [0, 2, 3, 5, 7, 8, 10],
    scaleId: 'natural-minor',
  },
  '7': {
    label: 'Dom 7',
    chordIntervals: [0, 4, 7, 10],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 10],
    scaleId: 'mixolydian',
  },
  dom7: {
    label: 'Dom 7',
    chordIntervals: [0, 4, 7, 10],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 10],
    scaleId: 'mixolydian',
  },
  maj7: {
    label: 'Maj 7',
    chordIntervals: [0, 4, 7, 11],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 11],
    scaleId: 'major',
  },
  m7: {
    label: 'Min 7',
    chordIntervals: [0, 3, 7, 10],
    scaleIntervals: [0, 2, 3, 5, 7, 9, 10],
    scaleId: 'dorian',
  },
  min7: {
    label: 'Min 7',
    chordIntervals: [0, 3, 7, 10],
    scaleIntervals: [0, 2, 3, 5, 7, 9, 10],
    scaleId: 'dorian',
  },
  '-7': {
    label: 'Min 7',
    chordIntervals: [0, 3, 7, 10],
    scaleIntervals: [0, 2, 3, 5, 7, 9, 10],
    scaleId: 'dorian',
  },
  '9': {
    label: 'Dom 9',
    chordIntervals: [0, 2, 4, 7, 10],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 10],
    scaleId: 'mixolydian',
  },
  maj9: {
    label: 'Maj 9',
    chordIntervals: [0, 2, 4, 7, 11],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 11],
    scaleId: 'major',
  },
  m9: {
    label: 'Min 9',
    chordIntervals: [0, 2, 3, 7, 10],
    scaleIntervals: [0, 2, 3, 5, 7, 9, 10],
    scaleId: 'dorian',
  },
  min9: {
    label: 'Min 9',
    chordIntervals: [0, 2, 3, 7, 10],
    scaleIntervals: [0, 2, 3, 5, 7, 9, 10],
    scaleId: 'dorian',
  },
  add9: {
    label: 'Add 9',
    chordIntervals: [0, 2, 4, 7],
    scaleIntervals: [0, 2, 4, 5, 7, 9, 11],
    scaleId: 'major',
  },
  madd9: {
    label: 'Min Add9',
    chordIntervals: [0, 2, 3, 7],
    scaleIntervals: [0, 2, 3, 5, 7, 8, 10],
    scaleId: 'natural-minor',
  },
  '6': {
    label: 'Maj 6',
    chordIntervals: [0, 4, 7, 9],
    scaleIntervals: [0, 2, 4, 7, 9],
    scaleId: 'pentatonic-maj',
  },
  m6: {
    label: 'Min 6',
    chordIntervals: [0, 3, 7, 9],
    scaleIntervals: [0, 2, 3, 5, 7, 9, 10],
    scaleId: 'dorian',
  },
  sus2: {
    label: 'Sus 2',
    chordIntervals: [0, 2, 7],
    scaleIntervals: [0, 2, 4, 7, 9],
    scaleId: 'pentatonic-maj',
  },
  sus4: {
    label: 'Sus 4',
    chordIntervals: [0, 5, 7],
    scaleIntervals: [0, 2, 5, 7, 9, 10],
    scaleId: 'mixolydian',
  },
  sus: {
    label: 'Sus 4',
    chordIntervals: [0, 5, 7],
    scaleIntervals: [0, 2, 5, 7, 9, 10],
    scaleId: 'mixolydian',
  },
  dim: {
    label: 'Diminished',
    chordIntervals: [0, 3, 6],
    scaleIntervals: [0, 2, 3, 5, 6, 8, 9, 11],
    scaleId: 'harmonic-minor',
  },
  dim7: {
    label: 'Dim 7',
    chordIntervals: [0, 3, 6, 9],
    scaleIntervals: [0, 2, 3, 5, 6, 8, 9, 11],
    scaleId: 'harmonic-minor',
  },
  m7b5: {
    label: 'Half-Dim',
    chordIntervals: [0, 3, 6, 10],
    scaleIntervals: [0, 1, 3, 5, 6, 8, 10],
    scaleId: 'phrygian',
  },
  aug: {
    label: 'Augmented',
    chordIntervals: [0, 4, 8],
    scaleIntervals: [0, 2, 4, 6, 8, 10],
    scaleId: 'whole-tone',
  },
  '+': {
    label: 'Augmented',
    chordIntervals: [0, 4, 8],
    scaleIntervals: [0, 2, 4, 6, 8, 10],
    scaleId: 'whole-tone',
  },
  '5': {
    label: 'Power 5',
    chordIntervals: [0, 7],
    scaleIntervals: [0, 3, 5, 7, 10],
    scaleId: 'pentatonic-min',
  },
};

/**
 * Parses standard chord notation (e.g., "A", "Am", "Bm", "F#m7", "Cmaj7", "Bb", "G7", "Dsus4", "C/G")
 * into its root semitone, chord-tone intervals, and matching modal scale.
 */
export function parseChordSymbol(rawName: string): ParsedChord {
  const trimmed = rawName.trim();
  if (!trimmed) {
    return {
      valid: false,
      displayName: '?',
      rootSemitone: 0,
      qualityLabel: 'Invalid',
      chordIntervals: [0, 4, 7],
      scaleIntervals: [0, 2, 4, 5, 7, 9, 11],
      suggestedScaleId: 'major',
    };
  }

  // Strip optional slash bass note (e.g. "C/G" -> "C") for harmonic scale resolution
  const mainPart = trimmed.split('/')[0].trim();
  const match = mainPart.match(/^([A-Ga-g])([#b♯♭]?)(.*)$/);
  if (!match) {
    return {
      valid: false,
      displayName: trimmed,
      rootSemitone: 0,
      qualityLabel: 'Unknown',
      chordIntervals: [0, 4, 7],
      scaleIntervals: [0, 2, 4, 5, 7, 9, 11],
      suggestedScaleId: 'major',
    };
  }

  const letter = match[1].toUpperCase();
  const accidental = match[2];
  const rawQuality = match[3].trim();

  let semi = NOTE_LETTER_TO_SEMI[letter] ?? 0;
  if (accidental === '#' || accidental === '♯') semi = (semi + 1) % 12;
  else if (accidental === 'b' || accidental === '♭') semi = (semi + 11) % 12;

  // Handle uppercase "M7" / "M9" / "M" and jazz symbols distinctly before lowercasing
  let normalizedKey = rawQuality.replace(/\s+/g, '');
  if (normalizedKey === 'M') normalizedKey = 'maj';
  else if (normalizedKey === 'M7' || normalizedKey === 'Δ' || normalizedKey === 'Δ7') normalizedKey = 'maj7';
  else if (normalizedKey === 'M9') normalizedKey = 'maj9';
  else if (normalizedKey === '°') normalizedKey = 'dim';
  else if (normalizedKey === '°7') normalizedKey = 'dim7';
  else if (normalizedKey === 'ø' || normalizedKey === 'ø7') normalizedKey = 'm7b5';
  else normalizedKey = normalizedKey.toLowerCase();

  let qDef = QUALITY_MAP[normalizedKey];
  let valid = Boolean(qDef);

  // Graceful fallback for extended suffixes like "m11", "maj13", or "7sus4"
  if (!qDef) {
    if (normalizedKey.startsWith('maj')) {
      qDef = QUALITY_MAP.maj7;
      valid = true;
    } else if (normalizedKey.startsWith('min') || normalizedKey.startsWith('m') || normalizedKey.startsWith('-')) {
      qDef = QUALITY_MAP.m7;
      valid = true;
    } else if (normalizedKey.includes('dim')) {
      qDef = QUALITY_MAP.dim;
      valid = true;
    } else if (normalizedKey.includes('aug') || normalizedKey.includes('+')) {
      qDef = QUALITY_MAP.aug;
      valid = true;
    } else if (normalizedKey.includes('sus2')) {
      qDef = QUALITY_MAP.sus2;
      valid = true;
    } else if (normalizedKey.includes('sus')) {
      qDef = QUALITY_MAP.sus4;
      valid = true;
    } else if (normalizedKey.includes('7') || normalizedKey.includes('9') || normalizedKey.includes('11') || normalizedKey.includes('13')) {
      qDef = QUALITY_MAP['7'];
      valid = true;
    } else {
      qDef = QUALITY_MAP[''];
      valid = false;
    }
  }

  return {
    valid,
    displayName: trimmed,
    rootSemitone: semi,
    qualityLabel: qDef.label,
    chordIntervals: qDef.chordIntervals,
    scaleIntervals: qDef.scaleIntervals,
    suggestedScaleId: qDef.scaleId,
  };
}

/** Returns pitch-class note names (e.g. ["A", "C", "E"]) for the parsed chord's tones. */
export function getChordToneNames(parsed: ParsedChord): string[] {
  return parsed.chordIntervals.map((iv) => ROOT_NAMES[(parsed.rootSemitone + iv) % 12]);
}

/**
 * Converts a continuous 4/4 beat position into a wrapped zero-based bar index within [0, totalBars - 1].
 * Includes a tiny epsilon guard so beat positions sitting on bar boundaries resolve cleanly.
 */
export function getBarIndexForBeat(beatPosition: number, totalBars: number): number {
  const safeBeat = beatPosition > -1e-4 && beatPosition < 0 ? 0 : beatPosition;
  const safeBars = Math.max(1, totalBars);
  const totalBeats = safeBars * 4;
  const wrappedBeat = (((safeBeat + 1e-6) % totalBeats) + totalBeats) % totalBeats;
  return Math.max(0, Math.min(safeBars - 1, Math.floor(wrappedBeat / 4)));
}

/** Finds the chord block spanning the bar corresponding to `beatPosition`, or `null` if the bar is empty. */
export function getActiveChordAtBeat(
  chords: ChordBlock[],
  beatPosition: number,
  totalBars: number
): ChordBlock | null {
  if (!chords || chords.length === 0) return null;
  const barIdx = getBarIndexForBeat(beatPosition, totalBars);
  for (const chord of chords) {
    if (barIdx >= chord.startBar && barIdx < chord.startBar + chord.lengthBars) {
      return chord;
    }
  }
  return null;
}

/** Effective harmonic context passed into the pitch quantizer on each triggered note. */
export interface ActiveHarmony {
  /** True when the active harmony comes from a chord grid block rather than the global Key/Scale fallback. */
  fromChord: boolean;
  chordName?: string;
  qualityLabel?: string;
  rootSemitone: number;
  intervals?: number[];
  scaleId: ScaleId;
}

/**
 * Resolves the active pitch-quantization harmony at `beatPosition`, falling back to
 * the user's global Root & Scale whenever Follow Chords is disabled or the current bar is empty.
 */
export function resolveActiveHarmony(
  chordFollowEnabled: boolean,
  chords: ChordBlock[],
  totalBars: number,
  matchMode: ChordMatchMode,
  beatPosition: number,
  fallbackRoot: number,
  fallbackScale: ScaleId
): ActiveHarmony {
  if (!chordFollowEnabled) {
    return {
      fromChord: false,
      rootSemitone: fallbackRoot,
      scaleId: fallbackScale,
    };
  }

  const activeBlock = getActiveChordAtBeat(chords, beatPosition, totalBars);
  if (!activeBlock) {
    return {
      fromChord: false,
      rootSemitone: fallbackRoot,
      scaleId: fallbackScale,
    };
  }

  const parsed = parseChordSymbol(activeBlock.name);
  if (!parsed.valid) {
    return {
      fromChord: false,
      rootSemitone: fallbackRoot,
      scaleId: fallbackScale,
    };
  }

  return {
    fromChord: true,
    chordName: parsed.displayName,
    qualityLabel: parsed.qualityLabel,
    rootSemitone: parsed.rootSemitone,
    intervals: matchMode === 'chord-tones' ? parsed.chordIntervals : parsed.scaleIntervals,
    scaleId: parsed.suggestedScaleId,
  };
}

/** Default 8-bar D minor progression loaded on startup. */
export const DEFAULT_CHORD_PROGRESSION: ChordBlock[] = [
  { id: 'ch-1', name: 'Dm', startBar: 0, lengthBars: 2 },
  { id: 'ch-2', name: 'Bb', startBar: 2, lengthBars: 2 },
  { id: 'ch-3', name: 'F', startBar: 4, lengthBars: 2 },
  { id: 'ch-4', name: 'C', startBar: 6, lengthBars: 2 },
];

/** Stylistic grouping for the Popular Chord Progressions preset dropdown. */
export type ChordProgressionCategory =
  | 'Pop & Anthem'
  | 'Minor, Dark & Electronic'
  | 'Modal, Rock & Indie'
  | 'Jazz, Lo-Fi & Neo-Soul'
  | 'Andalusian Cadence';

/** Relative degree step inside a transposable chord progression template. */
export interface ChordProgressionStep {
  /** Semitone offset above the selected Root key (0..11). */
  semitoneOffset: number;
  /** Chord quality suffix (e.g. '', 'm', '7', 'maj7', 'm7'). */
  suffix: string;
  /** Base bar duration (loops cleanly across 8, 16, or 32 bars). */
  bars: number;
  /** Hints flat enharmonic spelling (e.g. Bb instead of A#) when appropriate. */
  preferFlat?: boolean;
}

/** Definition of a key-transposable popular chord progression preset. */
export interface ChordProgressionPreset {
  id: string;
  category: ChordProgressionCategory;
  roman: string;
  name: string;
  description: string;
  isMinorTonic?: boolean;
  steps: ChordProgressionStep[];
}

/** Display ordering of progression preset categories. */
export const CHORD_PROGRESSION_CATEGORIES: ChordProgressionCategory[] = [
  'Pop & Anthem',
  'Minor, Dark & Electronic',
  'Modal, Rock & Indie',
  'Jazz, Lo-Fi & Neo-Soul',
  'Andalusian Cadence',
];

/** Library of 17 classic progressions covering pop, minor electronic, modal rock, jazz, and Andalusian cadences. */
export const CHORD_PROGRESSION_PRESETS: ChordProgressionPreset[] = [
  // 1. Pop & Anthem Progressions
  {
    id: 'pop-axis',
    category: 'Pop & Anthem',
    roman: 'I – V – vi – IV',
    name: 'Pop Anthem (Axis)',
    description: 'Uplifting modern pop, rock, and electronic anthem loop.',
    steps: [
      { semitoneOffset: 0, suffix: '', bars: 2 },
      { semitoneOffset: 7, suffix: '', bars: 2 },
      { semitoneOffset: 9, suffix: 'm', bars: 2 },
      { semitoneOffset: 5, suffix: '', bars: 2 },
    ],
  },
  {
    id: 'pop-vi-iv-i-v',
    category: 'Pop & Anthem',
    roman: 'vi – IV – I – V',
    name: 'Melancholic Anthem',
    description: 'Minor-start rotation resolving bright and expansive.',
    steps: [
      { semitoneOffset: 9, suffix: 'm', bars: 2 },
      { semitoneOffset: 5, suffix: '', bars: 2 },
      { semitoneOffset: 0, suffix: '', bars: 2 },
      { semitoneOffset: 7, suffix: '', bars: 2 },
    ],
  },
  {
    id: 'pop-doowop',
    category: 'Pop & Anthem',
    roman: 'I – vi – IV – V',
    name: '1950s Doo-Wop',
    description: 'Classic nostalgic, cyclical pop turnaround.',
    steps: [
      { semitoneOffset: 0, suffix: '', bars: 2 },
      { semitoneOffset: 9, suffix: 'm', bars: 2 },
      { semitoneOffset: 5, suffix: '', bars: 2 },
      { semitoneOffset: 7, suffix: '', bars: 2 },
    ],
  },
  {
    id: 'pop-upbeat',
    category: 'Pop & Anthem',
    roman: 'I – IV – vi – V',
    name: 'Upbeat Momentum',
    description: 'Delays the minor chord until beat three to keep drive high.',
    steps: [
      { semitoneOffset: 0, suffix: '', bars: 2 },
      { semitoneOffset: 5, suffix: '', bars: 2 },
      { semitoneOffset: 9, suffix: 'm', bars: 2 },
      { semitoneOffset: 7, suffix: '', bars: 2 },
    ],
  },

  // 2. Minor, Dark & Electronic Progressions
  {
    id: 'minor-epic',
    category: 'Minor, Dark & Electronic',
    roman: 'i – VI – III – VII',
    name: 'Synthwave / Epic Minor',
    description: 'Natural minor anthem loop huge in synthwave, trance, and DnB.',
    isMinorTonic: true,
    steps: [
      { semitoneOffset: 0, suffix: 'm', bars: 2 },
      { semitoneOffset: 8, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 3, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 10, suffix: '', bars: 2, preferFlat: true },
    ],
  },
  {
    id: 'minor-watchtower',
    category: 'Minor, Dark & Electronic',
    roman: 'i – VII – VI – VII',
    name: 'Driving Minor Loop',
    description: 'Anthemic, endlessly loopable build-up and chorus progression.',
    isMinorTonic: true,
    steps: [
      { semitoneOffset: 0, suffix: 'm', bars: 2 },
      { semitoneOffset: 10, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 8, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 10, suffix: '', bars: 2, preferFlat: true },
    ],
  },
  {
    id: 'minor-blues-natural',
    category: 'Minor, Dark & Electronic',
    roman: 'i – iv – v',
    name: 'Minor Blues (Natural)',
    description: 'Moody natural minor three-chord blues progression.',
    isMinorTonic: true,
    steps: [
      { semitoneOffset: 0, suffix: 'm', bars: 4 },
      { semitoneOffset: 5, suffix: 'm', bars: 2 },
      { semitoneOffset: 7, suffix: 'm', bars: 2 },
    ],
  },
  {
    id: 'minor-blues-harmonic',
    category: 'Minor, Dark & Electronic',
    roman: 'i – iv – V',
    name: 'Minor Blues (Harmonic V)',
    description: 'Major V creates strong harmonic-minor pull back to tonic.',
    isMinorTonic: true,
    steps: [
      { semitoneOffset: 0, suffix: 'm', bars: 4 },
      { semitoneOffset: 5, suffix: 'm', bars: 2 },
      { semitoneOffset: 7, suffix: '', bars: 2 },
    ],
  },
  {
    id: 'minor-cinematic',
    category: 'Minor, Dark & Electronic',
    roman: 'i – VI – iv – V',
    name: 'Dramatic Cinematic Minor',
    description: 'Dark, classical minor gravity with strong dominant resolution.',
    isMinorTonic: true,
    steps: [
      { semitoneOffset: 0, suffix: 'm', bars: 2 },
      { semitoneOffset: 8, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 5, suffix: 'm', bars: 2 },
      { semitoneOffset: 7, suffix: '', bars: 2 },
    ],
  },

  // 3. Modal, Rock & Indie Progressions
  {
    id: 'modal-mixolydian',
    category: 'Modal, Rock & Indie',
    roman: 'I – bVII – IV – I',
    name: 'Mixolydian Rock',
    description: 'Borrowed flat-seventh adds gritty, blues-inflected swagger.',
    steps: [
      { semitoneOffset: 0, suffix: '', bars: 2 },
      { semitoneOffset: 10, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 5, suffix: '', bars: 2 },
      { semitoneOffset: 0, suffix: '', bars: 2 },
    ],
  },
  {
    id: 'modal-creep',
    category: 'Modal, Rock & Indie',
    roman: 'I – III – IV – iv',
    name: 'Bittersweet Borrowed iv',
    description: 'Major IV shifting to minor iv creates nostalgic emotional tug.',
    steps: [
      { semitoneOffset: 0, suffix: '', bars: 2 },
      { semitoneOffset: 4, suffix: '', bars: 2 },
      { semitoneOffset: 5, suffix: '', bars: 2 },
      { semitoneOffset: 5, suffix: 'm', bars: 2 },
    ],
  },
  {
    id: 'modal-dorian-vamp',
    category: 'Modal, Rock & Indie',
    roman: 'i – IV',
    name: 'Dorian Two-Chord Vamp',
    description: 'Hypnotic, funky minor groove brightened by major IV.',
    isMinorTonic: true,
    steps: [
      { semitoneOffset: 0, suffix: 'm', bars: 2 },
      { semitoneOffset: 5, suffix: '', bars: 2 },
    ],
  },

  // 4. Jazz, Lo-Fi & Neo-Soul Progressions
  {
    id: 'jazz-251',
    category: 'Jazz, Lo-Fi & Neo-Soul',
    roman: 'ii7 – V7 – Imaj7',
    name: 'Classic Jazz ii–V–I',
    description: 'Foundational jazz cadence with smooth descending-fifth resolution.',
    steps: [
      { semitoneOffset: 2, suffix: 'm7', bars: 2 },
      { semitoneOffset: 7, suffix: '7', bars: 2 },
      { semitoneOffset: 0, suffix: 'maj7', bars: 4 },
    ],
  },
  {
    id: 'jazz-rhythm-changes',
    category: 'Jazz, Lo-Fi & Neo-Soul',
    roman: 'Imaj7 – vi7 – ii7 – V7',
    name: 'Rhythm Changes / Lo-Fi',
    description: 'Smooth jazz turnaround ideal for looping in lo-fi and R&B.',
    steps: [
      { semitoneOffset: 0, suffix: 'maj7', bars: 2 },
      { semitoneOffset: 9, suffix: 'm7', bars: 2 },
      { semitoneOffset: 2, suffix: 'm7', bars: 2 },
      { semitoneOffset: 7, suffix: '7', bars: 2 },
    ],
  },
  {
    id: 'jazz-backdoor',
    category: 'Jazz, Lo-Fi & Neo-Soul',
    roman: 'iv7 – bVII7 – Imaj7',
    name: 'Neo-Soul Backdoor',
    description: 'Resolves into major tonic from below with lush borrowed chords.',
    steps: [
      { semitoneOffset: 5, suffix: 'm7', bars: 2 },
      { semitoneOffset: 10, suffix: '7', bars: 2, preferFlat: true },
      { semitoneOffset: 0, suffix: 'maj7', bars: 4 },
    ],
  },
  {
    id: 'jazz-circular',
    category: 'Jazz, Lo-Fi & Neo-Soul',
    roman: 'ii7 – V7 – iii7 – VI7',
    name: 'Circular Soul Turnaround',
    description: 'Hypnotic lo-fi and neo-soul loop avoiding full tonic landing.',
    steps: [
      { semitoneOffset: 2, suffix: 'm7', bars: 2 },
      { semitoneOffset: 7, suffix: '7', bars: 2 },
      { semitoneOffset: 4, suffix: 'm7', bars: 2 },
      { semitoneOffset: 9, suffix: '7', bars: 2 },
    ],
  },

  // 5. Andalusian Cadence (Descending Bassline)
  {
    id: 'andalusian-cadence',
    category: 'Andalusian Cadence',
    roman: 'i – bVII – bVI – V',
    name: 'Andalusian Cadence',
    description: 'Stepwise minor bass descent ending on dramatic major V.',
    isMinorTonic: true,
    steps: [
      { semitoneOffset: 0, suffix: 'm', bars: 2 },
      { semitoneOffset: 10, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 8, suffix: '', bars: 2, preferFlat: true },
      { semitoneOffset: 7, suffix: '', bars: 2 },
    ],
  },
];

const SHARP_NOTES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const FLAT_NOTES = ['C', 'Db', 'D', 'Eb', 'E', 'F', 'Gb', 'G', 'Ab', 'A', 'Bb', 'B'];
const MAJOR_SHARP_KEYS = new Set([2, 4, 6, 7, 9, 11]); // D, E, F#, G, A, B
const MINOR_SHARP_KEYS = new Set([1, 4, 6, 8, 11]); // C#, E, F#, G#, B

/**
 * Formats a chord root note using musical sharp/flat enharmonic spelling
 * appropriate for the selected tonic key signature.
 */
export function formatChordNoteForKey(
  tonicSemitone: number,
  semitoneOffset: number,
  isMinorTonic: boolean,
  preferFlat = false
): string {
  const tonic = ((tonicSemitone % 12) + 12) % 12;
  const pitch = (tonic + semitoneOffset) % 12;
  const sharpKey = isMinorTonic ? MINOR_SHARP_KEYS.has(tonic) : MAJOR_SHARP_KEYS.has(tonic);
  const useFlats = preferFlat ? !sharpKey || tonic === 0 || tonic === 5 : !sharpKey;
  return useFlats ? FLAT_NOTES[pitch] : SHARP_NOTES[pitch];
}

/** Returns transposed chord labels (e.g. ["D", "A", "Bm", "G"]) for a progression preset in `rootSemitone`. */
export function getProgressionChordNames(
  preset: ChordProgressionPreset,
  rootSemitone: number
): string[] {
  const isMinor = Boolean(preset.isMinorTonic);
  return preset.steps.map(
    (step) =>
      `${formatChordNoteForKey(rootSemitone, step.semitoneOffset, isMinor, step.preferFlat)}${step.suffix}`
  );
}

/**
 * Expands a progression preset into bar-aligned `ChordBlock` items transposed to `rootSemitone`,
 * repeating cleanly across the chosen 8, 16, or 32-bar grid length.
 */
export function buildChordBlocksFromPreset(
  preset: ChordProgressionPreset,
  rootSemitone: number,
  totalBars: number
): ChordBlock[] {
  const names = getProgressionChordNames(preset, rootSemitone);
  const blocks: ChordBlock[] = [];
  let cursor = 0;
  let cycle = 0;

  while (cursor < totalBars && blocks.length < 32) {
    for (let i = 0; i < preset.steps.length && cursor < totalBars && blocks.length < 32; i++) {
      const len = Math.min(preset.steps[i].bars, totalBars - cursor);
      if (len <= 0) break;
      blocks.push({
        id: `preset-${preset.id}-${cycle}-${i}-${cursor}`,
        name: names[i],
        startBar: cursor,
        lengthBars: len,
      });
      cursor += len;
    }
    cycle++;
  }

  return blocks;
}
