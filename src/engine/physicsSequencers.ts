import {
  CapturedLoopEvent,
  DURATION_OPTIONS,
  DurationKey,
  GateTriggerType,
  LogicGateMode,
  MidiNoteEvent,
  RangeableParamKey,
  sampleParamValue,
  SeqLensParams,
  WallId,
} from './types';
import { midiToNoteName, quantizeNormalizedPitch } from './scales';
import { resolveActiveHarmony } from './chords';

const DURATION_BEATS_MAP: Record<DurationKey, number> = Object.fromEntries(
  DURATION_OPTIONS.map((d) => [d.key, d.beats])
) as Record<DurationKey, number>;

export function applyMonophonicChoke(prev: MidiNoteEvent, currSimTimeSec: number): void {
  const gapSec = Math.max(0.015, currSimTimeSec - prev.simTimeSec);
  const gateFrac = prev.gatePct / 100;
  const prevHold = prev.durationSec * gateFrac;
  if (prevHold > gapSec) {
    prev.durationSec = gapSec / Math.max(0.05, gateFrac);
  }
}

interface PhysicsScalars {
  gravity: number;
  friction: number;
  chaos: number;
}

export interface TrailPoint {
  x: number;
  y: number;
  alpha: number;
}

export interface Spark {
  x: number;
  y: number;
  vx: number;
  vy: number;
  life: number;
  color: string;
}

export interface MarbleBody {
  x: number;
  y: number;
  vx: number;
  vy: number;
  energy: number;
  radius: number;
  trail: TrailPoint[];
}

export interface PhysicsStateSnapshot {
  // René Cartesian
  reneX: number;
  reneY: number;
  reneVx: number;
  reneVy: number;
  reneTrail: TrailPoint[];
  gridPitch: number[];
  gridFlash: number[];

  // Marbles Gravity
  marbles: MarbleBody[];
  marblesBinsFlash: number[];

  // Turing Orbit
  turingReg: number; // 16-bit
  turingAngle: number;
  turingOmega: number;
  turingFlipFlash: number;

  // Rozeta Double Pendulum
  theta1: number;
  theta2: number;
  omega1: number;
  omega2: number;
  pendulumTrail: TrailPoint[];

  // Wotja Drift
  attractors: { x: number; y: number; flash: number }[];
  boids: MarbleBody[];

  // SQ-64 Kinetic
  sqPos: number[];
  sqVel: number[];
  sqFlash: number[];

  // Play Chance Grid (4x4 coupled elastic wave)
  waveHeight: number[];
  waveVel: number[];

  // Hapax Vector
  hapaxPhaseA: number;
  hapaxPhaseB: number;
  hapaxNodes: { x: number; y: number }[];

  // T-1 Euclidean
  gearAngles: number[];
  gearPulses: number[];
  gearFlash: number[];

  // Stochas Markov
  markovNode: number;
  markovTarget: number;
  markovLerp: number;
  markovWeights: number[];

  // Ricochet Chamber (4-wall keyboard)
  ricochetBalls: MarbleBody[];
  ricochetWallFlash: Record<WallId, number[]>;

  // Shared Telemetry & Sparks
  sparks: Spark[];
  bitA: boolean;
  bitB: boolean;
  logicOut: boolean;
  loopProgress01: number;
  capturedCount: number;
  beatPosition: number;
  simTimeSec: number;
}

interface RawTrigger {
  pitchNorm: number;
  octaveOffset?: number;
  velMod: number;
  accentHint: boolean;
  glideHint: boolean;
  ratchetHint: number;
  bitA: boolean;
  bitB: boolean;
  sparkX: number;
  sparkY: number;
}

const TWO_PI = Math.PI * 2;

const FIXED_DT = 1 / 120;

export class PhysicsSequencerEngine {
  private nextEventId = 1;
  private beatPosition = 0;
  private simTimeSec = 0;
  private simAccum = 0;
  private stepAccumBeats = 0;
  private stepCounter = 0;
  private prevLogicState = false;
  private rngState = 0x5e01e45;

  // Cached lookahead preview state & reusable scratch simulator
  private lookaheadScratch: PhysicsSequencerEngine | null = null;
  private cachedUpcoming: MidiNoteEvent[] = [];
  private lastLookaheadSimTime = -10;
  private lastLookaheadParams: SeqLensParams | null = null;
  private lookaheadDirty = true;
  private readonly physScalars: PhysicsScalars = { gravity: 0.58, friction: 0.2, chaos: 0.34 };
  private readonly waveAcc = new Float64Array(16);
  private readonly tickTriggersBuf: RawTrigger[] = [];

  // Loop capture state
  private recordedHistory: (CapturedLoopEvent & { absBeat: number })[] = [];
  private frozenLoop: CapturedLoopEvent[] = [];
  private frozenLengthBeats = 8;
  private isFrozen = false;

  // Engine internal states
  private reneX = 0.34;
  private reneY = 0.42;
  private reneVx = 0.56;
  private reneVy = 0.41;
  private reneLastCell = -1;
  private reneTrail: TrailPoint[] = [];

  private gridPitch: number[] = Array.from({ length: 16 }, (_, i) => ((i * 5 + 3) % 16) / 15);
  private gridFlash: number[] = new Array(16).fill(0);

  private marbles: MarbleBody[] = [];
  private marblesMemory: number[] = Array.from({ length: 16 }, (_, i) => ((i * 7 + 2) % 16) / 15);
  private marblesMemIdx = 0;
  private marblesBinsFlash: number[] = new Array(16).fill(0);

  private turingReg = 0xb4a9;
  private turingAngle = 0;
  private turingOmega = 2.0;
  private turingFlipFlash = 0;

  private theta1 = 1.72;
  private theta2 = 2.24;
  private omega1 = 0.52;
  private omega2 = -0.68;
  private lastCrossSign = 1;
  private pendulumTrail: TrailPoint[] = [];

  private attractors = [
    { x: 0.22, y: 0.28, flash: 0 },
    { x: 0.5, y: 0.2, flash: 0 },
    { x: 0.78, y: 0.3, flash: 0 },
    { x: 0.28, y: 0.74, flash: 0 },
    { x: 0.72, y: 0.72, flash: 0 },
    { x: 0.5, y: 0.52, flash: 0 },
  ];
  private boids: MarbleBody[] = [];

  private sqPos = [0.14, 0.38, 0.65, 0.86];
  private sqVel = [0.64, -0.78, 0.51, -0.69];
  private sqFlash = [0, 0, 0, 0];

  private waveHeight = new Array(16).fill(0);
  private waveVel = new Array(16).fill(0);

  private hapaxPhaseA = 0;
  private hapaxPhaseB = 1.25;
  private hapaxNodes: { x: number; y: number }[] = Array.from({ length: 14 }, () => ({ x: 0.5, y: 0.5 }));

  private gearAngles = [0, 0.4, 0.9];
  private gearPulses = [5, 7, 11];
  private gearFlash = [0, 0, 0];
  private t1Step = 0;

  private markovNode = 0;
  private markovTarget = 3;
  private markovLerp = 0;
  private markovWeights = [0.9, 0.5, 0.75, 0.4, 0.85, 0.55, 0.65, 0.7];

  private ricochetBalls: MarbleBody[] = [];
  private ricochetWallFlash: Record<WallId, number[]> = {
    top: new Array(16).fill(0),
    right: new Array(16).fill(0),
    bottom: new Array(16).fill(0),
    left: new Array(16).fill(0),
  };
  private pendingRicochetHits: RawTrigger[] = [];

  private sparks: Spark[] = [];
  private lastBitA = false;
  private lastBitB = false;
  private lastLogicOut = false;
  private pendingCollision: RawTrigger | null = null;
  private lastSampled: Partial<Record<RangeableParamKey, number>> = {};
  private stepBpmSample = 118;
  private stepSpeedSample = 1.0;
  private stepGravitySample = 0.58;
  private stepFrictionSample = 0.2;
  private stepChaosSample = 0.34;
  private sampleCycleTimer = 0;

  public getLastSampledValues(): Partial<Record<RangeableParamKey, number>> {
    return this.lastSampled;
  }

  constructor() {
    this.reset();
  }

