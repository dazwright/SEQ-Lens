import { ChordBlock, ChordMatchMode, ScaleId } from './types';
import { ROOT_NAMES } from './scales';

export interface ParsedChord {
  valid: boolean;
  displayName: string;
  rootSemitone: number; // 0 = C .. 11 = B
  qualityLabel: string;
  chordIntervals: number[]; // pitch classes relative to root (e.g. [0, 3, 7] for minor)
  scaleIntervals: number[]; // harmonically aligned full scale intervals relative to root
  suggestedScaleId: ScaleId;
}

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
 * Parses standard chord notation (e.g., "A", "Am", "Bm", "F#m7", "Cmaj7", "Bb", "G7", "Dsus4", "C/G").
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

  // Handle uppercase "M7" / "M9" / "M" distinctly before lowercasing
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

  // Graceful fallback for extended suffixes like "m11", "maj13", "7sus4"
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

export function getChordToneNames(parsed: ParsedChord): string[] {
  return parsed.chordIntervals.map((iv) => ROOT_NAMES[(parsed.rootSemitone + iv) % 12]);
}

export function getBarIndexForBeat(beatPosition: number, totalBars: number): number {
  const safeBars = Math.max(1, totalBars);
  const totalBeats = safeBars * 4;
  const wrappedBeat = ((beatPosition % totalBeats) + totalBeats) % totalBeats;
  return Math.floor(wrappedBeat / 4);
}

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

export interface ActiveHarmony {
  fromChord: boolean;
  chordName?: string;
  qualityLabel?: string;
  rootSemitone: number;
  intervals?: number[];
  scaleId: ScaleId;
}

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

export const DEFAULT_CHORD_PROGRESSION: ChordBlock[] = [
  { id: 'ch-1', name: 'Dm', startBar: 0, lengthBars: 2 },
  { id: 'ch-2', name: 'Bb', startBar: 2, lengthBars: 2 },
  { id: 'ch-3', name: 'F', startBar: 4, lengthBars: 2 },
  { id: 'ch-4', name: 'C', startBar: 6, lengthBars: 2 },
];
