/**
 * Built-in browser preview synthesizer and Web MIDI output bridge.
 * Renders warm analog-modeled audition audio via Web Audio API and forwards
 * live MIDI Note On/Off and portamento CC messages to connected hardware/DAW ports.
 */
import { midiToFreq } from './scales';
import { SynthVoiceMode, VoicingMode } from './types';

/** Descriptor for an available browser Web MIDI output device. */
export interface WebMidiOutputInfo {
  id: string;
  name: string;
  output: MIDIOutput;
}

/** Handle used to smoothly choke an active polyphonic Web Audio voice when switching to mono. */
interface ActivePolyVoice {
  midiNote: number;
  stopEarly: (atTime: number) => void;
}

/**
 * Warm 1970s Analog Web Audio Synth + Web MIDI API Hardware/DAW Transmitter.
 * Supports true Polyphonic vs. Monophonic note handling (choking previous notes
 * immediately in Monophonic mode so notes never overlap), portamento glide,
 * ratcheting bursts, velocity-driven lowpass filter, and stereo tape echo.
 */
export class AnalogSynthAndMidi {
  private ctx: AudioContext | null = null;
  private masterGain: GainNode | null = null;
  private analyser: AnalyserNode | null = null;
  private delayL: DelayNode | null = null;
  private delayR: DelayNode | null = null;
  private delayFeedback: GainNode | null = null;
  private delayWet: GainNode | null = null;

  // Persistent oscillators/filter for continuous acid-mono portamento glides
  private monoOscA: OscillatorNode | null = null;
  private monoOscB: OscillatorNode | null = null;
  private monoFilter: BiquadFilterNode | null = null;
  private monoEnv: GainNode | null = null;
  private lastFreq = 220;

  // Active polyphonic voices tracked so Monophonic mode can choke overlaps cleanly
  private activeVoices: Set<ActivePolyVoice> = new Set();
  private lastMidiNoteOn: number | null = null;

  private midiAccess: MIDIAccess | null = null;
  private selectedMidiOutput: MIDIOutput | null = null;
  private activeTimeouts: Set<number> = new Set();
  private peakVu = 0;