  public reset(): void {
    this.marbles = Array.from({ length: 6 }, (_, i) => ({
      x: 0.22 + i * 0.11,
      y: 0.08 + (i % 3) * 0.14,
      vx: (i % 2 === 0 ? 1 : -1) * 0.18,
      vy: 0.1 + i * 0.04,
      energy: 0.8,
      radius: 0.024,
      trail: [],
    }));

    this.boids = Array.from({ length: 8 }, (_, i) => ({
      x: 0.18 + (i / 8) * 0.64,
      y: 0.22 + ((i * 37) % 100) / 160,
      vx: (i % 2 === 0 ? 0.24 : -0.22),
      vy: (i % 3 === 0 ? 0.2 : -0.18),
      energy: 0.6,
      radius: 0.02,
      trail: [],
    }));

    this.ricochetBalls = [
      { x: 0.34, y: 0.38, vx: 0.58, vy: -0.44, energy: 0.9, radius: 0.022, trail: [] },
      { x: 0.66, y: 0.54, vx: -0.46, vy: 0.52, energy: 0.85, radius: 0.022, trail: [] },
      { x: 0.50, y: 0.32, vx: 0.36, vy: 0.61, energy: 0.8, radius: 0.022, trail: [] },
    ];
    this.ricochetWallFlash = {
      top: new Array(16).fill(0),
      right: new Array(16).fill(0),
      bottom: new Array(16).fill(0),
      left: new Array(16).fill(0),
    };
    this.pendingRicochetHits = [];

    this.waveHeight.fill(0);
    this.waveVel.fill(0);
    this.waveVel[5] = 2.4;
    this.waveVel[10] = -2.1;
    this.sparks = [];
    this.reneTrail = [];
    this.pendulumTrail = [];
    this.recordedHistory = [];
    this.frozenLoop = [];
    this.isFrozen = false;
    this.simTimeSec = 0;
    this.simAccum = 0;
    this.beatPosition = 0;
    this.stepAccumBeats = 0;
    this.stepCounter = 0;
    this.prevLogicState = false;
    this.pendingCollision = null;
    this.rngState = 0x5e01e45;
    this.sampleCycleTimer = 0;
    this.cachedUpcoming = [];
    this.lookaheadDirty = true;
  }

  private nextRandom(): number {
    let x = this.rngState | 0;
    x ^= x << 13;
    x ^= x >>> 17;
    x ^= x << 5;
    this.rngState = x === 0 ? 0x5e01e45 : x;
    return (this.rngState >>> 0) / 4294967296;
  }

  public clearLoopBuffer(): void {
    this.recordedHistory = [];
    this.frozenLoop = [];
    this.lookaheadDirty = true;
  }

  public setBeatPosition(beat: number): void {
    this.beatPosition = Math.max(0, beat);
    this.stepAccumBeats = 0;
    this.cachedUpcoming = [];
    this.lookaheadDirty = true;
  }

  public syncFreezeState(shouldFreeze: boolean, loopBars: number): void {
    if (shouldFreeze === this.isFrozen) return;
    this.lookaheadDirty = true;
    if (shouldFreeze) {
      this.frozenLengthBeats = Math.max(1, loopBars * 4);
      const windowStart = this.beatPosition - this.frozenLengthBeats;
      this.frozenLoop = this.recordedHistory
        .filter((e) => e.absBeat >= windowStart && e.absBeat <= this.beatPosition)
        .map((e) => ({
          beatOffset: ((e.absBeat - windowStart) % this.frozenLengthBeats + this.frozenLengthBeats) % this.frozenLengthBeats,
          midiNote: e.midiNote,
          velocity: e.velocity,
          durationBeats: e.durationBeats,
          gatePct: e.gatePct,
          ratchets: e.ratchets,
          glide: e.glide,
          accent: e.accent,
        }))
        .sort((a, b) => a.beatOffset - b.beatOffset);
      this.isFrozen = true;
    } else {
      this.isFrozen = false;
    }
  }

  public injectImpulse(
    engine: SeqLensParams['engine'],
    normX: number,
    normY: number,
    isClick = true
  ): void {
    const cx = Math.max(0.05, Math.min(0.95, normX));
    const cy = Math.max(0.05, Math.min(0.95, normY));
    if (isClick || Math.random() < 0.35) {
      this.spawnSparks(cx, cy, isClick ? 8 : 3, '#fbbf24');
    }
    this.lookaheadDirty = true;

    const clamp = (v: number, lo: number, hi: number) => Math.max(lo, Math.min(hi, v));

    switch (engine) {
      case 'rene-cartesian': {
        const gain = isClick ? 2.4 : 0.75;
        this.reneVx = clamp(this.reneVx + (cx - this.reneX) * gain, -2.6, 2.6);
        this.reneVy = clamp(this.reneVy + (cy - this.reneY) * gain, -2.6, 2.6);
        break;
      }
      case 'marbles-gravity': {
        if (!isClick) break;
        const m = this.marbles[this.stepCounter % this.marbles.length];
        m.x = cx;
        m.y = Math.min(0.45, cy);
        m.vx = clamp((cx - 0.5) * 1.4, -1.2, 1.2);
        m.vy = 0.22;
        m.energy = 1;
        break;
      }
      case 'turing-orbit': {
        this.turingOmega = clamp(this.turingOmega + (cx - 0.5) * (isClick ? 5.5 : 0.8), -10, 10);
        if (isClick) {
          const angle = Math.atan2(cy - 0.5, cx - 0.5) - this.turingAngle;
          const normAngle = ((angle % TWO_PI) + TWO_PI) % TWO_PI;
          const bitIdx = Math.floor((normAngle / TWO_PI) * 16) & 15;
          this.turingReg ^= 1 << bitIdx;
          this.turingFlipFlash = 1;
        }
        break;
      }
      case 'rozeta-pendulum': {
        const gain = isClick ? 4.2 : 0.9;
        this.omega1 = clamp(this.omega1 + (cx - 0.5) * gain, -9, 9);
        this.omega2 = clamp(this.omega2 + (cy - 0.5) * gain * 1.15, -10.5, 10.5);
        break;
      }
      case 'wotja-drift': {
        const gain = isClick ? 1.4 : 0.45;
        this.boids.forEach((b) => {
          b.vx = clamp(b.vx + (cx - b.x) * gain, -2.2, 2.2);
          b.vy = clamp(b.vy + (cy - b.y) * gain, -2.2, 2.2);
        });
        break;
      }
      case 'sq64-kinetic': {
        if (!isClick) break;
        const lane = Math.max(0, Math.min(3, Math.floor(cy * 4)));
        const nextSign = this.sqVel[lane] >= 0 ? -1 : 1;
        const nextMag = clamp(Math.abs(this.sqVel[lane]) * 1.12, 0.48, 1.35);
        this.sqVel[lane] = nextSign * nextMag;
        this.sqFlash[lane] = 1;
        break;
      }
      case 'play-chance-grid': {
        const col = Math.max(0, Math.min(3, Math.floor(cx * 4)));
        const row = Math.max(0, Math.min(3, Math.floor(cy * 4)));
        const idx = row * 4 + col;
        this.waveVel[idx] = clamp(this.waveVel[idx] + (isClick ? 3.2 : 1.1), -6.5, 6.5);
        this.gridFlash[idx] = 0.85;
        break;
      }
      case 'hapax-vector': {
        const scale = isClick ? 0.85 : 0.16;
        this.hapaxPhaseA = (this.hapaxPhaseA + (cx - 0.5) * Math.PI * scale + TWO_PI) % TWO_PI;
        this.hapaxPhaseB = (this.hapaxPhaseB + (cy - 0.5) * Math.PI * scale + TWO_PI) % TWO_PI;
        break;
      }
      case 't1-euclidean': {
        this.gearPulses[0] = Math.max(2, Math.min(13, Math.round(cx * 11) + 2));
        this.gearPulses[1] = Math.max(3, Math.min(15, Math.round(cy * 12) + 3));
        this.gearFlash[0] = 0.9;
        this.gearFlash[1] = 0.9;
        break;
      }
      case 'stochas-markov': {
        let bestNode = 0;
        let bestDist = Infinity;
        for (let i = 0; i < 8; i++) {
          const a = (i / 8) * TWO_PI - Math.PI * 0.5;
          const nx = 0.5 + Math.cos(a) * 0.34;
          const ny = 0.5 + Math.sin(a) * 0.34;
          const d = Math.hypot(cx - nx, cy - ny);
          if (d < bestDist) {
            bestDist = d;
            bestNode = i;
          }
        }
        this.markovTarget = bestNode;
        if (isClick) {
          this.markovLerp = 0;
        }
        break;
      }
      case 'ricochet-chamber': {
        const gain = isClick ? 0.85 : 0.28;
        this.ricochetBalls.forEach((b, idx) => {
          const dx = cx - b.x;
          const dy = cy - b.y;
          const dist = Math.max(0.08, Math.hypot(dx, dy));
          const boost = idx === 0 ? gain : gain * 0.7;
          b.vx = clamp(b.vx + (dx / dist) * boost, -1.4, 1.4);
          b.vy = clamp(b.vy + (dy / dist) * boost, -1.4, 1.4);
          b.energy = 1;
        });
        break;
      }
    }
  }

