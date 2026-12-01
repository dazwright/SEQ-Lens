/**
 * Context-aware tooltip copy builders for every dial, switch, selector, and
 * wall keyboard control on the SEQ Lens faceplate.
 * Tooltip text adapts dynamically to the active physics engine, DAW sync state,
 * active right-click random ranges, and chord-follow settings.
 */
import { TooltipSpec } from '../components/ControlTooltip';
import {
  DURATION_OPTIONS,
  RangeableParamKey,
  SeqLensParams,
  SEQUENCER_LIST,
  SequencerId,
  WallId,
} from './types';
import { ROOT_NAMES, SCALES } from './scales';

/** Per-engine physics descriptions explaining how each macro dial maps to the selected model. */
const ENGINE_PHYSICS_TOOLTIPS: Record<
  SequencerId,
  {
    summary: string;
    gravity: string;
    friction: string;
    chaos: string;
    notes: string;
    speed: string;
  }
> = {
  'vector-plane': {
    summary:
      'A magnetic cursor orbits a 4x4 Cartesian pitch matrix, firing notes when crossing cell borders or clock ticks.',
    gravity: 'Controls magnetic spring attraction pulling the cursor toward the center of the 4x4 grid.',
    friction: 'Adds viscous drag to calm orbital velocity and tighten cursor loops.',
    chaos: 'Injects rotational curl force so the cursor carves wider, less predictable paths.',
    notes: 'Sets how many quantized scale degrees are mapped across the 16 matrix cells.',
    speed: 'Scales both the magnetic cursor velocity and step clock rate.',
  },
  'galton-drop': {
    summary:
      'Six weighted spheres tumble through a Galton pinboard into 16 pitch-memory bins at the bottom.',
    gravity: 'Controls downward gravitational pull on falling spheres through the pinboard.',
    friction: 'Absorbs bounce energy when spheres collide with pegs and side walls.',
    chaos: 'Scatters lateral peg deflection and increases the chance of overwriting memory bins.',
    notes: 'Sets the active memory loop length and scale pool sampled by the bins.',
    speed: 'Accelerates sphere drop physics and clock playback tempo.',
  },
  'flywheel-register': {
    summary:
      'A rotating 16-bit magnetic shift register loops binary patterns under a fixed read head.',
    gravity: 'Not used by Flywheel Register — rotor timing is governed by Speed and Damping.',
    friction: 'Controls rotational stabilization pulling the flywheel smoothly back toward target speed.',
    chaos: 'Sets the probability that a bit flips on each clock step, morphing the locked loop.',
    notes: 'Limits the quantized note range decoded from the 8-bit register readout.',
    speed: 'Adjusts rotor angular speed and shift-register clock stepping.',
  },
  'double-pendulum': {
    summary:
      'A coupled Lagrangian double pendulum triggers notes whenever the lower bob crosses the center axis.',
    gravity: 'Controls gravitational pull on both pendulum arms for faster, punchier swings.',
    friction: 'Applies pivot damping to tame high-energy chaotic flips.',
    chaos: 'Not used by Double Pendulum — chaotic trajectories emerge naturally from arm physics.',
    notes: 'Defines the number of quantized notes spanned by the lower bob height.',
    speed: 'Scales pendulum simulation time and clock trigger rate.',
  },
  'gravity-flock': {
    summary:
      'Eight harmonic particles drift around six gravity wells, producing flowing legato phrases.',
    gravity: 'Increases gravitational pull drawing particles tighter around their attractor wells.',
    friction: 'Adds orbital drag to smooth out drift speed and sustain gentler melodies.',
    chaos: 'Boosts tangential swirl so particles slingshot across wider harmonic orbits.',
    notes: 'Sets how many scale degrees are mapped vertically across the drift field.',
    speed: 'Multiplies particle orbital velocity and step cadence.',
  },
  'ballistic-rails': {
    summary:
      'Four independent kinetic runners ricochet between rail bumpers, firing notes on impacts and clock steps.',
    gravity: 'Drives forward velocity along all four kinetic rails.',
    friction: 'Not used by Ballistic Rails — bumper rebounds stay perfectly elastic.',
    chaos: 'Not used by Ballistic Rails — rail timing stays tight and deterministic.',
    notes: 'Controls the quantized note pool distributed along the four lanes.',
    speed: 'Scales runner travel speed and clock division rate.',
  },
  'ripple-tank': {
    summary:
      'A 4x4 coupled elastic membrane propagates ripples across neighbors; peak wave height selects pitch.',
    gravity: 'Increases membrane spring tension for faster, higher-frequency wave travel.',
    friction: 'Controls wave damping so ripples fade out quickly or resonate longer.',
    chaos: 'Adjusts trigger probability threshold and random wave excitation on steps.',
    notes: 'Sets how many quantized notes map to membrane elevation peaks.',
    speed: 'Scales wave propagation rate and step frequency.',
  },
  'lissajous-loom': {
    summary:
      'Dual harmonic oscillators trace Lissajous vector ribbons whose X/Y coordinates modulate pitch and velocity.',
    gravity: 'Controls the horizontal harmonic frequency driving pitch contour sweeps.',
    friction: 'Not used by Lissajous Loom — oscillator ribbons stay lossless.',
    chaos: 'Controls secondary vertical harmonic frequency for richer polyrhythmic figures.',
    notes: 'Sets the quantized scale note count spanned by the ribbon wave.',
    speed: 'Multiplies Lissajous sweep speed and clock evaluation rate.',
  },
  'planetary-gears': {
    summary:
      'Three concentric Euclidean striker gears distribute evenly spaced rhythmic pulses across rings.',
    gravity: 'Not used by Planetary Gears — Euclidean pulses are purely geometric.',
    friction: 'Not used by Planetary Gears — gear rotation stays locked to clock tempo.',
    chaos: 'Not used by Planetary Gears — pulse geometry remains exact.',
    notes: 'Sets the Euclidean cycle step count and active scale degree pool.',
    speed: 'Multiplies gear rotation speed and rhythmic pulse rate.',
  },
  'markov-web': {
    summary:
      'A glowing traveler leaps along an 8-node spring-filament Markov web according to transition chance.',
    gravity: 'Not used by Markov Web — transitions follow probabilistic graph edges.',
    friction: 'Not used by Markov Web — node-to-node glides use smooth easing.',
    chaos: 'Raises the probability of random long jumps instead of stepwise neighbor moves.',
    notes: 'Sets the scale note pool mapped around the 8-node web.',
    speed: 'Controls how quickly the traveler advances from node to node.',
  },
  'ricochet-chamber': {
    summary:
      'Three elastic balls bounce inside a 4-wall customizable keyboard; every wall collision triggers that key.',
    gravity: 'Adds downward gravitational arc so balls curve toward the bottom keyboard.',
    friction: 'Controls wall bounce energy absorption — lower damping yields livelier ricochets.',
    chaos: 'Adds random angle deflection on wall impacts to break repetitive bounce paths.',
    notes: 'Sets how many keys are arranged along each of the four perimeter walls (1–16).',
    speed: 'Controls bouncing ball travel speed across the chamber.',
  },
};

