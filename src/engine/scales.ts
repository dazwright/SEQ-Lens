/**
 * Musical scale definitions and zero-allocation pitch quantization utilities.
 * Converts normalized 0..1 physics coordinates into MIDI note numbers constrained
 * to a root key, scale/chord interval set, octave span, and active note-pool limit.
 */
import { ScaleId } from './types';

/** Definition of a musical scale by semitone intervals relative to its root. */
export interface ScaleDef {
  id: ScaleId;
  name: string;
  intervals: number[];
}

/** Chromatic pitch-class names indexed 0 = C through 11 = B. */
export const ROOT_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'] as const;

/** Built-in musical scales available in the global Key & Scale quantizer. */
export const SCALES: ScaleDef[] = [
  { id: 'chromatic', name: 'Chromatic', intervals: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11] },
  { id: 'major', name: 'Major (Ionian)', intervals: [0, 2, 4, 5, 7, 9, 11] },
  { id: 'natural-minor', name: 'Natural Minor', intervals: [0, 2, 3, 5, 7, 8, 10] },
  { id: 'dorian', name: 'Dorian', intervals: [0, 2, 3, 5, 7, 9, 10] },
  { id: 'phrygian', name: 'Phrygian', intervals: [0, 1, 3, 5, 7, 8, 10] },
  { id: 'lydian', name: 'Lydian', intervals: [0, 2, 4, 6, 7, 9, 11] },
  { id: 'mixolydian', name: 'Mixolydian', intervals: [0, 2, 4, 5, 7, 9, 10] },
  { id: 'pentatonic-maj', name: 'Pentatonic Maj', intervals: [0, 2, 4, 7, 9] },
  { id: 'pentatonic-min', name: 'Pentatonic Min', intervals: [0, 3, 5, 7, 10] },
  { id: 'harmonic-minor', name: 'Harmonic Minor', intervals: [0, 2, 3, 5, 7, 8, 11] },
  { id: 'whole-tone', name: 'Whole Tone', intervals: [0, 2, 4, 6, 8, 10] },
  { id: 'hirajoshi', name: 'Hirajoshi', intervals: [0, 2, 3, 7, 8] },
];

/** O(1) lookup table from ScaleId to ScaleDef to avoid linear array scans per note trigger. */
const SCALE_BY_ID: Record<ScaleId, ScaleDef> = Object.fromEntries(
  SCALES.map((s) => [s.id, s])
) as Record<ScaleId, ScaleDef>;

/** Reusable scratch array avoiding heap allocations on every quantized note event. */
const candidatesBuf: number[] = [];

/**
 * Quantizes a normalized value in [0, 1] into a MIDI note number within the active
 * scale (or custom chord-tone interval list), evenly striding across the octave span
 * when `noteCountLimit` is smaller than the full candidate pool.
 */
export function quantizeNormalizedPitch(
  normalized01: number,
  rootSemitone: number,
  scaleId: ScaleId,
  baseOctave: number,
  octaveSpan: number,
  noteCountLimit: number,
  customIntervals?: number[]
): number {
  const def = SCALE_BY_ID[scaleId] ?? SCALES[0];
  const activeIntervals = customIntervals && customIntervals.length > 0 ? customIntervals : def.intervals;
  const clampedBase = Math.max(1, Math.min(6, Math.round(baseOctave)));
  const clampedSpan = Math.max(1, Math.min(5, Math.round(octaveSpan)));
  const clampedLimit = Math.max(1, Math.min(16, Math.round(noteCountLimit)));
  const safeRoot = ((rootSemitone % 12) + 12) % 12;

  // Populate all valid MIDI notes across the configured octave window
  candidatesBuf.length = 0;
  for (let oct = 0; oct < clampedSpan; oct++) {
    const octBase = (clampedBase + oct) * 12 + safeRoot;
    for (let i = 0; i < activeIntervals.length; i++) {
      const midi = octBase + activeIntervals[i];
      if (midi >= 12 && midi <= 115) {
        candidatesBuf.push(midi);
      }
    }
  }

  const count = candidatesBuf.length;
  if (count === 0) return 60;

  // Distribute `effectiveCount` slots evenly across the full candidate range
  const effectiveCount = Math.min(count, clampedLimit);
  const clampedNorm = Math.max(0, Math.min(0.9999, normalized01));
  const poolIndex = Math.floor(clampedNorm * effectiveCount);

  let mappedIndex = poolIndex;
  if (effectiveCount < count && effectiveCount > 1) {
    const stride = (count - 1) / (effectiveCount - 1);
    mappedIndex = Math.min(count - 1, Math.round(poolIndex * stride));
  }

  return candidatesBuf[mappedIndex];
}

/** Converts a MIDI note number (0..127) to scientific pitch notation (e.g., 60 -> "C4"). */
export function midiToNoteName(midiNote: number): string {
  const clamped = Math.max(0, Math.min(127, Math.round(midiNote)));
  const oct = Math.floor(clamped / 12) - 1;
  return `${ROOT_NAMES[clamped % 12]}${oct}`;
}

/** Converts a MIDI note number to frequency in Hz using A4 = 440 Hz equal temperament. */
export function midiToFreq(midiNote: number): number {
  return 440 * Math.pow(2, (midiNote - 69) / 12);
}