  private spawnSparks(x: number, y: number, count: number, color: string): void {
    for (let i = 0; i < count; i++) {
      const a = Math.random() * TWO_PI;
      const spd = 0.08 + Math.random() * 0.35;
      this.sparks.push({
        x,
        y,
        vx: Math.cos(a) * spd,
        vy: Math.sin(a) * spd,
        life: 1.0,
        color,
      });
    }
    if (this.sparks.length > 70) {
      this.sparks.splice(0, this.sparks.length - 70);
    }
  }

  private applyBooleanLogic(
    bitA: boolean,
    bitB: boolean,
    mode: LogicGateMode,
    gateType: GateTriggerType
  ): { fire: boolean; hold: boolean } {
    let gate = bitA;
    if (mode === 'AND') gate = bitA && bitB;
    else if (mode === 'OR') gate = bitA || bitB;
    else if (mode === 'XOR') gate = bitA !== bitB;

    let fire = false;
    let hold = false;
    if (gateType === 'Single') {
      fire = gate && !this.prevLogicState;
    } else if (gateType === 'Multiple') {
      fire = gate;
    } else {
      fire = gate && !this.prevLogicState;
      hold = gate && this.prevLogicState;
    }

    this.prevLogicState = gate;
    this.lastBitA = bitA;
    this.lastBitB = bitB;
    this.lastLogicOut = fire;
    return { fire, hold };
  }

  public advance(dtSeconds: number, isPlaying: boolean, params: SeqLensParams): MidiNoteEvent[] {
    const dt = Math.min(0.04, Math.max(0.001, dtSeconds));
    const emitted: MidiNoteEvent[] = [];

    // Always animate spark decay smoothly
    for (let i = this.sparks.length - 1; i >= 0; i--) {
      const s = this.sparks[i];
      s.x += s.vx * dt;
      s.y += s.vy * dt;
      s.life -= dt * 2.6;
      if (s.life <= 0) this.sparks.splice(i, 1);
    }

    for (let i = 0; i < 16; i++) {
      this.gridFlash[i] = Math.max(0, this.gridFlash[i] - dt * 3.0);
      this.marblesBinsFlash[i] = Math.max(0, this.marblesBinsFlash[i] - dt * 3.2);
      this.ricochetWallFlash.top[i] = Math.max(0, this.ricochetWallFlash.top[i] - dt * 3.4);
      this.ricochetWallFlash.right[i] = Math.max(0, this.ricochetWallFlash.right[i] - dt * 3.4);
      this.ricochetWallFlash.bottom[i] = Math.max(0, this.ricochetWallFlash.bottom[i] - dt * 3.4);
      this.ricochetWallFlash.left[i] = Math.max(0, this.ricochetWallFlash.left[i] - dt * 3.4);
    }
    for (let i = 0; i < 4; i++) this.sqFlash[i] = Math.max(0, this.sqFlash[i] - dt * 3.4);
    for (let i = 0; i < 3; i++) this.gearFlash[i] = Math.max(0, this.gearFlash[i] - dt * 3.4);
    this.attractors.forEach((a) => (a.flash = Math.max(0, a.flash - dt * 2.6)));
    this.turingFlipFlash = Math.max(0, this.turingFlipFlash - dt * 4.0);

    if (!isPlaying) return emitted;

    this.syncFreezeState(params.loopFrozen, params.loopBars);

    this.simTimeSec += dt;
    this.simAccum += dt;
    const nowMs = performance.now();

    while (this.simAccum >= FIXED_DT) {
      this.simAccum -= FIXED_DT;
      const tickTimeSec = this.simTimeSec - this.simAccum;
      this.stepFixedTick(FIXED_DT, params, emitted, tickTimeSec, nowMs, true);
    }

    return emitted;
  }