const RANGE_HINT = 'Left-drag: set value · Right-drag: random range · Double-click: reset';
const DIAL_HINT = 'Left-drag or scroll to adjust · Double-click to reset';

/** Formats the active right-click random-range summary for a rangeable dial, if one is set. */
function formatRangeContext(
  params: SeqLensParams,
  key: RangeableParamKey,
  fmt: (v: number) => string
): string | undefined {
  const end = params.paramRanges[key];
  const base = params[key];
  if (end === undefined || Math.abs(end - base) < 1e-4) return undefined;
  const lo = Math.min(base, end);
  const hi = Math.max(base, end);
  return `Active random range: ${fmt(lo)} to ${fmt(hi)} (right-click dial to clear).`;
}

/** Builds the tooltip spec for the active sequencer engine selector dropdown. */
export function getSequencerTooltip(params: SeqLensParams): TooltipSpec {
  const meta = SEQUENCER_LIST.find((s) => s.id === params.engine) ?? SEQUENCER_LIST[0];
  const info = ENGINE_PHYSICS_TOOLTIPS[params.engine];
  return {
    title: `Sequencer · ${meta.name}`,
    body: info.summary,
    context: `Model: ${meta.physicsModel}`,
    hint: 'Click or drag inside the physics window below to inject live motion.',
  };
}