  /** Lazily initializes the Web Audio signal chain (master bus, tape delay, compressor, analyser). */
  public async initAudio(): Promise<void> {
    if (!this.ctx) {
      const AudioCtx =
        window.AudioContext ||
        (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
      this.ctx = new AudioCtx();

      this.masterGain = this.ctx.createGain();
      this.masterGain.gain.value = 0.68;

      const compressor = this.ctx.createDynamicsCompressor();
      compressor.threshold.value = -14;
      compressor.ratio.value = 4;
      compressor.attack.value = 0.005;
      compressor.release.value = 0.14;

      this.analyser = this.ctx.createAnalyser();
      this.analyser.fftSize = 256;

      // Subtle warm 70s stereo tape delay
      this.delayL = this.ctx.createDelay(1.0);
      this.delayR = this.ctx.createDelay(1.0);
      this.delayL.delayTime.value = 0.24;
      this.delayR.delayTime.value = 0.36;

      const delayFilter = this.ctx.createBiquadFilter();
      delayFilter.type = 'lowpass';
      delayFilter.frequency.value = 2600;

      this.delayFeedback = this.ctx.createGain();
      this.delayFeedback.gain.value = 0.28;

      this.delayWet = this.ctx.createGain();
      this.delayWet.gain.value = 0.24;

      const merger = this.ctx.createChannelMerger(2);
      this.delayL.connect(merger, 0, 0);
      this.delayR.connect(merger, 0, 1);
      merger.connect(delayFilter);
      delayFilter.connect(this.delayWet);
      delayFilter.connect(this.delayFeedback);
      this.delayFeedback.connect(this.delayL);
      this.delayFeedback.connect(this.delayR);

      this.masterGain.connect(compressor);
      this.masterGain.connect(this.delayL);
      this.masterGain.connect(this.delayR);
      this.delayWet.connect(compressor);

      compressor.connect(this.analyser);
      this.analyser.connect(this.ctx.destination);
    }

    if (this.ctx.state === 'suspended') {
      await this.ctx.resume();
    }
  }

  /** Smoothly adjusts the preview monitor gain without altering outgoing MIDI velocity. */
  public setMasterVolume(vol: number): void {
    if (this.masterGain && this.ctx) {
      this.masterGain.gain.setTargetAtTime(Math.max(0, Math.min(1, vol)) * 0.78, this.ctx.currentTime, 0.02);
    }
  }

  /** Requests browser Web MIDI API access and enumerates connected MIDI output ports. */
  public async requestWebMidi(): Promise<WebMidiOutputInfo[]> {
    if (!('requestMIDIAccess' in navigator)) {
      return [];
    }
    try {
      this.midiAccess = await navigator.requestMIDIAccess();
      const outputs: WebMidiOutputInfo[] = [];
      this.midiAccess.outputs.forEach((out) => {
        outputs.push({ id: out.id, name: out.name || `MIDI Port ${out.id}`, output: out });
      });
      return outputs;
    } catch {
      return [];
    }
  }

  /** Selects an active Web MIDI output port by ID, or disconnects MIDI transmission when null. */
  public setMidiOutputById(id: string | null): void {
    if (!this.midiAccess || !id) {
      this.selectedMidiOutput = null;
      return;
    }
    this.selectedMidiOutput = this.midiAccess.outputs.get(id) ?? null;
  }

  /** Immediately silences active polyphonic voices and sends a MIDI Note-Off for the last held note. */
  private chokeActiveVoices(): void {
    if (this.ctx) {
      const now = this.ctx.currentTime;
      this.activeVoices.forEach((v) => v.stopEarly(now));
      this.activeVoices.clear();
    }
    if (this.selectedMidiOutput && this.lastMidiNoteOn !== null) {
      try {
        this.selectedMidiOutput.send([0x80, this.lastMidiNoteOn & 0x7f, 0], performance.now());
      } catch {
        // Ignore transient MIDI port disconnect
      }
      this.lastMidiNoteOn = null;
    }
  }

  /**
   * Triggers a MIDI + audio note event, expanding optional ratchet subdivisions
   * (1x..4x) across `durationSec` with velocity taper and mono choke handling.
   */
  public triggerNote(
    midiNote: number,
    velocity: number,
    durationSec: number,
    gatePct: number,
    ratchets: number,
    glide: boolean,
    glideAmount: number,
    accent: boolean,
    voiceMode: SynthVoiceMode,
    voicingMode: VoicingMode
  ): void {
    const isMono = voicingMode === 'monophonic';

    // In Monophonic mode, cancel any pending ratchet hits from prior notes to avoid overlaps
    if (isMono) {
      this.activeTimeouts.forEach((id) => window.clearTimeout(id));
      this.activeTimeouts.clear();
    }

    const clampedRatchets = Math.max(1, Math.min(4, Math.round(ratchets)));
    const subDur = Math.max(0.035, durationSec / clampedRatchets);
    // In Monophonic mode without glide, cap gate below 98% so sequential notes never overlap
    const rawGate = glide ? Math.max(108, gatePct) : gatePct;
    const effectiveGate = isMono && !glide ? Math.min(96, rawGate) : rawGate;

    for (let r = 0; r < clampedRatchets; r++) {
      const delayMs = r * subDur * 1000;
      const hitVel = Math.max(18, Math.min(127, velocity - r * 9));
      const holdSec = Math.max(0.028, subDur * (effectiveGate / 100));

      if (delayMs < 2) {
        this.fireSingleHit(midiNote, hitVel, holdSec, glide, glideAmount, accent, voiceMode, isMono);
      } else {
        const tid = window.setTimeout(() => {
          this.activeTimeouts.delete(tid);
          this.fireSingleHit(midiNote, hitVel, holdSec, glide, glideAmount, accent, voiceMode, isMono);
        }, delayMs);
        this.activeTimeouts.add(tid);
      }
    }
  }

  /** Sends one physical note hit to both Web MIDI (if connected) and the Web Audio synth. */
  private fireSingleHit(
    midiNote: number,
    velocity: number,
    holdSec: number,
    glide: boolean,
    glideAmount: number,
    accent: boolean,
    voiceMode: SynthVoiceMode,
    isMono: boolean
  ): void {
    this.peakVu = Math.max(this.peakVu, velocity / 127);

    // Choke any currently sounding voice/MIDI note immediately in Monophonic mode
    if (isMono) {
      this.chokeActiveVoices();
    }

    // 1. Transmit Real Web MIDI (Note On + CC65/CC5 Portamento + Note Off)
    if (this.selectedMidiOutput) {
      try {
        const now = performance.now();
        this.selectedMidiOutput.send([0xb0, 65, glide ? 127 : 0], now);
        if (glide) {
          const porta = Math.max(10, Math.min(120, Math.round(glideAmount * 110) + 12));
          this.selectedMidiOutput.send([0xb0, 5, porta], now);
        }
        this.selectedMidiOutput.send([0x90, midiNote & 0x7f, velocity & 0x7f], now);
        this.lastMidiNoteOn = midiNote;
        this.selectedMidiOutput.send([0x80, midiNote & 0x7f, 0], now + holdSec * 1000);
      } catch {
        // Ignore transient MIDI port disconnect
      }
    }

    // 2. Audition via Built-in Warm 1970s Analog Web Audio Synth
    if (!this.ctx || !this.masterGain || this.ctx.state !== 'running') return;

    const now = this.ctx.currentTime;
    const targetFreq = midiToFreq(midiNote);
    const velNorm = Math.max(0.1, velocity / 127);

    if (voiceMode === 'acid-mono') {
      this.playMonoVoice(now, targetFreq, velNorm, holdSec, glide, glideAmount, accent);
      return;
    }

    const oscA = this.ctx.createOscillator();
    const oscB = this.ctx.createOscillator();
    const filter = this.ctx.createBiquadFilter();
    const amp = this.ctx.createGain();

    if (voiceMode === 'tape-keys') {
      oscA.type = 'triangle';
      oscB.type = 'sine';
      oscB.detune.value = 5.5;
    } else {
      oscA.type = 'sawtooth';
      oscB.type = 'triangle';
      oscB.detune.value = -7.2;
    }

    const glideTime = glide ? 0.04 + glideAmount * 0.14 : 0.004;
    if (glide && this.lastFreq > 20) {
      oscA.frequency.setValueAtTime(this.lastFreq, now);
      oscA.frequency.exponentialRampToValueAtTime(targetFreq, now + glideTime);
      oscB.frequency.setValueAtTime(this.lastFreq * 1.002, now);
      oscB.frequency.exponentialRampToValueAtTime(targetFreq * 1.002, now + glideTime);
    } else {
      oscA.frequency.setValueAtTime(targetFreq, now);
      oscB.frequency.setValueAtTime(targetFreq * 1.002, now);
    }
    this.lastFreq = targetFreq;

    filter.type = 'lowpass';
    const baseCut = voiceMode === 'tape-keys' ? 950 : 620;
    const peakCut = baseCut + velNorm * (accent ? 4400 : 2800);
    filter.Q.value = accent ? 6.5 : 2.6;
    filter.frequency.setValueAtTime(peakCut, now);
    filter.frequency.exponentialRampToValueAtTime(Math.max(180, baseCut * 0.75), now + Math.min(0.65, holdSec + 0.14));

    const peakGain = (voiceMode === 'tape-keys' ? 0.22 : 0.17) * velNorm * (accent ? 1.25 : 1.0);
    const release = isMono ? 0.025 : Math.min(0.32, Math.max(0.06, holdSec * 0.35));

    amp.gain.setValueAtTime(0.0001, now);
    amp.gain.linearRampToValueAtTime(peakGain, now + 0.008);
    amp.gain.exponentialRampToValueAtTime(Math.max(0.001, peakGain * 0.52), now + holdSec);
    amp.gain.exponentialRampToValueAtTime(0.0001, now + holdSec + release);

    oscA.connect(filter);
    oscB.connect(filter);
    filter.connect(amp);
    amp.connect(this.masterGain);

    let stopped = false;
    const voiceHandle: ActivePolyVoice = {
      midiNote,
      stopEarly: (t: number) => {
        if (stopped) return;
        stopped = true;
        try {
          amp.gain.cancelScheduledValues(t);
          amp.gain.setValueAtTime(Math.max(0.0001, amp.gain.value), t);
          amp.gain.exponentialRampToValueAtTime(0.0001, t + 0.008);
          oscA.stop(t + 0.012);
          oscB.stop(t + 0.012);
        } catch {
          // Already stopped
        }
      },
    };

    this.activeVoices.add(voiceHandle);
    oscA.onended = () => {
      stopped = true;
      this.activeVoices.delete(voiceHandle);
    };

    oscA.start(now);
    oscB.start(now);
    oscA.stop(now + holdSec + release + 0.03);
    oscB.stop(now + holdSec + release + 0.03);
  }

  /** Drives the persistent dual-oscillator monophonic voice with resonant filter and slide. */
  private playMonoVoice(
    now: number,
    targetFreq: number,
    velNorm: number,
    holdSec: number,
    glide: boolean,
    glideAmount: number,
    accent: boolean
  ): void {
    if (!this.ctx || !this.masterGain) return;

    if (!this.monoOscA || !this.monoOscB || !this.monoFilter || !this.monoEnv) {
      this.monoOscA = this.ctx.createOscillator();
      this.monoOscB = this.ctx.createOscillator();
      this.monoOscA.type = 'sawtooth';
      this.monoOscB.type = 'square';
      this.monoOscB.detune.value = -1200 + 4;

      const subGain = this.ctx.createGain();
      subGain.gain.value = 0.36;

      this.monoFilter = this.ctx.createBiquadFilter();
      this.monoFilter.type = 'lowpass';

      this.monoEnv = this.ctx.createGain();
      this.monoEnv.gain.value = 0.0001;

      this.monoOscA.connect(this.monoFilter);
      this.monoOscB.connect(subGain);
      subGain.connect(this.monoFilter);
      this.monoFilter.connect(this.monoEnv);
      this.monoEnv.connect(this.masterGain);

      this.monoOscA.start(now);
      this.monoOscB.start(now);
    }

    const slideSec = glide ? 0.045 + glideAmount * 0.16 : 0.004;
    this.monoOscA.frequency.cancelScheduledValues(now);
    this.monoOscB.frequency.cancelScheduledValues(now);
    this.monoOscA.frequency.setValueAtTime(this.lastFreq, now);
    this.monoOscA.frequency.exponentialRampToValueAtTime(targetFreq, now + slideSec);
    this.monoOscB.frequency.setValueAtTime(this.lastFreq, now);
    this.monoOscB.frequency.exponentialRampToValueAtTime(targetFreq, now + slideSec);
    this.lastFreq = targetFreq;

    this.monoFilter.Q.setValueAtTime(accent ? 10.5 : 4.2, now);
    this.monoFilter.frequency.cancelScheduledValues(now);
    this.monoFilter.frequency.setValueAtTime(340 + velNorm * (accent ? 4200 : 2100), now);
    this.monoFilter.frequency.exponentialRampToValueAtTime(240, now + Math.min(0.45, holdSec + 0.08));

    const peak = 0.24 * velNorm * (accent ? 1.25 : 1.0);
    this.monoEnv.gain.cancelScheduledValues(now);
    if (!glide) {
      this.monoEnv.gain.setValueAtTime(0.001, now);
    }
    this.monoEnv.gain.linearRampToValueAtTime(peak, now + 0.007);
    this.monoEnv.gain.exponentialRampToValueAtTime(Math.max(0.001, peak * 0.4), now + holdSec);
    this.monoEnv.gain.exponentialRampToValueAtTime(0.0001, now + holdSec + 0.09);
  }

  /** Cancels pending ratchet timers and silences all currently sounding audio and MIDI voices. */
  public stopAll(): void {
    this.activeTimeouts.forEach((id) => window.clearTimeout(id));
    this.activeTimeouts.clear();
    this.chokeActiveVoices();
    if (this.monoEnv && this.ctx) {
      this.monoEnv.gain.cancelScheduledValues(this.ctx.currentTime);
      this.monoEnv.gain.setTargetAtTime(0.0001, this.ctx.currentTime, 0.015);
    }
  }

  /** Samples the combined peak level (0..1) from the Web Audio analyser for the analog VU meter. */
  public sampleVuLevel(): number {
    this.peakVu *= 0.88;
    if (this.analyser) {
      const data = new Uint8Array(this.analyser.fftSize);
      this.analyser.getByteTimeDomainData(data);
      let maxDev = 0;
      for (let i = 0; i < data.length; i++) {
        const d = Math.abs(data[i] - 128) / 128;
        if (d > maxDev) maxDev = d;
      }
      this.peakVu = Math.max(this.peakVu, Math.min(1, maxDev * 2.2));
    }
    return this.peakVu;
  }
}