  private stepFixedTick(
    dt: number,
    params: SeqLensParams,
    emitted: MidiNoteEvent[],
    tickTimeSec: number,
    nowMs: number,
    isLive: boolean
  ): void {
    const rand = () => this.nextRandom();

    // Refresh continuous clock & physics range samples smoothly every ~180ms or on clock ticks
    this.sampleCycleTimer += dt;
    const refreshContinuous = this.sampleCycleTimer >= 0.18 || this.lastSampled.bpm === undefined;
    if (refreshContinuous) {
      this.sampleCycleTimer = 0;
      this.stepBpmSample = sampleParamValue(params, 'bpm', false, rand);
      this.stepSpeedSample = sampleParamValue(params, 'speedMult', false, rand);
      this.stepGravitySample = sampleParamValue(params, 'gravity', false, rand);
      this.stepFrictionSample = sampleParamValue(params, 'friction', false, rand);
      this.stepChaosSample = sampleParamValue(params, 'chaos', false, rand);
      if (isLive) {
        this.lastSampled.bpm = this.stepBpmSample;
        this.lastSampled.speedMult = this.stepSpeedSample;
        this.lastSampled.gravity = this.stepGravitySample;
        this.lastSampled.friction = this.stepFrictionSample;
        this.lastSampled.chaos = this.stepChaosSample;
      }
    }

    const activeBpm = params.paramRanges.bpm !== undefined ? this.stepBpmSample : params.bpm;
    const activeSpeed = params.paramRanges.speedMult !== undefined ? this.stepSpeedSample : params.speedMult;
    this.physScalars.gravity = params.paramRanges.gravity !== undefined ? this.stepGravitySample : params.gravity;
    this.physScalars.friction = params.paramRanges.friction !== undefined ? this.stepFrictionSample : params.friction;
    this.physScalars.chaos = params.paramRanges.chaos !== undefined ? this.stepChaosSample : params.chaos;

    const effBpm = params.syncToDaw ? activeBpm : activeBpm * activeSpeed;
    const beatsPerSec = effBpm / 60;
    const dtBeats = dt * beatsPerSec;
    const prevBeat = this.beatPosition;
    this.beatPosition += dtBeats;

    const physicsDt = dt * (params.syncToDaw ? activeSpeed : activeSpeed * 1.15);
    this.stepActivePhysics(physicsDt, params, this.physScalars, isLive);

    const durationBeats = DURATION_BEATS_MAP[params.duration] ?? 0.25;

    if (this.isFrozen && this.frozenLoop.length > 0) {
      const len = this.frozenLengthBeats;
      const prevPhase = ((prevBeat % len) + len) % len;
      const currPhase = ((this.beatPosition % len) + len) % len;
      const wrapped = currPhase < prevPhase;

      // Apply Evolution/Mutation across frozen loop cycles
      if (wrapped && params.mutationRate > 0.005) {
        for (const ev of this.frozenLoop) {
          if (this.nextRandom() < params.mutationRate * 0.45) {
            const rBaseOct = sampleParamValue(params, 'baseOctave', true, rand);
            const rOctSpan = sampleParamValue(params, 'octaveRange', true, rand);
            const rNoteCnt = sampleParamValue(params, 'noteCount', true, rand);
            const norm = Math.max(
              0,
              Math.min(
                1,
                (ev.midiNote - rBaseOct * 12) / Math.max(12, rOctSpan * 12) +
                  (this.nextRandom() - 0.5) * 0.3
              )
            );
            const mutHarmony = resolveActiveHarmony(
              params.chordFollowEnabled,
              params.chords,
              params.chordGridBars,
              params.chordMatchMode,
              this.beatPosition,
              params.rootNote,
              params.scale
            );
            ev.midiNote = quantizeNormalizedPitch(
              norm,
              mutHarmony.rootSemitone,
              mutHarmony.scaleId,
              rBaseOct,
              rOctSpan,
              rNoteCnt,
              mutHarmony.intervals
            );
            ev.velocity = Math.max(24, Math.min(127, ev.velocity + Math.round((this.nextRandom() - 0.5) * 28)));
          }
        }
      }

      for (const ev of this.frozenLoop) {
        const hit = wrapped
          ? ev.beatOffset > prevPhase || ev.beatOffset <= currPhase
          : ev.beatOffset > prevPhase && ev.beatOffset <= currPhase;
        if (hit) {
          const sampledGate = sampleParamValue(params, 'gateLengthPct', false, rand);
          if (isLive) this.lastSampled.gateLengthPct = sampledGate;
          const durSec = ev.durationBeats / beatsPerSec;
          emitted.push({
            id: this.nextEventId++,
            timestampMs: nowMs,
            simTimeSec: tickTimeSec,
            beatPosition: this.beatPosition,
            midiNote: ev.midiNote,
            noteName: midiToNoteName(ev.midiNote),
            velocity: ev.velocity,
            durationSec: durSec,
            gatePct: sampledGate,
            ratchets: ev.ratchets,
            glide: ev.glide,
            accent: ev.accent,
            fromLoop: true,
            isUpcoming: !isLive,
          });
        }
      }
      return;
    }

    // Live generative physics mode
    this.stepAccumBeats += dtBeats * (params.syncToDaw ? activeSpeed : 1.0);
    const clockTick = this.stepAccumBeats >= durationBeats;
    if (clockTick) {
      this.stepAccumBeats = this.stepAccumBeats % durationBeats;
      // Re-roll clock & physics ranges on every step boundary
      this.stepBpmSample = sampleParamValue(params, 'bpm', false, rand);
      this.stepSpeedSample = sampleParamValue(params, 'speedMult', false, rand);
      this.stepGravitySample = sampleParamValue(params, 'gravity', false, rand);
      this.stepFrictionSample = sampleParamValue(params, 'friction', false, rand);
      this.stepChaosSample = sampleParamValue(params, 'chaos', false, rand);
      if (isLive) {
        this.lastSampled.bpm = this.stepBpmSample;
        this.lastSampled.speedMult = this.stepSpeedSample;
        this.lastSampled.gravity = this.stepGravitySample;
        this.lastSampled.friction = this.stepFrictionSample;
        this.lastSampled.chaos = this.stepChaosSample;
      }
    }

    this.tickTriggersBuf.length = 0;
    if (params.engine === 'ricochet-chamber') {
      for (let i = 0; i < this.pendingRicochetHits.length; i++) {
        this.tickTriggersBuf.push(this.pendingRicochetHits[i]);
      }
      this.pendingRicochetHits.length = 0;
      this.pendingCollision = null;
    } else {
      const raw = this.evaluateEngineTrigger(params, this.physScalars, clockTick, isLive);
      if (raw) this.tickTriggersBuf.push(raw);
    }

    for (let tIdx = 0; tIdx < this.tickTriggersBuf.length; tIdx++) {
      const raw = this.tickTriggersBuf[tIdx];
      const logic = this.applyBooleanLogic(raw.bitA, raw.bitB, params.logicMode, params.gateType);
      if (logic.fire) {
        // Sample random values inside any active Pitch & Articulation ranges for this note
        const effNoteCount = sampleParamValue(params, 'noteCount', true, rand);
        const effBaseOct = sampleParamValue(params, 'baseOctave', true, rand);
        const effOctSpan = sampleParamValue(params, 'octaveRange', true, rand);
        const effGatePct = sampleParamValue(params, 'gateLengthPct', false, rand);
        const effVelBase = sampleParamValue(params, 'velocityBase', true, rand);
        const effVelVar = sampleParamValue(params, 'velocityVariety', false, rand);
        const effRatchetProb = sampleParamValue(params, 'ratchetProb', false, rand);
        const effGlideAmt = sampleParamValue(params, 'glideAmount', false, rand);

        if (isLive) {
          this.lastSampled.noteCount = effNoteCount;
          this.lastSampled.baseOctave = effBaseOct;
          this.lastSampled.octaveRange = effOctSpan;
          this.lastSampled.gateLengthPct = effGatePct;
          this.lastSampled.velocityBase = effVelBase;
          this.lastSampled.velocityVariety = effVelVar;
          this.lastSampled.ratchetProb = effRatchetProb;
          this.lastSampled.glideAmount = effGlideAmt;
        }

        const shiftedBaseOct = Math.max(1, Math.min(6, effBaseOct + (raw.octaveOffset ?? 0)));
        const harmony = resolveActiveHarmony(
          params.chordFollowEnabled,
          params.chords,
          params.chordGridBars,
          params.chordMatchMode,
          this.beatPosition,
          params.rootNote,
          params.scale
        );
        const midiNote = quantizeNormalizedPitch(
          raw.pitchNorm,
          harmony.rootSemitone,
          harmony.scaleId,
          shiftedBaseOct,
          effOctSpan,
          effNoteCount,
          harmony.intervals
        );

        let velocity = effVelBase;
        if (params.accentMode) {
          velocity = raw.accentHint
            ? Math.min(127, effVelBase + 26)
            : Math.max(24, Math.round(effVelBase * 0.66));
        } else {
          const humanize = (this.nextRandom() * 2 - 1) * effVelVar * 48;
          velocity = Math.max(18, Math.min(127, Math.round(effVelBase + humanize + raw.velMod * 36)));
        }

        let ratchets = 1;
        if (params.ratchetCount > 1 && this.nextRandom() < effRatchetProb) {
          ratchets = params.ratchetCount;
        } else if (raw.ratchetHint > 1 && params.ratchetCount > 1) {
          ratchets = Math.min(params.ratchetCount, raw.ratchetHint);
        }

        const glide =
          logic.hold ||
          raw.glideHint ||
          (effGlideAmt > 0.04 && this.nextRandom() < effGlideAmt);

        const durSec = durationBeats / beatsPerSec;
        const noteEvent: MidiNoteEvent = {
          id: this.nextEventId++,
          timestampMs: nowMs,
          simTimeSec: tickTimeSec,
          beatPosition: this.beatPosition,
          midiNote,
          noteName: midiToNoteName(midiNote),
          velocity,
          durationSec: durSec,
          gatePct: glide ? Math.max(110, effGatePct) : effGatePct,
          ratchets,
          glide,
          accent: raw.accentHint,
          fromLoop: false,
          isUpcoming: !isLive,
        };

        emitted.push(noteEvent);

        if (isLive) {
          this.spawnSparks(raw.sparkX, raw.sparkY, raw.accentHint ? 10 : 5, glide ? '#5eead4' : '#f59e0b');

          // Record into rolling Loop Capture history (keep last 32 beats)
          this.recordedHistory.push({
            absBeat: this.beatPosition,
            beatOffset: 0,
            midiNote,
            velocity,
            durationBeats,
            gatePct: noteEvent.gatePct,
            ratchets,
            glide,
            accent: raw.accentHint,
          });
          const cutoff = this.beatPosition - 36;
          while (this.recordedHistory.length > 0 && this.recordedHistory[0].absBeat < cutoff) {
            this.recordedHistory.shift();
          }
        }
      }
    }
  }