/** Builds a context-aware tooltip spec for any rotary knob on the faceplate. */
export function getDialTooltip(
  key: RangeableParamKey | 'mutationRate' | 'masterVolume',
  params: SeqLensParams,
  disabledReason?: string
): TooltipSpec {
  const engineInfo = ENGINE_PHYSICS_TOOLTIPS[params.engine];
  const engineName = SEQUENCER_LIST.find((s) => s.id === params.engine)?.name ?? 'Active Engine';

  if (disabledReason) {
    return {
      title: `${formatDialTitle(key)} (Inactive)`,
      body: getDisabledBody(key, engineInfo),
      context: disabledReason,
      tone: 'muted',
    };
  }

  switch (key) {
    case 'bpm': {
      const range = formatRangeContext(params, 'bpm', (v) => `${Math.round(v)} BPM`);
      return {
        title: 'Free Tempo (BPM)',
        body: 'Sets the internal sequencer clock speed in beats per minute when DAW Sync is off.',
        context: range ?? `Running free at ${Math.round(params.bpm)} BPM.`,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'speedMult': {
      const range = formatRangeContext(params, 'speedMult', (v) => `${v.toFixed(2)}x`);
      return {
        title: `Speed · ${engineName}`,
        body: engineInfo.speed,
        context: range ?? `Current multiplier: ${params.speedMult.toFixed(2)}x`,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'noteCount': {
      const range = formatRangeContext(params, 'noteCount', (v) => `${Math.round(v)} notes`);
      return {
        title: params.engine === 'ricochet-chamber' ? 'Wall Keys (Notes)' : `Notes · ${engineName}`,
        body: engineInfo.notes,
        context:
          range ??
          (params.engine === 'ricochet-chamber'
            ? `${Math.round(params.noteCount)} keys per wall across all 4 keyboards.`
            : `Pool quantized to ${Math.round(params.noteCount)} scale degrees.`),
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'baseOctave': {
      const range = formatRangeContext(params, 'baseOctave', (v) => `C${Math.round(v)}`);
      const rootName = ROOT_NAMES[params.rootNote] ?? 'C';
      return {
        title: 'Base Octave',
        body:
          params.engine === 'ricochet-chamber'
            ? 'Sets the reference octave floor; each of the 4 walls adds its own -2 to +2 octave offset.'
            : 'Sets the lowest octave anchor for quantized MIDI notes.',
        context: range ?? `Lowest root starts at ${rootName}${Math.round(params.baseOctave)}.`,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'octaveRange': {
      const range = formatRangeContext(params, 'octaveRange', (v) => `${Math.round(v)} oct`);
      return {
        title: 'Octave Range',
        body: 'Controls how many octaves above the Base Octave generated melodies can span.',
        context:
          range ??
          `Spanning ${Math.round(params.octaveRange)} octave${Math.round(params.octaveRange) > 1 ? 's' : ''} (C${Math.round(params.baseOctave)}–C${Math.min(8, Math.round(params.baseOctave) + Math.round(params.octaveRange))}).`,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'gravity': {
      const range = formatRangeContext(params, 'gravity', (v) => `${Math.round(v * 100)}%`);
      return {
        title: `Gravity · ${engineName}`,
        body: engineInfo.gravity,
        context: range,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'friction': {
      const range = formatRangeContext(params, 'friction', (v) => `${Math.round(v * 100)}%`);
      return {
        title: `Damping · ${engineName}`,
        body: engineInfo.friction,
        context: range,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'chaos': {
      const range = formatRangeContext(params, 'chaos', (v) => `${Math.round(v * 100)}%`);
      return {
        title: `Chaos · ${engineName}`,
        body: engineInfo.chaos,
        context: range,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'gateLengthPct': {
      const range = formatRangeContext(params, 'gateLengthPct', (v) => `${Math.round(v)}%`);
      const feel =
        params.gateLengthPct > 100
          ? 'Legato overlap (>100% holds past next step).'
          : params.gateLengthPct < 40
          ? 'Short staccato plucks.'
          : 'Balanced sustained note hold.';
      const monoNote =
        params.voicingMode === 'monophonic' && params.gateLengthPct > 96
          ? ' Mono voicing chokes overlap unless Glide triggers.'
          : '';
      return {
        title: 'Gate Length',
        body: 'Percentage of the step duration a note stays held before sending MIDI Note-Off.',
        context: range ?? `${feel}${monoNote}`,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'velocityBase': {
      const range = formatRangeContext(params, 'velocityBase', (v) => `${Math.round(v)}`);
      return {
        title: 'Base Velocity',
        body: 'Sets nominal MIDI note loudness (1–127) before physics impact dynamics and humanization.',
        context:
          range ??
          (params.accentMode
            ? `Binary Accent ON: accented hits jump near ${Math.min(127, Math.round(params.velocityBase + 28))}.`
            : `Nominal MIDI velocity: ${Math.round(params.velocityBase)}/127.`),
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'velocityVariety': {
      const range = formatRangeContext(params, 'velocityVariety', (v) => `${Math.round(v * 100)}%`);
      return {
        title: 'Velocity Variety (Humanize)',
        body: 'Randomizes note loudness around Base Velocity so repeated hits feel dynamic and alive.',
        context:
          range ??
          (params.accentMode
            ? 'Binary Accent Mode is ON — switch Accent Mode to HUMAN to hear full velocity spread.'
            : `±${Math.round(params.velocityVariety * 48)} MIDI velocity variation.`),
        hint: RANGE_HINT,
        tone: params.accentMode ? 'muted' : range ? 'amber' : 'default',
      };
    }

    case 'ratchetProb': {
      const range = formatRangeContext(params, 'ratchetProb', (v) => `${Math.round(v * 100)}%`);
      return {
        title: 'Ratchet Probability',
        body: 'Chance that a triggered note subdivides into a rapid-fire burst using the selected Ratchet multiplier.',
        context:
          range ??
          (params.ratchetCount === 1
            ? 'Ratchets set to 1x (Off) — choose 2x, 3x, or 4x below to hear retriggers.'
            : `${Math.round(params.ratchetProb * 100)}% chance to burst ${params.ratchetCount}x per hit.`),
        hint: RANGE_HINT,
        tone: params.ratchetCount === 1 ? 'muted' : range ? 'amber' : 'default',
      };
    }

    case 'glideAmount': {
      const range = formatRangeContext(params, 'glideAmount', (v) => `${Math.round(v * 100)}%`);
      return {
        title: 'Glide / Slide',
        body: 'Probability and portamento time (MIDI CC65 & CC5) for smooth pitch bends between consecutive notes.',
        context: range ?? `Glide chance & bend time: ${Math.round(params.glideAmount * 100)}%.`,
        hint: RANGE_HINT,
        tone: range ? 'amber' : 'default',
      };
    }

    case 'mutationRate':
      return {
        title: 'Mutation / Evolution Rate',
        body: 'Controls how aggressively stored sequence pitches gradually mutate across loop cycles.',
        context: params.loopFrozen
          ? `Frozen loop mutates at ${Math.round(params.mutationRate * 100)}% per pass — set 0% for exact replay.`
          : `Live pattern drift: ${Math.round(params.mutationRate * 100)}%.`,
        hint: DIAL_HINT,
        tone: params.loopFrozen && params.mutationRate > 0 ? 'amber' : 'default',
      };

    case 'masterVolume':
      return {
        title: 'Preview Monitor Volume',
        body: 'Adjusts the built-in browser synth monitor loudness without changing outgoing MIDI velocity.',
        context: `Monitor output: ${Math.round(params.masterVolume * 100)}%.`,
        hint: DIAL_HINT,
      };
  }
}

/** Maps a parameter key to its short faceplate title for inactive-state tooltips. */
function formatDialTitle(key: RangeableParamKey | 'mutationRate' | 'masterVolume'): string {
  const labels: Record<RangeableParamKey | 'mutationRate' | 'masterVolume', string> = {
    bpm: 'Tempo',
    speedMult: 'Speed',
    noteCount: 'Notes',
    baseOctave: 'Base Oct',
    octaveRange: 'Oct Range',
    gravity: 'Gravity',
    friction: 'Damping',
    chaos: 'Chaos',
    gateLengthPct: 'Gate Length',
    velocityBase: 'Velocity',
    velocityVariety: 'Vel Variety',
    ratchetProb: 'Ratchet Prob',
    glideAmount: 'Glide / Slide',
    mutationRate: 'Mutation Rate',
    masterVolume: 'Monitor Vol',
  };
  return labels[key];
}

/** Explains why a dimmed control is inactive for the current sequencer or sync configuration. */
function getDisabledBody(
  key: RangeableParamKey | 'mutationRate' | 'masterVolume',
  engineInfo: (typeof ENGINE_PHYSICS_TOOLTIPS)[SequencerId]
): string {
  if (key === 'bpm') return 'Switch DAW Sync to FREE to unlock manual tempo control.';
  if (key === 'gravity') return engineInfo.gravity;
  if (key === 'friction') return engineInfo.friction;
  if (key === 'chaos') return engineInfo.chaos;
  return 'This control does not affect the currently selected sequencer.';
}

/** Builds all faceplate switch, selector, and button tooltips for the current parameter snapshot. */
export function getSwitchAndSelectorTooltips(params: SeqLensParams) {
  const durMeta = DURATION_OPTIONS.find((d) => d.key === params.duration);
  const rootName = ROOT_NAMES[params.rootNote] ?? 'C';
  const scaleName = SCALES.find((s) => s.id === params.scale)?.name ?? params.scale;

  const logicDescriptions: Record<SeqLensParams['logicMode'], string> = {
    OFF: 'Bypassed — primary physics stream (Bit A) triggers notes directly.',
    AND: 'Fires only when both Bit A and Bit B are active, thinning busy patterns into tight grooves.',
    OR: 'Fires whenever either Bit A or Bit B is active, creating denser rhythmic fills.',
    XOR: 'Fires only when Bit A and Bit B disagree, producing syncopated off-beat patterns.',
  };

  const gateTypeDescriptions: Record<SeqLensParams['gateType'], string> = {
    Single: 'Rising-edge only — ignores consecutive active steps until a rest resets the gate.',
    Multiple: 'Re-triggers a fresh MIDI note on every active step.',
    Hold: 'Ties consecutive active steps together into sustained legato phrases.',
  };

  return {
    dawSync: {
      title: 'DAW Tempo Sync',
      body: 'Locks the sequencer clock to your host DAW transport and BPM, or switches to the internal Tempo dial.',
      context: params.syncToDaw
        ? 'SYNC ON: Tempo dial is locked to host BPM (118 BPM in browser preview).'
        : `FREE MODE: Driven by internal Tempo dial (${Math.round(params.bpm)} BPM).`,
      tone: params.syncToDaw ? 'amber' : 'default',
    } as TooltipSpec,

    duration: {
      title: 'Note Duration',
      body:
        params.engine === 'ricochet-chamber'
          ? 'Sets the rhythmic duration of each note triggered when a ball strikes a wall keyboard.'
          : 'Sets the musical step division from rapid 1/64th bursts up to 4-bar sustained drones.',
      context: `Current value: ${params.duration} (${durMeta ? `${durMeta.beats} beat${durMeta.beats === 1 ? '' : 's'}` : ''}).`,
    } as TooltipSpec,

    root: {
      title: 'Scale Root Note',
      body: 'Transposes the harmonic key center used by the pitch quantizer.',
      context: params.chordFollowEnabled
        ? `Fallback key (${rootName} ${scaleName}) used on empty chord bars.`
        : `Quantizing to ${rootName} ${scaleName}.`,
    } as TooltipSpec,

    scale: {
      title: 'Musical Scale Quantizer',
      body: 'Constrains all generative physics pitches to the chosen musical mode so output stays in key.',
      context: params.chordFollowEnabled
        ? `Fallback mode (${rootName} ${scaleName}) — active chord bars override key.`
        : `Active key: ${rootName} ${scaleName}.`,
    } as TooltipSpec,

    chordFollow: {
      title: 'Follow Chord Progression',
      body: 'Dynamically shifts the quantizer key to match each chord on the 8, 16, or 32-bar chord grid so generated notes stay harmonically aligned.',
      context: params.chordFollowEnabled
        ? `ACTIVE (${params.chordGridBars} bars · ${params.chords.length} chord${params.chords.length === 1 ? '' : 's'} · ${params.chordMatchMode === 'chord-tones' ? 'Chord Tones' : 'Follow Key'}).`
        : 'OFF: Using locked Root & Scale. Click to enable and expand the Chord Grid.',
      tone: params.chordFollowEnabled ? 'amber' : 'default',
    } as TooltipSpec,

    chordGridBars: {
      title: 'Chord Grid Length',
      body: 'Sets the looping progression length to 8, 16, or 32 bars (4/4 time).',
      context: `Current progression loops every ${params.chordGridBars} bars.`,
    } as TooltipSpec,

    chordMatchMode: {
      title: 'Chord Harmonic Alignment',
      body: 'Follow Key switches to the chord’s matching key/scale (e.g. Am → A Minor, G7 → G Mixolydian); Chord Tones restricts output strictly to notes inside the chord.',
      context:
        params.chordMatchMode === 'chord-tones'
          ? 'CHORD TONES: Strictly plays chord tones (root, 3rd, 5th, 7th).'
          : 'FOLLOW KEY: Switches the active key & scale to match each chord.',
      tone: 'amber',
    } as TooltipSpec,

    chordProgressionPreset: {
      title: 'Popular Chord Progressions',
      body: 'Populates the chord grid with classic pop, electronic, modal, jazz, lo-fi, or Andalusian progressions automatically transposed to your selected Root key.',
      context: `Linked to selected Root key: ${rootName}. Changing Root automatically transposes the active preset.`,
      tone: 'amber',
    } as TooltipSpec,

    ratchets: {
      title: 'Ratchets (Retriggers)',
      body: 'Subdivides a single note step into rapid-fire repeated bursts (2x, 3x, or 4x) for IDM and trap rolls.',
      context:
        params.ratchetCount === 1
          ? '1x (Off) — single hit per triggered note.'
          : `Active: up to ${params.ratchetCount}x burst when Ratchet Prob triggers.`,
      tone: params.ratchetCount > 1 ? 'amber' : 'default',
    } as TooltipSpec,

    accentMode: {
      title: 'Binary Accent Mode',
      body: 'Switches between organic velocity humanization (HUMAN) and classic two-level accented/normal hits (BINARY).',
      context: params.accentMode
        ? 'BINARY: High-energy physics events jump to accented velocity; others play softer.'
        : 'HUMAN: Velocity varies smoothly with Vel Variety and physics impact speed.',
      tone: params.accentMode ? 'amber' : 'default',
    } as TooltipSpec,

    looperWindow: {
      title: 'Looper Capture Window',
      body: 'Sets how many bars of live generative MIDI output are frozen when you engage Freeze Capture.',
      context: `Capture length: last ${params.loopBars} bar${params.loopBars > 1 ? '' : 's'}.`,
    } as TooltipSpec,

    freezeCapture: {
      title: params.loopFrozen ? 'Unfreeze Captured Loop' : 'Freeze Loop Capture',
      body: 'Locks the rolling MIDI history buffer into a repeating loop so you can keep a great melody before resuming live generation.',
      context: params.loopFrozen
        ? `LOOP FROZEN (${params.loopBars}B): Replaying captured notes with ${Math.round(params.mutationRate * 100)}% mutation.`
        : 'LIVE RECORDING: Continuously buffering generative output in the background.',
      tone: params.loopFrozen ? 'amber' : 'default',
    } as TooltipSpec,

    clearBuffer: {
      title: 'Clear Capture Buffer',
      body: 'Erases all recorded notes in the looper memory and returns immediately to live generative output.',
    } as TooltipSpec,

    logicMode: {
      title: `Boolean Logic · ${params.logicMode}`,
      body: 'Compares two internal physics bit streams (Bit A & Bit B) through a boolean gate before allowing a note trigger.',
      context: logicDescriptions[params.logicMode],
      tone: params.logicMode !== 'OFF' ? 'amber' : 'default',
    } as TooltipSpec,

    gateType: {
      title: `Gate Type · ${params.gateType}`,
      body: 'Decides how consecutive active logic gates trigger or sustain notes across cycles.',
      context: gateTypeDescriptions[params.gateType],
    } as TooltipSpec,

    voicingMode: {
      title: `Voicing · ${params.voicingMode === 'polyphonic' ? 'Polyphonic' : 'Monophonic'}`,
      body: 'Controls whether overlapping notes ring out together as chords (Poly) or immediately cut off the previous note (Mono).',
      context:
        params.voicingMode === 'polyphonic'
          ? 'Polyphonic: Chords and overlapping tails sustain freely.'
          : 'Monophonic: Each new note sends Note-Off to stop the previous voice.',
      tone: params.voicingMode === 'monophonic' ? 'amber' : 'default',
    } as TooltipSpec,
  };
}

/** Builds tooltips for an individual perimeter wall's configuration strip in Ricochet Chamber. */
export function getWallControlTooltips(wall: WallId, params: SeqLensParams) {
  const cfg = params.wallKeyboards[wall];
  const wallTitle = `${wall.charAt(0).toUpperCase()}${wall.slice(1)} Wall`;
  const octLabel = cfg.octaveOffset > 0 ? `+${cfg.octaveOffset}` : `${cfg.octaveOffset}`;
  const orderLabel =
    cfg.order === 'asc'
      ? 'Low to High'
      : cfg.order === 'desc'
      ? 'High to Low'
      : 'Center-Out symmetrical';

  return {
    toggle: {
      title: `${wallTitle} Power`,
      body: `Enables or mutes MIDI note output when bouncing balls collide with the ${wall} keyboard.`,
      context: cfg.enabled ? `${wallTitle} is active.` : `${wallTitle} is muted (balls still bounce silently).`,
      tone: cfg.enabled ? 'amber' : 'muted',
    } as TooltipSpec,

    octave: {
      title: `${wallTitle} Octave Offset`,
      body: `Shifts all keys on the ${wall} wall up or down relative to the global Base Octave.`,
      context: `Current offset: ${octLabel} octave${Math.abs(cfg.octaveOffset) === 1 ? '' : 's'}.`,
    } as TooltipSpec,

    order: {
      title: `${wallTitle} Key Order`,
      body: `Chooses how quantized scale notes are arranged along the ${wall} wall keyboard.`,
      context: `Mapping: ${orderLabel}.`,
    } as TooltipSpec,

    allKeys: {
      title: `Enable All ${wallTitle} Keys`,
      body: `Activates every key along the ${wall} wall so any collision triggers a note.`,
    } as TooltipSpec,

    triadKeys: {
      title: `Triad Mask (${wallTitle})`,
      body: `Activates every second scale degree (1st, 3rd, 5th, 7th...) on the ${wall} wall for instant chordal bounces.`,
    } as TooltipSpec,
  };
}