  private copySimStateTo(c: PhysicsSequencerEngine): void {
    c.beatPosition = this.beatPosition;
    c.simTimeSec = this.simTimeSec;
    c.simAccum = this.simAccum;
    c.stepAccumBeats = this.stepAccumBeats;
    c.stepCounter = this.stepCounter;
    c.prevLogicState = this.prevLogicState;
    c.rngState = this.rngState;
    c.isFrozen = this.isFrozen;
    c.frozenLengthBeats = this.frozenLengthBeats;

    c.frozenLoop.length = this.frozenLoop.length;
    for (let i = 0; i < this.frozenLoop.length; i++) {
      const src = this.frozenLoop[i];
      const dst = c.frozenLoop[i];
      if (dst) {
        dst.beatOffset = src.beatOffset;
        dst.midiNote = src.midiNote;
        dst.velocity = src.velocity;
        dst.durationBeats = src.durationBeats;
        dst.gatePct = src.gatePct;
        dst.ratchets = src.ratchets;
        dst.glide = src.glide;
        dst.accent = src.accent;
      } else {
        c.frozenLoop[i] = { ...src };
      }
    }

    c.reneX = this.reneX;
    c.reneY = this.reneY;
    c.reneVx = this.reneVx;
    c.reneVy = this.reneVy;
    c.reneLastCell = this.reneLastCell;

    for (let i = 0; i < 16; i++) {
      c.gridPitch[i] = this.gridPitch[i];
      c.marblesMemory[i] = this.marblesMemory[i];
      c.waveHeight[i] = this.waveHeight[i];
      c.waveVel[i] = this.waveVel[i];
    }

    const copyBodies = (srcList: MarbleBody[], dstList: MarbleBody[]) => {
      dstList.length = srcList.length;
      for (let i = 0; i < srcList.length; i++) {
        const s = srcList[i];
        const d = dstList[i];
        if (d) {
          d.x = s.x;
          d.y = s.y;
          d.vx = s.vx;
          d.vy = s.vy;
          d.energy = s.energy;
          d.radius = s.radius;
          d.trail.length = 0;
        } else {
          dstList[i] = { x: s.x, y: s.y, vx: s.vx, vy: s.vy, energy: s.energy, radius: s.radius, trail: [] };
        }
      }
    };

    copyBodies(this.marbles, c.marbles);
    c.marblesMemIdx = this.marblesMemIdx;

    c.turingReg = this.turingReg;
    c.turingAngle = this.turingAngle;
    c.turingOmega = this.turingOmega;

    c.theta1 = this.theta1;
    c.theta2 = this.theta2;
    c.omega1 = this.omega1;
    c.omega2 = this.omega2;
    c.lastCrossSign = this.lastCrossSign;

    for (let i = 0; i < this.attractors.length; i++) {
      c.attractors[i].x = this.attractors[i].x;
      c.attractors[i].y = this.attractors[i].y;
      c.attractors[i].flash = this.attractors[i].flash;
    }
    copyBodies(this.boids, c.boids);

    for (let i = 0; i < 4; i++) {
      c.sqPos[i] = this.sqPos[i];
      c.sqVel[i] = this.sqVel[i];
    }

    c.hapaxPhaseA = this.hapaxPhaseA;
    c.hapaxPhaseB = this.hapaxPhaseB;
    for (let i = 0; i < this.hapaxNodes.length; i++) {
      c.hapaxNodes[i].x = this.hapaxNodes[i].x;
      c.hapaxNodes[i].y = this.hapaxNodes[i].y;
    }

    for (let i = 0; i < 3; i++) {
      c.gearAngles[i] = this.gearAngles[i];
      c.gearPulses[i] = this.gearPulses[i];
    }
    c.t1Step = this.t1Step;

    c.markovNode = this.markovNode;
    c.markovTarget = this.markovTarget;
    c.markovLerp = this.markovLerp;
    for (let i = 0; i < this.markovWeights.length; i++) {
      c.markovWeights[i] = this.markovWeights[i];
    }

    copyBodies(this.ricochetBalls, c.ricochetBalls);
    c.pendingRicochetHits.length = this.pendingRicochetHits.length;
    for (let i = 0; i < this.pendingRicochetHits.length; i++) {
      c.pendingRicochetHits[i] = { ...this.pendingRicochetHits[i] };
    }

    c.pendingCollision = this.pendingCollision ? { ...this.pendingCollision } : null;
    c.stepBpmSample = this.stepBpmSample;
    c.stepSpeedSample = this.stepSpeedSample;
    c.stepGravitySample = this.stepGravitySample;
    c.stepFrictionSample = this.stepFrictionSample;
    c.stepChaosSample = this.stepChaosSample;
    c.sampleCycleTimer = this.sampleCycleTimer;
    c.lastSampled = this.lastSampled;
  }

  public getUpcomingEvents(horizonSec: number, params: SeqLensParams): MidiNoteEvent[] {
    const needsRefresh =
      this.lookaheadDirty ||
      this.lastLookaheadParams !== params ||
      this.simTimeSec - this.lastLookaheadSimTime >= 0.14;

    if (!needsRefresh) {
      return this.cachedUpcoming;
    }

    if (!this.lookaheadScratch) {
      this.lookaheadScratch = new PhysicsSequencerEngine();
    }
    const clone = this.lookaheadScratch;
    this.copySimStateTo(clone);
    clone.syncFreezeState(params.loopFrozen, params.loopBars);

    const predicted: MidiNoteEvent[] = [];
    const targetTime = this.simTimeSec + horizonSec + 0.25;
    let simTime = this.simTimeSec;
    let accum = this.simAccum;
    const nowMs = performance.now();

    while (simTime < targetTime && predicted.length < 72) {
      simTime += FIXED_DT;
      accum += FIXED_DT;
      while (accum >= FIXED_DT) {
        accum -= FIXED_DT;
        const tickTimeSec = simTime - accum;
        clone.stepFixedTick(FIXED_DT, params, predicted, tickTimeSec, nowMs, false);
      }
    }

    // Apply Monophonic visual choking across consecutive upcoming events
    if (params.voicingMode === 'monophonic' && predicted.length > 1) {
      for (let i = 1; i < predicted.length; i++) {
        applyMonophonicChoke(predicted[i - 1], predicted[i].simTimeSec);
      }
    }

    this.cachedUpcoming = predicted;
    this.lastLookaheadSimTime = this.simTimeSec;
    this.lastLookaheadParams = params;
    this.lookaheadDirty = false;
    return this.cachedUpcoming;
  }

  private stepActivePhysics(dt: number, p: SeqLensParams, phys: PhysicsScalars, isLive: boolean): void {
    switch (p.engine) {
      case 'rene-cartesian': {
        const kSpring = 1.6 + phys.gravity * 4.2;
        const damp = 0.14 + phys.friction * 1.8;
        const dx = 0.5 - this.reneX;
        const dy = 0.5 - this.reneY;
        const ax = dx * kSpring - dy * (1.2 + phys.chaos * 2.8) - this.reneVx * damp;
        const ay = dy * kSpring + dx * (1.2 + phys.chaos * 2.8) - this.reneVy * damp;
        this.reneVx += ax * dt;
        this.reneVy += ay * dt;

        const speed = Math.hypot(this.reneVx, this.reneVy);
        const minSpd = 0.38 + phys.gravity * 0.72;
        if (speed < minSpd && speed > 0.0001) {
          this.reneVx = (this.reneVx / speed) * minSpd;
          this.reneVy = (this.reneVy / speed) * minSpd;
        }

        this.reneX += this.reneVx * dt;
        this.reneY += this.reneVy * dt;

        if (this.reneX < 0.05 || this.reneX > 0.95) {
          this.reneVx = -this.reneVx * 0.94;
          this.reneX = Math.max(0.05, Math.min(0.95, this.reneX));
        }
        if (this.reneY < 0.05 || this.reneY > 0.95) {
          this.reneVy = -this.reneVy * 0.94;
          this.reneY = Math.max(0.05, Math.min(0.95, this.reneY));
        }

        if (isLive) {
          this.reneTrail.push({ x: this.reneX, y: this.reneY, alpha: 1 });
          if (this.reneTrail.length > 36) this.reneTrail.shift();
          this.reneTrail.forEach((t) => (t.alpha *= 0.94));
        }

        const col = Math.max(0, Math.min(3, Math.floor(this.reneX * 4)));
        const row = Math.max(0, Math.min(3, Math.floor(this.reneY * 4)));
        const cell = row * 4 + col;
        if (cell !== this.reneLastCell) {
          this.reneLastCell = cell;
          this.gridFlash[cell] = 1.0;
          this.pendingCollision = {
            pitchNorm: this.gridPitch[cell],
            velMod: Math.max(-0.3, Math.min(0.45, speed - 0.65)),
            accentHint: col === row,
            glideHint: speed > 0.95,
            ratchetHint: 1,
            bitA: true,
            bitB: (col + row) % 2 === 0,
            sparkX: this.reneX,
            sparkY: this.reneY,
          };
        }
        break;
      }

      case 'marbles-gravity': {
        const grav = 0.85 + phys.gravity * 2.8;
        const bounce = Math.max(0.35, Math.min(0.92, 0.88 - phys.friction * 0.45));
        for (const m of this.marbles) {
          m.vy += grav * dt;
          m.vx += (phys.chaos - 0.5) * 0.45 * dt;
          m.x += m.vx * dt;
          m.y += m.vy * dt;
          m.energy = Math.max(0.2, m.energy - dt * 1.4);

          if (isLive) {
            m.trail.push({ x: m.x, y: m.y, alpha: 1 });
            if (m.trail.length > 14) m.trail.shift();
            m.trail.forEach((t) => (t.alpha *= 0.88));
          }

          // Galton peg board collisions (4 staggered rows)
          for (let row = 0; row < 4; row++) {
            const py = 0.22 + row * 0.175;
            const pegs = 4 + (row % 2);
            for (let col = 0; col < pegs; col++) {
              const px = (col + 0.5) / pegs;
              const dx = m.x - px;
              const dy = m.y - py;
              const dist = Math.hypot(dx, dy);
              if (dist < 0.048 && dist > 0.0001) {
                const nx = dx / dist;
                const ny = dy / dist;
                const dot = m.vx * nx + m.vy * ny;
                m.vx = (m.vx - 2 * dot * nx) * bounce + (this.nextRandom() - 0.5) * phys.chaos * 0.5;
                m.vy = (m.vy - 2 * dot * ny) * bounce;
                m.x = px + nx * 0.052;
                m.y = py + ny * 0.052;
                m.energy = 1;
                if (isLive) this.spawnSparks(px, py, 3, '#fcd34d');
              }
            }
          }

          if (m.x < 0.05 || m.x > 0.95) {
            m.vx = -m.vx * bounce;
            m.x = Math.max(0.05, Math.min(0.95, m.x));
          }

          if (m.y >= 0.92) {
            const bin = Math.max(0, Math.min(15, Math.floor(m.x * 16)));
            if (isLive) this.marblesBinsFlash[bin] = 1.0;
            this.pendingCollision = {
              pitchNorm: this.marblesMemory[bin],
              velMod: Math.max(-0.25, Math.min(0.45, Math.abs(m.vy) * 0.32 - 0.1)),
              accentHint: Math.abs(m.vy) > 1.05,
              glideHint: phys.chaos > 0.6 && bin % 3 === 0,
              ratchetHint: 1,
              bitA: true,
              bitB: bin % 2 === 0,
              sparkX: m.x,
              sparkY: 0.92,
            };
            m.y = 0.06;
            m.x = Math.max(0.14, Math.min(0.86, 0.5 + (this.nextRandom() - 0.5) * (0.25 + phys.chaos * 0.55)));
            m.vx = (this.nextRandom() - 0.5) * 0.4;
            m.vy = 0.14;
            m.trail.length = 0;
          }
        }
        break;
      }

      case 'turing-orbit': {
        const target = 2.6;
        this.turingOmega += (target - this.turingOmega) * dt * (1.4 + phys.friction * 3.2);
        this.turingAngle = (this.turingAngle + this.turingOmega * dt) % TWO_PI;
        break;
      }

      case 'rozeta-pendulum': {
        const g = 4.6 + phys.gravity * 10.0;
        const l1 = 1.0;
        const l2 = 0.92;
        const m1 = 1.4;
        const m2 = 1.0;
        const damp = 0.9993 - phys.friction * 0.007;

        const delta = this.theta1 - this.theta2;
        const denom = 2 * m1 + m2 - m2 * Math.cos(2 * delta);
        const num1 =
          -g * (2 * m1 + m2) * Math.sin(this.theta1) -
          m2 * g * Math.sin(this.theta1 - 2 * this.theta2) -
          2 * Math.sin(delta) * m2 * (this.omega2 * this.omega2 * l2 + this.omega1 * this.omega1 * l1 * Math.cos(delta));
        const num2 =
          2 *
          Math.sin(delta) *
          (this.omega1 * this.omega1 * l1 * (m1 + m2) +
            g * (m1 + m2) * Math.cos(this.theta1) +
            this.omega2 * this.omega2 * l2 * m2 * Math.cos(delta));

        this.omega1 = Math.max(-9, Math.min(9, (this.omega1 + (num1 / (l1 * denom)) * dt) * damp));
        this.omega2 = Math.max(-11, Math.min(11, (this.omega2 + (num2 / (l2 * denom)) * dt) * damp));

        const energy = 0.5 * (this.omega1 * this.omega1 + this.omega2 * this.omega2);
        if (energy < 1.6) {
          this.omega1 += (this.omega1 >= 0 ? 2.2 : -2.2) * dt;
        }

        this.theta1 += this.omega1 * dt;
        this.theta2 += this.omega2 * dt;

        const x1 = 0.5 + 0.21 * Math.sin(this.theta1);
        const y1 = 0.34 + 0.21 * Math.cos(this.theta1);
        const x2 = x1 + 0.21 * Math.sin(this.theta2);
        const y2 = y1 + 0.21 * Math.cos(this.theta2);

        if (isLive) {
          this.pendulumTrail.push({ x: x2, y: y2, alpha: 1 });
          if (this.pendulumTrail.length > 44) this.pendulumTrail.shift();
          this.pendulumTrail.forEach((t) => (t.alpha *= 0.94));
        }

        const sign = x2 >= 0.5 ? 1 : -1;
        if (sign !== this.lastCrossSign) {
          this.lastCrossSign = sign;
          this.pendingCollision = {
            pitchNorm: Math.max(0, Math.min(1, 1 - y2)),
            velMod: Math.max(-0.2, Math.min(0.45, Math.abs(this.omega2) * 0.08)),
            accentHint: Math.abs(this.omega2) > 4.2,
            glideHint: Math.abs(this.omega1) < 1.9,
            ratchetHint: 1,
            bitA: true,
            bitB: Math.cos(this.theta1) > -0.2,
            sparkX: x2,
            sparkY: y2,
          };
        }
        break;
      }

      case 'wotja-drift': {
        const pull = 0.85 + phys.gravity * 2.4;
        const drag = 0.35 + phys.friction * 1.4;
        this.boids.forEach((b, i) => {
          const att = this.attractors[i % this.attractors.length];
          const dx = att.x - b.x;
          const dy = att.y - b.y;
          const dist = Math.max(0.05, Math.hypot(dx, dy));
          b.vx += ((dx / dist) * pull - (dy / dist) * (0.68 + phys.chaos) - b.vx * drag) * dt;
          b.vy += ((dy / dist) * pull + (dx / dist) * (0.68 + phys.chaos) - b.vy * drag) * dt;
          b.x = Math.max(0.06, Math.min(0.94, b.x + b.vx * dt));
          b.y = Math.max(0.06, Math.min(0.94, b.y + b.vy * dt));
          b.energy = Math.max(0.2, Math.min(1, 1 - dist * 1.6));
          if (isLive) {
            b.trail.push({ x: b.x, y: b.y, alpha: 1 });
            if (b.trail.length > 16) b.trail.shift();
            b.trail.forEach((t) => (t.alpha *= 0.9));
          }
        });
        break;
      }

      case 'sq64-kinetic': {
        const mul = 0.55 + phys.gravity * 1.5;
        for (let i = 0; i < 4; i++) {
          this.sqPos[i] += this.sqVel[i] * mul * dt;
          if (this.sqPos[i] <= 0.07 || this.sqPos[i] >= 0.93) {
            this.sqVel[i] = -this.sqVel[i];
            this.sqPos[i] = Math.max(0.07, Math.min(0.93, this.sqPos[i]));
            this.sqFlash[i] = 1.0;
            this.pendingCollision = {
              pitchNorm: Math.max(0, Math.min(1, 0.2 * i + (this.sqPos[i] > 0.5 ? 0.36 : 0.06))),
              velMod: 0.22,
              accentHint: i === 0,
              glideHint: i === 3,
              ratchetHint: 2,
              bitA: true,
              bitB: this.sqVel[i] > 0,
              sparkX: this.sqPos[i],
              sparkY: 0.18 + i * 0.21,
            };
          }
        }
        break;
      }

      case 'play-chance-grid': {
        const tension = 12 + phys.gravity * 26;
        const damp = 0.986 - phys.friction * 0.04;
        const acc = this.waveAcc;
        for (let r = 0; r < 4; r++) {
          for (let c = 0; c < 4; c++) {
            const idx = r * 4 + c;
            let sum = 0;
            let n = 0;
            if (r > 0) { sum += this.waveHeight[idx - 4]; n++; }
            if (r < 3) { sum += this.waveHeight[idx + 4]; n++; }
            if (c > 0) { sum += this.waveHeight[idx - 1]; n++; }
            if (c < 3) { sum += this.waveHeight[idx + 1]; n++; }
            acc[idx] = (sum / n - this.waveHeight[idx]) * tension - this.waveHeight[idx] * 2.4;
          }
        }
        for (let i = 0; i < 16; i++) {
          this.waveVel[i] = (this.waveVel[i] + acc[i] * dt) * damp;
          this.waveHeight[i] = Math.max(-1, Math.min(1, this.waveHeight[i] + this.waveVel[i] * dt));
        }
        break;
      }

      case 'hapax-vector': {
        this.hapaxPhaseA = (this.hapaxPhaseA + dt * (1.35 + phys.gravity * 2.6)) % TWO_PI;
        this.hapaxPhaseB = (this.hapaxPhaseB + dt * (2.05 + phys.chaos * 3.1)) % TWO_PI;
        for (let i = 0; i < 14; i++) {
          const t = i / 13;
          const node = this.hapaxNodes[i];
          node.x = 0.5 + 0.38 * Math.sin(this.hapaxPhaseA + t * 2.5);
          node.y = 0.5 + 0.36 * Math.cos(this.hapaxPhaseB * 1.5 + t * 3.1);
        }
        break;
      }

      case 't1-euclidean': {
        const rot = 1.75;
        this.gearAngles[0] = (this.gearAngles[0] + dt * rot) % TWO_PI;
        this.gearAngles[1] = (this.gearAngles[1] - dt * rot * 0.75 + TWO_PI) % TWO_PI;
        this.gearAngles[2] = (this.gearAngles[2] + dt * rot * 0.5) % TWO_PI;
        break;
      }

      case 'stochas-markov': {
        this.markovLerp = Math.min(1, this.markovLerp + dt * 4.2);
        break;
      }

      case 'ricochet-chamber': {
        const minX = 0.072;
        const maxX = 0.928;
        const minY = 0.145;
        const maxY = 0.855;
        const keyCount = Math.max(1, Math.min(16, Math.round(p.noteCount)));
        const gravityPull = phys.gravity * 1.45;
        const bounce = Math.max(0.72, Math.min(0.99, 0.99 - phys.friction * 0.24));
        const drag = 1 - phys.friction * 0.22 * dt;

        const handleWallHit = (wall: WallId, pos01: number, impactSpd: number, sx: number, sy: number) => {
          const clampedPos = Math.max(0, Math.min(0.9999, pos01));
          const keyIdx = Math.max(0, Math.min(keyCount - 1, Math.floor(clampedPos * keyCount)));
          if (isLive) this.ricochetWallFlash[wall][keyIdx] = 1.0;

          const wallCfg = p.wallKeyboards[wall];
          if (!wallCfg.enabled || !wallCfg.activeKeys[keyIdx]) return;

          let orderedIdx = keyIdx;
          if (wallCfg.order === 'desc') {
            orderedIdx = keyCount - 1 - keyIdx;
          } else if (wallCfg.order === 'center' && keyCount > 1) {
            const center = (keyCount - 1) * 0.5;
            orderedIdx = Math.round(Math.abs(keyIdx - center) * 2);
          }
          const pitchNorm = keyCount > 1 ? Math.max(0, Math.min(1, orderedIdx / (keyCount - 1))) : 0;

          this.pendingRicochetHits.push({
            pitchNorm,
            octaveOffset: wallCfg.octaveOffset,
            velMod: Math.max(-0.28, Math.min(0.45, impactSpd * 0.55 - 0.2)),
            accentHint: impactSpd > 0.78,
            glideHint: wall === 'left' || wall === 'right' ? impactSpd > 0.92 : false,
            ratchetHint: 1,
            bitA: true,
            bitB: wall === 'top' || wall === 'right',
            sparkX: sx,
            sparkY: sy,
          });
        };

        for (let i = 0; i < this.ricochetBalls.length; i++) {
          const b = this.ricochetBalls[i];
          b.vy += gravityPull * dt;
          b.vx *= drag;
          b.vy *= drag;

          // Keep balls energetically moving so high damping never stalls them dead on the floor
          const spd = Math.hypot(b.vx, b.vy);
          const minSpd = 0.34 + (1 - phys.friction) * 0.22;
          const maxSpd = 1.45;
          if (spd < minSpd && spd > 0.0001) {
            b.vx = (b.vx / spd) * minSpd;
            b.vy = (b.vy / spd) * minSpd;
          } else if (spd > maxSpd) {
            b.vx = (b.vx / spd) * maxSpd;
            b.vy = (b.vy / spd) * maxSpd;
          }

          b.x += b.vx * dt;
          b.y += b.vy * dt;
          b.energy = Math.max(0.25, b.energy - dt * 1.4);

          if (isLive) {
            b.trail.push({ x: b.x, y: b.y, alpha: 1 });
            if (b.trail.length > 18) b.trail.shift();
            b.trail.forEach((t) => (t.alpha *= 0.89));
          }

          const jitter = () => (this.nextRandom() - 0.5) * phys.chaos * 0.44;

          if (b.y <= minY) {
            const impact = Math.abs(b.vy);
            b.y = minY;
            b.vy = Math.max(0.24, impact * bounce);
            b.vx += jitter();
            b.energy = 1;
            handleWallHit('top', (b.x - minX) / (maxX - minX), impact, b.x, minY);
          } else if (b.y >= maxY) {
            const impact = Math.abs(b.vy);
            b.y = maxY;
            // Ensure bottom bounce overcomes gravity enough to stay lively across walls
            b.vy = -Math.max(0.32 + phys.gravity * 0.36, impact * bounce);
            b.vx += jitter();
            b.energy = 1;
            handleWallHit('bottom', (b.x - minX) / (maxX - minX), impact, b.x, maxY);
          }

          if (b.x <= minX) {
            const impact = Math.abs(b.vx);
            b.x = minX;
            b.vx = Math.max(0.24, impact * bounce);
            b.vy += jitter();
            b.energy = 1;
            handleWallHit('left', 1 - (b.y - minY) / (maxY - minY), impact, minX, b.y);
          } else if (b.x >= maxX) {
            const impact = Math.abs(b.vx);
            b.x = maxX;
            b.vx = -Math.max(0.24, impact * bounce);
            b.vy += jitter();
            b.energy = 1;
            handleWallHit('right', 1 - (b.y - minY) / (maxY - minY), impact, maxX, b.y);
          }
        }

        // Elastic ball-to-ball collisions so trajectories organically cross-pollinate walls
        for (let i = 0; i < this.ricochetBalls.length; i++) {
          for (let j = i + 1; j < this.ricochetBalls.length; j++) {
            const a = this.ricochetBalls[i];
            const b = this.ricochetBalls[j];
            const dx = b.x - a.x;
            const dy = b.y - a.y;
            const dist = Math.hypot(dx, dy);
            const minDist = 0.044;
            if (dist < minDist && dist > 0.0001) {
              const nx = dx / dist;
              const ny = dy / dist;
              const overlap = (minDist - dist) * 0.5;
              a.x -= nx * overlap;
              a.y -= ny * overlap;
              b.x += nx * overlap;
              b.y += ny * overlap;
              const dvx = a.vx - b.vx;
              const dvy = a.vy - b.vy;
              const rel = dvx * nx + dvy * ny;
              if (rel > 0) {
                a.vx -= rel * nx;
                a.vy -= rel * ny;
                b.vx += rel * nx;
                b.vy += rel * ny;
              }
            }
          }
        }
        break;
      }
    }
  }

  private evaluateEngineTrigger(p: SeqLensParams, phys: PhysicsScalars, clockTick: boolean, isLive: boolean): RawTrigger | null {
    if (!clockTick && !this.pendingCollision) return null;

    this.stepCounter++;

    // Controlled Evolution / Mutation across cycles
    if (clockTick && p.mutationRate > 0.005 && this.stepCounter % 8 === 0) {
      const idx = Math.floor(this.nextRandom() * 16);
      if (this.nextRandom() < p.mutationRate) {
        this.gridPitch[idx] = Math.max(0, Math.min(1, this.gridPitch[idx] + (this.nextRandom() - 0.5) * 0.38));
        this.marblesMemory[idx] = this.gridPitch[idx];
      }
    }

    if (this.pendingCollision && !clockTick) {
      const trig = this.pendingCollision;
      this.pendingCollision = null;
      return trig;
    }

    this.pendingCollision = null;

    switch (p.engine) {
      case 'rene-cartesian': {
        const col = Math.max(0, Math.min(3, Math.floor(this.reneX * 4)));
        const row = Math.max(0, Math.min(3, Math.floor(this.reneY * 4)));
        const cell = row * 4 + col;
        if (isLive) this.gridFlash[cell] = 1.0;
        return {
          pitchNorm: this.gridPitch[cell],
          velMod: Math.hypot(this.reneVx, this.reneVy) - 0.65,
          accentHint: col === row,
          glideHint: Math.hypot(this.reneVx, this.reneVy) > 0.9,
          ratchetHint: 1,
          bitA: this.gridPitch[cell] > 0.1,
          bitB: (col + row) % 2 === 0,
          sparkX: this.reneX,
          sparkY: this.reneY,
        };
      }

      case 'marbles-gravity': {
        this.marblesMemIdx = (this.marblesMemIdx + 1) % Math.max(1, p.noteCount);
        if (this.nextRandom() < phys.chaos * 0.62) {
          this.marblesMemory[this.marblesMemIdx] = this.nextRandom();
        }
        const pitchNorm = this.marblesMemory[this.marblesMemIdx];
        if (isLive) this.marblesBinsFlash[this.marblesMemIdx] = 1.0;
        return {
          pitchNorm,
          velMod: (pitchNorm - 0.5) * 0.5,
          accentHint: pitchNorm > 0.78,
          glideHint: false,
          ratchetHint: 1,
          bitA: this.nextRandom() > phys.chaos * 0.15,
          bitB: pitchNorm > 0.45,
          sparkX: (this.marblesMemIdx + 0.5) / 16,
          sparkY: 0.9,
        };
      }

      case 'turing-orbit': {
        const lsb = this.turingReg & 1;
        let nextBit = lsb;
        if (this.nextRandom() < phys.chaos * 0.48 + p.mutationRate * 0.35) {
          nextBit ^= 1;
          if (isLive) this.turingFlipFlash = 1;
        }
        this.turingReg = ((this.turingReg >>> 1) | (nextBit << 15)) & 0xffff;
        const pitchNorm = (this.turingReg & 0xff) / 255;
        return {
          pitchNorm,
          velMod: ((this.turingReg & 0xf) / 15 - 0.5) * 0.5,
          accentHint: ((this.turingReg >> 8) & 3) === 3,
          glideHint: ((this.turingReg >> 12) & 3) === 3,
          ratchetHint: 1,
          bitA: lsb === 1,
          bitB: ((this.turingReg >> 4) & 1) === 1,
          sparkX: 0.5 + Math.cos(this.turingAngle) * 0.33,
          sparkY: 0.5 + Math.sin(this.turingAngle) * 0.33,
        };
      }

      case 'rozeta-pendulum': {
        const x2 = 0.5 + 0.21 * Math.sin(this.theta1) + 0.21 * Math.sin(this.theta2);
        const y2 = 0.34 + 0.21 * Math.cos(this.theta1) + 0.21 * Math.cos(this.theta2);
        return {
          pitchNorm: Math.max(0, Math.min(1, 0.5 + 0.48 * Math.sin(this.theta2))),
          velMod: Math.min(0.45, Math.abs(this.omega2) * 0.08),
          accentHint: Math.abs(this.omega2) > 3.6,
          glideHint: Math.sin(this.theta1 - this.theta2) > 0.55,
          ratchetHint: 1,
          bitA: Math.abs(this.omega2) > 0.6,
          bitB: Math.cos(this.theta1) > -0.25,
          sparkX: x2,
          sparkY: y2,
        };
      }

      case 'wotja-drift': {
        const b = this.boids[this.stepCounter % this.boids.length];
        const att = this.attractors[this.stepCounter % this.attractors.length];
        att.flash = 1;
        return {
          pitchNorm: Math.max(0, Math.min(1, 1 - b.y)),
          velMod: (b.energy - 0.5) * 0.5,
          accentHint: b.energy > 0.82,
          glideHint: true,
          ratchetHint: 1,
          bitA: b.energy > 0.25,
          bitB: b.x > 0.35,
          sparkX: b.x,
          sparkY: b.y,
        };
      }

      case 'sq64-kinetic': {
        const lane = this.stepCounter % 4;
        this.sqFlash[lane] = 1;
        return {
          pitchNorm: this.sqPos[lane],
          velMod: (Math.abs(this.sqVel[lane]) - 0.6) * 0.4,
          accentHint: lane === 0,
          glideHint: lane === 3,
          ratchetHint: Math.abs(this.sqPos[lane] - 0.5) < 0.14 ? 2 : 1,
          bitA: true,
          bitB: this.sqVel[lane] > 0,
          sparkX: this.sqPos[lane],
          sparkY: 0.18 + lane * 0.21,
        };
      }

      case 'play-chance-grid': {
        const cell = this.stepCounter % 16;
        this.waveVel[cell] += 1.9 * (this.nextRandom() < 0.5 ? 1 : -1);
        if (isLive) this.gridFlash[cell] = 1;
        const r = Math.floor(cell / 4);
        const c = cell % 4;
        return {
          pitchNorm: Math.max(0, Math.min(1, 0.5 + this.waveHeight[cell] * 0.48)),
          velMod: this.waveHeight[cell] * 0.4,
          accentHint: Math.abs(this.waveHeight[cell]) > 0.55,
          glideHint: false,
          ratchetHint: 1,
          bitA: Math.abs(this.waveHeight[cell]) > 0.06 || this.nextRandom() > phys.chaos * 0.4,
          bitB: this.waveHeight[cell] >= 0,
          sparkX: 0.16 + c * 0.225,
          sparkY: 0.16 + r * 0.225,
        };
      }

      case 'hapax-vector': {
        const lead = this.hapaxNodes[0] ?? { x: 0.5, y: 0.5 };
        return {
          pitchNorm: Math.max(0, Math.min(1, 0.5 + 0.46 * Math.sin(this.hapaxPhaseA))),
          velMod: 0.25 * Math.cos(this.hapaxPhaseB),
          accentHint: Math.abs(Math.sin(this.hapaxPhaseA)) > 0.85,
          glideHint: Math.abs(Math.sin(this.hapaxPhaseA - this.hapaxPhaseB)) < 0.3,
          ratchetHint: 1,
          bitA: Math.sin(this.hapaxPhaseA * 2) > -0.35,
          bitB: Math.cos(this.hapaxPhaseB) > -0.25,
          sparkX: lead.x,
          sparkY: lead.y,
        };
      }

      case 't1-euclidean': {
        this.t1Step++;
        const steps = Math.max(4, p.noteCount);
        const p0 = Math.max(1, Math.min(steps, this.gearPulses[0]));
        const p1 = Math.max(1, Math.min(steps, this.gearPulses[1]));
        const hitA = (this.t1Step * p0) % steps < p0;
        const hitB = (this.t1Step * p1) % steps < p1;
        if (hitA) this.gearFlash[0] = 1;
        if (hitB) this.gearFlash[1] = 1;
        if (hitA && hitB) this.gearFlash[2] = 1;
        return {
          pitchNorm: (((this.t1Step * 3 + p0) % steps) / steps) % 1,
          velMod: hitA && hitB ? 0.35 : 0,
          accentHint: hitA && hitB,
          glideHint: false,
          ratchetHint: 1,
          bitA: hitA,
          bitB: hitB,
          sparkX: 0.5,
          sparkY: 0.12,
        };
      }

      case 'stochas-markov': {
        this.markovNode = this.markovTarget;
        const next =
          this.nextRandom() < phys.chaos
            ? Math.floor(this.nextRandom() * 8)
            : (this.markovNode + (this.nextRandom() < 0.7 ? 1 : 2)) % 8;
        this.markovTarget = next;
        this.markovLerp = 0;
        const ang = (this.markovNode / 8) * TWO_PI - Math.PI / 2;
        return {
          pitchNorm: this.markovNode / 7,
          velMod: (this.markovWeights[this.markovNode] - 0.5) * 0.45,
          accentHint: this.markovNode === 0 || this.markovNode === 4,
          glideHint: Math.abs(this.markovTarget - this.markovNode) > 3,
          ratchetHint: 1,
          bitA: this.nextRandom() < this.markovWeights[this.markovNode] + 0.15,
          bitB: this.markovNode % 2 === 0,
          sparkX: 0.5 + Math.cos(ang) * 0.34,
          sparkY: 0.5 + Math.sin(ang) * 0.34,
        };
      }

      case 'ricochet-chamber':
        return null;
    }
  }

  public getSnapshot(): PhysicsStateSnapshot {
    const loopLen = Math.max(1, this.frozenLengthBeats);
    return {
      reneX: this.reneX,
      reneY: this.reneY,
      reneVx: this.reneVx,
      reneVy: this.reneVy,
      reneTrail: this.reneTrail,
      gridPitch: this.gridPitch,
      gridFlash: this.gridFlash,
      marbles: this.marbles,
      marblesBinsFlash: this.marblesBinsFlash,
      turingReg: this.turingReg,
      turingAngle: this.turingAngle,
      turingOmega: this.turingOmega,
      turingFlipFlash: this.turingFlipFlash,
      theta1: this.theta1,
      theta2: this.theta2,
      omega1: this.omega1,
      omega2: this.omega2,
      pendulumTrail: this.pendulumTrail,
      attractors: this.attractors,
      boids: this.boids,
      sqPos: this.sqPos,
      sqVel: this.sqVel,
      sqFlash: this.sqFlash,
      waveHeight: this.waveHeight,
      waveVel: this.waveVel,
      hapaxPhaseA: this.hapaxPhaseA,
      hapaxPhaseB: this.hapaxPhaseB,
      hapaxNodes: this.hapaxNodes,
      gearAngles: this.gearAngles,
      gearPulses: this.gearPulses,
      gearFlash: this.gearFlash,
      markovNode: this.markovNode,
      markovTarget: this.markovTarget,
      markovLerp: this.markovLerp,
      markovWeights: this.markovWeights,
      ricochetBalls: this.ricochetBalls,
      ricochetWallFlash: this.ricochetWallFlash,
      sparks: this.sparks,
      bitA: this.lastBitA,
      bitB: this.lastBitB,
      logicOut: this.lastLogicOut,
      loopProgress01: ((this.beatPosition % loopLen) + loopLen) % loopLen / loopLen,
      capturedCount: this.isFrozen ? this.frozenLoop.length : this.recordedHistory.length,
      beatPosition: this.beatPosition,
      simTimeSec: this.simTimeSec,
    };
  }
}
