/**
 * Dual CRT display bay and analog VU meter panel for the SEQ Lens faceplate.
 * Combines:
 *   1. Interactive Physics Motion Stage (left canvas) — visualizes the active engine
 *      and translates pointer clicks/drags into physics impulses or wall-key toggles.
 *   2. Real-Time MIDI Lens (center canvas) — scrolling piano roll showing past notes
 *      (left), center playhead beam, and deterministic lookahead notes (right).
 *   3. Dual Calibrated Analog Panel Meters (right) — MIDI Velocity & MIDI Pitch needles.
 */
import React, { useEffect, useRef } from 'react';
import { PhysicsStateSnapshot } from '../engine/physicsSequencers';
import { MidiNoteEvent, SeqLensParams, SEQUENCER_LIST, SequencerId, WallId } from '../engine/types';
import { midiToNoteName, quantizeNormalizedPitch } from '../engine/scales';
import { resolveActiveHarmony } from '../engine/chords';
import { VuMeter } from './VuMeter';
import { ControlTooltip } from './ControlTooltip';

/** Per-engine interaction instructions displayed in the physics CRT header and tooltip. */
const STAGE_INTERACTION_HINTS: Record<SequencerId, { short: string; detail: string }> = {
  'vector-plane': {
    short: 'Click or drag to steer cursor',
    detail: 'Nudges the magnetic cursor toward your pointer to redirect its path across the 4x4 pitch grid.',
  },
  'galton-drop': {
    short: 'Click to drop sphere',
    detail: 'Releases a weighted sphere from the clicked horizontal position so it tumbles through different pegs and pitch bins.',
  },
  'flywheel-register': {
    short: 'Click to flip bit & spin rotor',
    detail: 'Flips the nearest bit on the 16-bit shift register ring and gives the flywheel a spin boost.',
  },
  'double-pendulum': {
    short: 'Click or drag to push pendulum',
    detail: 'Applies a directional push to both pendulum arms to alter their swing energy and crossing rhythm.',
  },
  'gravity-flock': {
    short: 'Click or drag to attract flock',
    detail: 'Pulls all drifting harmonic particles toward your pointer to bend their orbits.',
  },
  'ballistic-rails': {
    short: 'Click a rail to reverse runner',
    detail: 'Flips the direction of the runner on whichever of the 4 horizontal rails you click.',
  },
  'ripple-tank': {
    short: 'Click or drag to create ripples',
    detail: 'Plucks the clicked membrane cell, sending elastic pitch waves outward across neighboring cells.',
  },
  'lissajous-loom': {
    short: 'Click or drag to shift phase',
    detail: 'Offsets the dual Lissajous oscillator phases to morph the ribbon shape and melodic contour.',
  },
  'planetary-gears': {
    short: 'Click or drag to reshape pulses',
    detail: 'Horizontal position changes Ring 1 pulse count and vertical position changes Ring 2 pulse count.',
  },
  'markov-web': {
    short: 'Click a node to steer path',
    detail: 'Immediately redirects the glowing traveler toward whichever of the 8 web nodes you click.',
  },
  'ricochet-chamber': {
    short: 'Click wall keys to toggle · Drag center',
    detail: 'Click any perimeter key to mute or enable that note; click or drag inside the chamber to push the bouncing balls.',
  },
};

interface MidiLensCanvasProps {
  params: SeqLensParams;
  getSnapshot: () => PhysicsStateSnapshot;
  getUpcomingEvents: (horizonSec: number) => MidiNoteEvent[];
  recentEventsRef: React.MutableRefObject<MidiNoteEvent[]>;
  vuLevel: number;
  lastEvent: MidiNoteEvent | null;
  isPlaying: boolean;
  onCanvasImpulse: (normX: number, normY: number, isClick: boolean) => void;
  onToggleWallKey: (wall: WallId, keyIdx: number) => void;
}

/**
 * Renders the recessed CRT viewport housing the live physics visualizer,
 * real-time scrolling MIDI piano-roll lens, and calibrated analog velocity/pitch meters.
 */
export const MidiLensCanvas: React.FC<MidiLensCanvasProps> = ({
  params,
  getSnapshot,
  getUpcomingEvents,
  recentEventsRef,
  vuLevel,
  lastEvent,
  isPlaying,
  onCanvasImpulse,
  onToggleWallKey,
}) => {
  const physicsCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const rollCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const pointerDownRef = useRef(false);

  const engineMeta = SEQUENCER_LIST.find((e) => e.id === params.engine) ?? SEQUENCER_LIST[0];

  // Continuous 60fps canvas render loop decoupled from React state re-renders
  useEffect(() => {
    let rafId = 0;

    const renderFrame = () => {
      const snap = getSnapshot();
      const upcoming = getUpcomingEvents(2.4);
      drawPhysics(physicsCanvasRef.current, params, snap);
      drawMidiRoll(rollCanvasRef.current, recentEventsRef.current, upcoming, snap.simTimeSec, params);
      rafId = requestAnimationFrame(renderFrame);
    };

    rafId = requestAnimationFrame(renderFrame);
    return () => cancelAnimationFrame(rafId);
  }, [params, getSnapshot, getUpcomingEvents, recentEventsRef]);

  /** Maps pointer events on the physics canvas to either Ricochet wall-key toggles or physics impulses. */
  const handlePointer = (e: React.PointerEvent<HTMLCanvasElement>, isDown: boolean) => {
    const rect = e.currentTarget.getBoundingClientRect();
    const nx = (e.clientX - rect.left) / rect.width;
    const ny = (e.clientY - rect.top) / rect.height;

    if (params.engine === 'ricochet-chamber') {
      const sideFrac = 38 / 620;
      const topFrac = 28 / 250;
      const keyCount = Math.max(1, Math.min(16, Math.round(params.noteCount)));

      const inTop = ny <= topFrac && nx >= sideFrac && nx <= 1 - sideFrac;
      const inBottom = ny >= 1 - topFrac && nx >= sideFrac && nx <= 1 - sideFrac;
      const inLeft = nx <= sideFrac && ny >= topFrac && ny <= 1 - topFrac;
      const inRight = nx >= 1 - sideFrac && ny >= topFrac && ny <= 1 - topFrac;

      if (inTop || inBottom || inLeft || inRight) {
        if (isDown) {
          if (inTop) {
            const pos01 = (nx - sideFrac) / (1 - 2 * sideFrac);
            const idx = Math.max(0, Math.min(keyCount - 1, Math.floor(pos01 * keyCount)));
            onToggleWallKey('top', idx);
          } else if (inBottom) {
            const pos01 = (nx - sideFrac) / (1 - 2 * sideFrac);
            const idx = Math.max(0, Math.min(keyCount - 1, Math.floor(pos01 * keyCount)));
            onToggleWallKey('bottom', idx);
          } else if (inLeft) {
            const pos01 = 1 - (ny - topFrac) / (1 - 2 * topFrac);
            const idx = Math.max(0, Math.min(keyCount - 1, Math.floor(pos01 * keyCount)));
            onToggleWallKey('left', idx);
          } else if (inRight) {
            const pos01 = 1 - (ny - topFrac) / (1 - 2 * topFrac);
            const idx = Math.max(0, Math.min(keyCount - 1, Math.floor(pos01 * keyCount)));
            onToggleWallKey('right', idx);
          }
        }
        return;
      }
    }

    onCanvasImpulse(nx, ny, isDown);
  };

  const pitchLevel = lastEvent
    ? Math.max(0, Math.min(1, (lastEvent.midiNote - 24) / 72))
    : 0.25;
  const stageHint = STAGE_INTERACTION_HINTS[params.engine];

  return (
    <div className="crt-bezel rounded-[6px] p-2 border border-[#4a4f57]">
      <div className="grid grid-cols-1 lg:grid-cols-12 gap-2.5 items-stretch">
        {/* Left: Interactive Physics Motion Stage */}
        <div className="lg:col-span-6 flex flex-col bg-[#08100d] rounded-[4px] border border-[#243931] overflow-hidden relative">
          <div className="flex items-center justify-between px-2.5 py-1 border-b border-[#1b2e26] bg-[#0a1410] gap-2">
            <div className="flex items-center gap-2 min-w-0">
              <span className="font-mono-tech text-[11px] font-semibold text-[#f3b64c] truncate">
                {engineMeta.name}
              </span>
              <span className="text-[10px] text-[#7ca896] truncate hidden sm:inline">
                {engineMeta.physicsModel}
              </span>
            </div>
            <ControlTooltip
              tooltip={{
                title: `Stage Interaction · ${engineMeta.name}`,
                body: stageHint.detail,
              }}
              className="shrink-0"
            >
              <span className="font-mono-tech text-[9.5px] text-[#8dc2ac] whitespace-nowrap cursor-help">
                {stageHint.short}
              </span>
            </ControlTooltip>
          </div>

          <canvas
            ref={physicsCanvasRef}
            width={620}
            height={250}
            onPointerDown={(e) => {
              pointerDownRef.current = true;
              handlePointer(e, true);
            }}
            onPointerMove={(e) => {
              if (pointerDownRef.current) handlePointer(e, false);
            }}
            onPointerUp={() => (pointerDownRef.current = false)}
            onPointerLeave={() => (pointerDownRef.current = false)}
            className="w-full h-[204px] block cursor-crosshair touch-none"
          />

          {/* Bottom Logic & Loop Readout Bar */}
          <div className="flex items-center justify-between px-2.5 py-0.5 border-t border-[#1b2e26] bg-[#0a1410] font-mono-tech text-[9.5px] text-[#8bb8a6] gap-2">
            <span className="truncate">
              LOGIC {params.logicMode} · GATE {params.gateType}
              {params.chordFollowEnabled ? ` · CHORD FOLLOW (${params.chordGridBars}B)` : ''}
            </span>
            <span className="shrink-0">
              {params.loopFrozen
                ? `LOOP LOCKED (${params.loopBars} BARS)`
                : isPlaying
                ? 'LIVE PHYSICS STREAM'
                : 'STANDBY'}
            </span>
          </div>
        </div>

        {/* Middle: Real-Time Scrolling MIDI Piano-Roll Lens */}
        <div className="lg:col-span-4 flex flex-col bg-[#0a0d10] rounded-[4px] border border-[#29313a] overflow-hidden">
          <div className="flex items-center justify-between px-2.5 py-1 border-b border-[#1d232b] bg-[#0d1115]">
            <span className="font-mono-tech text-[11px] font-semibold text-[#f3b64c] whitespace-nowrap">
              Real-Time MIDI Lens
            </span>
            <span className="font-mono-tech text-[10px] text-[#cfd6de] whitespace-nowrap">
              {lastEvent
                ? `${lastEvent.noteName} · VEL ${lastEvent.velocity}${
                    lastEvent.ratchets > 1 ? ` · ${lastEvent.ratchets}x` : ''
                  }${lastEvent.glide ? ' · GLIDE' : ''}`
                : 'Awaiting MIDI'}
            </span>
          </div>

          <canvas
            ref={rollCanvasRef}
            width={440}
            height={250}
            className="w-full h-[204px] block"
          />

          <div className="flex items-center justify-between px-2.5 py-0.5 border-t border-[#1d232b] bg-[#0d1115] font-mono-tech text-[9.5px] text-[#909ca8]">
            <span>
              GATE {Math.round(params.gateLengthPct)}% {params.gateLengthPct > 100 ? '(LEGATO)' : ''}
            </span>
            <span>DUR {params.duration}</span>
          </div>
        </div>

        {/* Right: Dual Calibrated 1970s Analog MIDI Panel Meters */}
        <div className="lg:col-span-2 flex flex-col justify-between gap-2 bg-[#121417] rounded-[4px] border border-[#2c3138] p-2">
          <VuMeter
            label="MIDI VEL"
            level={lastEvent ? Math.max(0, Math.min(1, lastEvent.velocity / 127)) : vuLevel}
            readout={lastEvent ? `${lastEvent.velocity}/127` : '0/127'}
            accentStart={96 / 127}
            ticks={[
              { position: 0, label: '0', major: true },
              { position: 0.125 },
              { position: 0.25, label: '32', major: true },
              { position: 0.375 },
              { position: 0.5, label: '64', major: true },
              { position: 0.625 },
              { position: 0.75, label: '96', major: true, accentZone: true },
              { position: 0.875, accentZone: true },
              { position: 1, label: '127', major: true, accentZone: true },
            ]}
          />
          <VuMeter
            label="MIDI PITCH"
            level={pitchLevel}
            readout={lastEvent ? `${lastEvent.noteName} (#${lastEvent.midiNote})` : '---'}
            ticks={[
              { position: 0, label: 'C1', major: true },
              { position: 1 / 6, label: 'C2', major: true },
              { position: 2 / 6, label: 'C3', major: true },
              { position: 3 / 6, label: 'C4', major: true },
              { position: 4 / 6, label: 'C5', major: true },
              { position: 5 / 6, label: 'C6', major: true },
              { position: 1, label: 'C7', major: true },
            ]}
          />
        </div>
      </div>
    </div>
  );
};

/** Renders the active physics engine onto the left CRT canvas along with collision sparks. */
function drawPhysics(
  canvas: HTMLCanvasElement | null,
  params: SeqLensParams,
  snap: PhysicsStateSnapshot
): void {
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  if (!ctx) return;

  const w = canvas.width;
  const h = canvas.height;

  // Phosphor dark green-black CRT base
  ctx.fillStyle = '#07100c';
  ctx.fillRect(0, 0, w, h);

  // Subtle CRT calibration graticule
  ctx.strokeStyle = 'rgba(42, 92, 72, 0.28)';
  ctx.lineWidth = 1;
  for (let i = 1; i < 8; i++) {
    ctx.beginPath();
    ctx.moveTo((w * i) / 8, 0);
    ctx.lineTo((w * i) / 8, h);
    ctx.stroke();
  }
  for (let j = 1; j < 4; j++) {
    ctx.beginPath();
    ctx.moveTo(0, (h * j) / 4);
    ctx.lineTo(w, (h * j) / 4);
    ctx.stroke();
  }

  switch (params.engine) {
    case 'vector-plane': {
      const cw = w / 4;
      const ch = h / 4;
      for (let i = 0; i < 16; i++) {
        const r = Math.floor(i / 4);
        const c = i % 4;
        const flash = snap.gridFlash[i];
        ctx.fillStyle = `rgba(245, 166, 35, ${0.04 + flash * 0.36})`;
        ctx.fillRect(c * cw + 3, r * ch + 3, cw - 6, ch - 6);
        ctx.strokeStyle = flash > 0.1 ? 'rgba(251, 191, 36, 0.7)' : 'rgba(62, 128, 102, 0.3)';
        ctx.strokeRect(c * cw + 3, r * ch + 3, cw - 6, ch - 6);

        // Pitch bar inside cell
        const pv = snap.gridPitch[i];
        ctx.fillStyle = 'rgba(94, 234, 212, 0.25)';
        ctx.fillRect(c * cw + 8, r * ch + ch - 10, (cw - 16) * pv, 3);
      }

      // Momentum trail
      if (snap.vecTrail.length > 1) {
        for (let i = 1; i < snap.vecTrail.length; i++) {
          const p0 = snap.vecTrail[i - 1];
          const p1 = snap.vecTrail[i];
          ctx.strokeStyle = `rgba(251, 191, 36, ${p1.alpha * 0.7})`;
          ctx.lineWidth = 2.5 * p1.alpha;
          ctx.beginPath();
          ctx.moveTo(p0.x * w, p0.y * h);
          ctx.lineTo(p1.x * w, p1.y * h);
          ctx.stroke();
        }
      }

      // Magnetic playhead orb
      drawGlowOrb(ctx, snap.vecX * w, snap.vecY * h, 10, '#fbbf24');
      break;
    }

    case 'galton-drop': {
      // Staggered Galton pins
      for (let row = 0; row < 4; row++) {
        const py = (0.22 + row * 0.175) * h;
        const pegs = 4 + (row % 2);
        for (let col = 0; col < pegs; col++) {
          const px = ((col + 0.5) / pegs) * w;
          ctx.fillStyle = '#8fa399';
          ctx.beginPath();
          ctx.arc(px, py, 4.2, 0, Math.PI * 2);
          ctx.fill();
          ctx.strokeStyle = 'rgba(255,255,255,0.3)';
          ctx.lineWidth = 1;
          ctx.stroke();
        }
      }

      // Bottom collector bins
      const binW = w / 16;
      for (let i = 0; i < 16; i++) {
        const fl = snap.dropBinsFlash[i];
        ctx.fillStyle = `rgba(245, 158, 11, ${0.12 + fl * 0.72})`;
        ctx.fillRect(i * binW + 1, h - 18 - fl * 12, binW - 2, 16 + fl * 12);
      }

      // Falling weighted spheres & trails
      for (const m of snap.dropBalls) {
        if (m.trail.length > 1) {
          for (let i = 1; i < m.trail.length; i++) {
            ctx.strokeStyle = `rgba(251, 191, 36, ${m.trail[i].alpha * 0.45})`;
            ctx.lineWidth = 2;
            ctx.beginPath();
            ctx.moveTo(m.trail[i - 1].x * w, m.trail[i - 1].y * h);
            ctx.lineTo(m.trail[i].x * w, m.trail[i].y * h);
            ctx.stroke();
          }
        }
        drawGlowOrb(ctx, m.x * w, m.y * h, 6.5, m.energy > 0.7 ? '#fde047' : '#f59e0b');
      }
      break;
    }

    case 'flywheel-register': {
      const cx = w * 0.5;
      const cy = h * 0.5;
      const outerR = Math.min(w, h) * 0.38;
      const innerR = outerR * 0.62;

      ctx.strokeStyle = 'rgba(94, 234, 212, 0.22)';
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.arc(cx, cy, outerR, 0, Math.PI * 2);
      ctx.stroke();
      ctx.beginPath();
      ctx.arc(cx, cy, innerR, 0, Math.PI * 2);
      ctx.stroke();

      // Fixed 12-o'clock magnetic read head
      ctx.strokeStyle = '#f59e0b';
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(cx, cy - outerR - 14);
      ctx.lineTo(cx, cy - innerR + 10);
      ctx.stroke();

      for (let i = 0; i < 16; i++) {
        const a = snap.flywheelAngle + (i / 16) * Math.PI * 2;
        const on = ((snap.shiftReg >> i) & 1) === 1;
        const r = on ? outerR : innerR;
        const px = cx + Math.cos(a) * r;
        const py = cy + Math.sin(a) * r;

        ctx.strokeStyle = on ? 'rgba(245, 158, 11, 0.35)' : 'rgba(65, 115, 95, 0.2)';
        ctx.beginPath();
        ctx.moveTo(cx, cy);
        ctx.lineTo(px, py);
        ctx.stroke();

        drawGlowOrb(ctx, px, py, on ? 6.5 : 3.5, on ? '#fbbf24' : '#34d399');
      }

      // Hexadecimal shift-register readout in hub
      ctx.fillStyle = '#07100c';
      ctx.beginPath();
      ctx.arc(cx, cy, 24, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = snap.regFlipFlash > 0.2 ? '#fbbf24' : '#3d705c';
      ctx.lineWidth = 1.5;
      ctx.stroke();
      ctx.fillStyle = '#fcd34d';
      ctx.font = '600 10px "IBM Plex Mono"';
      ctx.textAlign = 'center';
      ctx.fillText(`0x${snap.shiftReg.toString(16).toUpperCase().padStart(4, '0')}`, cx, cy + 4);
      break;
    }

    case 'double-pendulum': {
      const px = w * 0.5;
      const py = h * 0.34;
      const scale = Math.min(w, h) * 0.28;
      const x1 = px + scale * Math.sin(snap.theta1);
      const y1 = py + scale * Math.cos(snap.theta1);
      const x2 = x1 + scale * Math.sin(snap.theta2);
      const y2 = y1 + scale * Math.cos(snap.theta2);

      // Vertical trigger plane crosshair
      ctx.strokeStyle = 'rgba(245, 158, 11, 0.32)';
      ctx.setLineDash([4, 4]);
      ctx.beginPath();
      ctx.moveTo(px, 0);
      ctx.lineTo(px, h);
      ctx.stroke();
      ctx.setLineDash([]);

      // Phosphor trace
      for (let i = 1; i < snap.pendulumTrail.length; i++) {
        const p0 = snap.pendulumTrail[i - 1];
        const p1 = snap.pendulumTrail[i];
        ctx.strokeStyle = `rgba(94, 234, 212, ${p1.alpha * 0.7})`;
        ctx.lineWidth = 2.2 * p1.alpha;
        ctx.beginPath();
        ctx.moveTo(p0.x * w, p0.y * h);
        ctx.lineTo(p1.x * w, p1.y * h);
        ctx.stroke();
      }

      // Coupled brass/steel arms
      ctx.strokeStyle = '#d4b27a';
      ctx.lineWidth = 3;
      ctx.beginPath();
      ctx.moveTo(px, py);
      ctx.lineTo(x1, y1);
      ctx.lineTo(x2, y2);
      ctx.stroke();

      drawGlowOrb(ctx, px, py, 4.5, '#94a3b8');
      drawGlowOrb(ctx, x1, y1, 7.5, '#f59e0b');
      drawGlowOrb(ctx, x2, y2, 10, '#fde047');
      break;
    }

    case 'gravity-flock': {
      // Gravity well attractors
      for (const att of snap.attractors) {
        const ax = att.x * w;
        const ay = att.y * h;
        ctx.strokeStyle = `rgba(94, 234, 212, ${0.22 + att.flash * 0.65})`;
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.arc(ax, ay, 14 + att.flash * 10, 0, Math.PI * 2);
        ctx.stroke();
      }

      // Constellation tethers & drifting flock bodies
      snap.boids.forEach((b, i) => {
        const att = snap.attractors[i % snap.attractors.length];
        ctx.strokeStyle = 'rgba(245, 158, 11, 0.22)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(b.x * w, b.y * h);
        ctx.lineTo(att.x * w, att.y * h);
        ctx.stroke();

        for (let k = 1; k < b.trail.length; k++) {
          ctx.strokeStyle = `rgba(251, 191, 36, ${b.trail[k].alpha * 0.4})`;
          ctx.beginPath();
          ctx.moveTo(b.trail[k - 1].x * w, b.trail[k - 1].y * h);
          ctx.lineTo(b.trail[k].x * w, b.trail[k].y * h);
          ctx.stroke();
        }
        drawGlowOrb(ctx, b.x * w, b.y * h, 5.5, b.energy > 0.7 ? '#fde047' : '#5eead4');
      });
      break;
    }

    case 'ballistic-rails': {
      for (let i = 0; i < 4; i++) {
        const y = (0.18 + i * 0.21) * h;
        const fl = snap.railFlash[i];
        ctx.strokeStyle = `rgba(94, 234, 212, ${0.3 + fl * 0.5})`;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(w * 0.06, y);
        ctx.lineTo(w * 0.94, y);
        ctx.stroke();

        // Elastic end bumpers
        ctx.fillStyle = fl > 0.2 ? '#fbbf24' : '#4a6b5e';
        ctx.fillRect(w * 0.05, y - 10, 5, 20);
        ctx.fillRect(w * 0.94, y - 10, 5, 20);

        // Center ratchet zone
        ctx.strokeStyle = 'rgba(245, 158, 11, 0.35)';
        ctx.strokeRect(w * 0.44, y - 12, w * 0.12, 24);

        drawGlowOrb(ctx, snap.railPos[i] * w, y, 8, i === 0 ? '#fde047' : '#f59e0b');
      }
      break;
    }

    case 'ripple-tank': {
      const cw = w / 4;
      const ch = h / 4;
      for (let i = 0; i < 16; i++) {
        const r = Math.floor(i / 4);
        const c = i % 4;
        const amp = snap.waveHeight[i];
        const mag = Math.abs(amp);
        const cx = c * cw + cw * 0.5;
        const cy = r * ch + ch * 0.5;

        ctx.fillStyle =
          amp >= 0
            ? `rgba(245, 158, 11, ${0.08 + mag * 0.55})`
            : `rgba(94, 234, 212, ${0.08 + mag * 0.48})`;
        ctx.fillRect(c * cw + 4, r * ch + 4, cw - 8, ch - 8);

        ctx.strokeStyle = amp >= 0 ? 'rgba(251, 191, 36, 0.7)' : 'rgba(94, 234, 212, 0.65)';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.arc(cx, cy, 6 + mag * 20, 0, Math.PI * 2);
        ctx.stroke();
      }
      break;
    }

    case 'lissajous-loom': {
      if (snap.lissajousNodes.length > 1) {
        ctx.strokeStyle = '#5eead4';
        ctx.lineWidth = 2.2;
        ctx.beginPath();
        snap.lissajousNodes.forEach((n, idx) => {
          if (idx === 0) ctx.moveTo(n.x * w, n.y * h);
          else ctx.lineTo(n.x * w, n.y * h);
        });
        ctx.stroke();

        snap.lissajousNodes.forEach((n, idx) => {
          drawGlowOrb(ctx, n.x * w, n.y * h, idx === 0 ? 9 : 4.5, idx === 0 ? '#fde047' : '#f59e0b');
        });
      }
      break;
    }

    case 'planetary-gears': {
      const cx = w * 0.5;
      const cy = h * 0.52;
      const radii = [Math.min(w, h) * 0.17, Math.min(w, h) * 0.29, Math.min(w, h) * 0.41];

      // 12 o'clock strike sensor
      ctx.strokeStyle = '#fbbf24';
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(cx, cy - radii[2] - 12);
      ctx.lineTo(cx, cy);
      ctx.stroke();

      radii.forEach((r, ring) => {
        const fl = snap.gearFlash[ring];
        ctx.strokeStyle = `rgba(218, 174, 102, ${0.35 + fl * 0.65})`;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(cx, cy, r, 0, Math.PI * 2);
        ctx.stroke();

        const pulses = snap.gearPulses[ring];
        for (let k = 0; k < pulses; k++) {
          const a = snap.gearAngles[ring] + (k / pulses) * Math.PI * 2;
          const px = cx + Math.cos(a) * r;
          const py = cy + Math.sin(a) * r;
          drawGlowOrb(ctx, px, py, k === 0 ? 6 : 4, ring === 1 ? '#5eead4' : '#fbbf24');
        }
      });
      break;
    }

    case 'markov-web': {
      const cx = w * 0.5;
      const cy = h * 0.5;
      const r = Math.min(w, h) * 0.36;
      const nodes = Array.from({ length: 8 }, (_, i) => {
        const a = (i / 8) * Math.PI * 2 - Math.PI / 2;
        return { x: cx + Math.cos(a) * r, y: cy + Math.sin(a) * r };
      });

      // Weighted transition filaments
      for (let i = 0; i < 8; i++) {
        const next1 = nodes[(i + 1) % 8];
        const next2 = nodes[(i + 2) % 8];
        ctx.strokeStyle = 'rgba(70, 145, 118, 0.34)';
        ctx.lineWidth = 1.2;
        ctx.beginPath();
        ctx.moveTo(nodes[i].x, nodes[i].y);
        ctx.lineTo(next1.x, next1.y);
        ctx.stroke();

        ctx.strokeStyle = 'rgba(245, 158, 11, 0.16)';
        ctx.beginPath();
        ctx.moveTo(nodes[i].x, nodes[i].y);
        ctx.lineTo(next2.x, next2.y);
        ctx.stroke();
      }

      nodes.forEach((n, i) => {
        const active = i === snap.markovTarget;
        drawGlowOrb(ctx, n.x, n.y, active ? 7.5 : 5, active ? '#fde047' : '#34d399');
      });

      const src = nodes[snap.markovNode];
      const dst = nodes[snap.markovTarget];
      const t = snap.markovLerp * snap.markovLerp * (3 - 2 * snap.markovLerp);
      const bx = src.x + (dst.x - src.x) * t;
      const by = src.y + (dst.y - src.y) * t;

      ctx.strokeStyle = 'rgba(251, 191, 36, 0.7)';
      ctx.lineWidth = 2;
      ctx.beginPath();
      ctx.moveTo(src.x, src.y);
      ctx.lineTo(bx, by);
      ctx.stroke();

      drawGlowOrb(ctx, bx, by, 8.5, '#fbbf24');
      break;
    }

    case 'ricochet-chamber': {
      const sideW = 38;
      const topH = 28;
      const innerX = sideW;
      const innerY = topH;
      const innerW = w - sideW * 2;
      const innerH = h - topH * 2;
      const keyCount = Math.max(1, Math.min(16, Math.round(params.noteCount)));

      // Inner dark chamber floor border
      ctx.strokeStyle = 'rgba(72, 126, 102, 0.38)';
      ctx.lineWidth = 1;
      ctx.strokeRect(innerX, innerY, innerW, innerH);

      // Corner machined brass posts separating the 4 independent keyboards
      ctx.fillStyle = '#18241f';
      ctx.strokeStyle = '#3c5a4d';
      ctx.lineWidth = 1;
      const corners = [
        [0, 0],
        [w - sideW, 0],
        [0, h - topH],
        [w - sideW, h - topH],
      ];
      for (const [cx, cy] of corners) {
        ctx.fillRect(cx + 1, cy + 1, sideW - 2, topH - 2);
        ctx.strokeRect(cx + 1, cy + 1, sideW - 2, topH - 2);
      }

      const liveHarmony = resolveActiveHarmony(
        params.chordFollowEnabled,
        params.chords,
        params.chordGridBars,
        params.chordMatchMode,
        snap.beatPosition,
        params.rootNote,
        params.scale
      );

      const getWallKeyNoteName = (wall: WallId, keyIdx: number): string => {
        const cfg = params.wallKeyboards[wall];
        let orderedIdx = keyIdx;
        if (cfg.order === 'desc') orderedIdx = keyCount - 1 - keyIdx;
        else if (cfg.order === 'center' && keyCount > 1) {
          const center = (keyCount - 1) * 0.5;
          orderedIdx = Math.round(Math.abs(keyIdx - center) * 2);
        }
        const pitchNorm = keyCount > 1 ? Math.max(0, Math.min(1, orderedIdx / (keyCount - 1))) : 0;
        const shiftedOct = Math.max(1, Math.min(6, Math.round(params.baseOctave) + cfg.octaveOffset));
        const midi = quantizeNormalizedPitch(
          pitchNorm,
          liveHarmony.rootSemitone,
          liveHarmony.scaleId,
          shiftedOct,
          Math.round(params.octaveRange),
          keyCount,
          liveHarmony.intervals
        );
        return midiToNoteName(midi);
      };

      const drawWallKey = (
        wall: WallId,
        keyIdx: number,
        x: number,
        y: number,
        kw: number,
        kh: number
      ) => {
        const cfg = params.wallKeyboards[wall];
        const active = cfg.enabled && cfg.activeKeys[keyIdx];
        const flash = snap.ricochetWallFlash[wall][keyIdx] ?? 0;
        const isVert = wall === 'left' || wall === 'right';
        const baseRgb = wall === 'top' || wall === 'bottom' ? '245, 166, 35' : '94, 234, 212';

        if (!cfg.enabled) {
          ctx.fillStyle = 'rgba(22, 28, 30, 0.72)';
          ctx.fillRect(x + 1, y + 1, kw - 2, kh - 2);
          ctx.strokeStyle = 'rgba(54, 66, 70, 0.45)';
          ctx.strokeRect(x + 1, y + 1, kw - 2, kh - 2);
          return;
        }

        if (!active) {
          ctx.fillStyle = `rgba(18, 26, 24, ${0.85 - flash * 0.2})`;
          ctx.fillRect(x + 1, y + 1, kw - 2, kh - 2);
          ctx.strokeStyle = 'rgba(56, 80, 72, 0.35)';
          ctx.strokeRect(x + 1, y + 1, kw - 2, kh - 2);
          // Subtle muted crosshatch
          ctx.strokeStyle = 'rgba(90, 110, 102, 0.25)';
          ctx.beginPath();
          ctx.moveTo(x + 3, y + 3);
          ctx.lineTo(x + kw - 3, y + kh - 3);
          ctx.stroke();
          return;
        }

        ctx.fillStyle = `rgba(${baseRgb}, ${0.13 + flash * 0.72})`;
        ctx.fillRect(x + 1, y + 1, kw - 2, kh - 2);
        ctx.strokeStyle =
          flash > 0.12 ? `rgba(255, 251, 235, ${0.45 + flash * 0.55})` : `rgba(${baseRgb}, 0.44)`;
        ctx.lineWidth = flash > 0.12 ? 1.4 : 1;
        ctx.strokeRect(x + 1, y + 1, kw - 2, kh - 2);

        // Draw note name inside key if there is room
        const canFitLabel = isVert ? kh >= 13 : kw >= 24;
        if (canFitLabel) {
          const noteLabel = getWallKeyNoteName(wall, keyIdx);
          ctx.fillStyle = flash > 0.25 ? '#07100c' : 'rgba(226, 236, 230, 0.85)';
          ctx.font = `600 ${isVert && kh < 18 ? 7.5 : 8.5}px "IBM Plex Mono"`;
          ctx.textAlign = 'center';
          ctx.textBaseline = 'middle';
          ctx.fillText(noteLabel, x + kw * 0.5, y + kh * 0.5 + 0.5);
        }
      };

      // Top & Bottom horizontal keyboards
      const hKeyW = innerW / keyCount;
      for (let i = 0; i < keyCount; i++) {
        drawWallKey('top', i, innerX + i * hKeyW, 1, hKeyW, topH - 2);
        drawWallKey('bottom', i, innerX + i * hKeyW, h - topH + 1, hKeyW, topH - 2);
      }

      // Left & Right vertical keyboards (key 0 at bottom -> key N-1 at top)
      const vKeyH = innerH / keyCount;
      for (let i = 0; i < keyCount; i++) {
        const ky = innerY + innerH - (i + 1) * vKeyH;
        drawWallKey('left', i, 1, ky, sideW - 2, vKeyH);
        drawWallKey('right', i, w - sideW + 1, ky, sideW - 2, vKeyH);
      }
      ctx.textBaseline = 'alphabetic';
      ctx.textAlign = 'left';

      // Bouncing elastic balls & phosphor trails
      const ballColors = ['#fde047', '#f59e0b', '#5eead4'];
      snap.ricochetBalls.forEach((b, idx) => {
        const col = ballColors[idx % ballColors.length];
        if (b.trail.length > 1) {
          for (let i = 1; i < b.trail.length; i++) {
            const p0 = b.trail[i - 1];
            const p1 = b.trail[i];
            ctx.strokeStyle =
              idx === 2
                ? `rgba(94, 234, 212, ${p1.alpha * 0.55})`
                : `rgba(251, 191, 36, ${p1.alpha * 0.55})`;
            ctx.lineWidth = 2.2 * p1.alpha;
            ctx.beginPath();
            ctx.moveTo(p0.x * w, p0.y * h);
            ctx.lineTo(p1.x * w, p1.y * h);
            ctx.stroke();
          }
        }
        drawGlowOrb(ctx, b.x * w, b.y * h, 6.8, col);
      });
      break;
    }
  }

  // Draw collision sparks across all engines
  for (const s of snap.sparks) {
    ctx.fillStyle = s.color;
    ctx.globalAlpha = Math.max(0, s.life);
    ctx.beginPath();
    ctx.arc(s.x * w, s.y * h, 2.2, 0, Math.PI * 2);
    ctx.fill();
  }
  ctx.globalAlpha = 1;
}

/** Draws a phosphor-glow orb with a warm hot center core on the CRT canvas. */
function drawGlowOrb(
  ctx: CanvasRenderingContext2D,
  x: number,
  y: number,
  radius: number,
  color: string
): void {
  const grad = ctx.createRadialGradient(x, y, 0, x, y, radius * 2.5);
  grad.addColorStop(0, color);
  grad.addColorStop(0.4, color + '66');
  grad.addColorStop(1, 'rgba(0,0,0,0)');
  ctx.fillStyle = grad;
  ctx.beginPath();
  ctx.arc(x, y, radius * 2.5, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = '#fffbeb';
  ctx.beginPath();
  ctx.arc(x, y, radius * 0.55, 0, Math.PI * 2);
  ctx.fill();
}

/**
 * Renders the Real-Time MIDI Piano-Roll Lens centered on the live playhead (`NOW`),
 * displaying played note history on the left and deterministic upcoming notes on the right.
 */
function drawMidiRoll(
  canvas: HTMLCanvasElement | null,
  pastEvents: MidiNoteEvent[],
  upcomingEvents: MidiNoteEvent[],
  simTimeSec: number,
  params: SeqLensParams
): void {
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  if (!ctx) return;

  const w = canvas.width;
  const h = canvas.height;
  const centerX = w * 0.5;
  const halfWidth = w * 0.5 - 8;
  const halfWindowSec = 2.4; // -2.4s past on left .. 0 at center .. +2.4s upcoming on right

  // Left (past) background
  ctx.fillStyle = '#090c0f';
  ctx.fillRect(0, 0, centerX, h);

  // Right (upcoming lookahead) subtle smoked phosphor tint
  ctx.fillStyle = '#0c1216';
  ctx.fillRect(centerX, 0, w - centerX, h);

  // Scrolling vertical beat/time grid lines
  const gridStepSec = 60 / Math.max(40, params.bpm);
  const firstLineTime = Math.floor((simTimeSec - halfWindowSec) / gridStepSec) * gridStepSec;
  ctx.strokeStyle = 'rgba(72, 88, 104, 0.2)';
  ctx.lineWidth = 1;
  for (let t = firstLineTime; t <= simTimeSec + halfWindowSec + gridStepSec; t += gridStepSec) {
    const gx = centerX + ((t - simTimeSec) / halfWindowSec) * halfWidth;
    if (gx < 0 || gx > w) continue;
    ctx.beginPath();
    ctx.moveTo(gx, 0);
    ctx.lineTo(gx, h);
    ctx.stroke();
  }

  // Octave lane horizontal grid
  ctx.strokeStyle = 'rgba(72, 86, 102, 0.26)';
  ctx.lineWidth = 1;
  for (let oct = 1; oct <= 5; oct++) {
    const y = h - (oct / 6) * h;
    ctx.beginPath();
    ctx.moveTo(0, y);
    ctx.lineTo(w, y);
    ctx.stroke();

    ctx.fillStyle = 'rgba(130, 146, 162, 0.55)';
    ctx.font = '500 9.5px "IBM Plex Mono"';
    ctx.fillText(`C${oct + 1}`, 6, y - 3);
  }

  // Merge visible past events + strictly future upcoming events into one seamless chronological pass
  const timeline: MidiNoteEvent[] = [];
  for (const ev of pastEvents) {
    const delta = ev.simTimeSec - simTimeSec;
    const holdSec = ev.durationSec * (ev.gatePct / 100);
    if (delta + holdSec < -halfWindowSec - 0.5 || delta > halfWindowSec + 0.5) continue;
    timeline.push(ev);
  }
  for (const ev of upcomingEvents) {
    const delta = ev.simTimeSec - simTimeSec;
    if (delta <= 0.004 || delta > halfWindowSec + 0.4) continue;
    timeline.push(ev);
  }

  let prevXEnd = -1;
  let prevY = -1;
  let upcomingLabeled = 0;

  for (const ev of timeline) {
    const deltaSec = ev.simTimeSec - simTimeSec;
    const isFuture = Boolean(ev.isUpcoming) || deltaSec > 0.004;
    const xStart = centerX + (deltaSec / halfWindowSec) * halfWidth;
    const holdSec = ev.durationSec * (ev.gatePct / 100);
    const barW = Math.max(7, (holdSec / halfWindowSec) * halfWidth);
    const xEnd = xStart + barW;

    if (xEnd < 0 || xStart > w) continue;

    const normPitch = Math.max(0, Math.min(1, (ev.midiNote - 24) / 72));
    const y = h - 18 - normPitch * (h - 36);
    const isCrossingPlayhead = !isFuture && xStart <= centerX && xEnd >= centerX;

    // Draw Glide/Portamento bend arc from previous note
    if (ev.glide && prevXEnd > -10 && xStart - prevXEnd > -80 && xStart - prevXEnd < 160) {
      ctx.strokeStyle = isFuture ? 'rgba(94, 234, 212, 0.36)' : 'rgba(94, 234, 212, 0.68)';
      ctx.lineWidth = isFuture ? 1.2 : 1.6;
      ctx.beginPath();
      ctx.moveTo(prevXEnd, prevY);
      ctx.quadraticCurveTo((prevXEnd + xStart) * 0.5, prevY, xStart, y);
      ctx.stroke();
    }

    const velAlpha = Math.max(0.38, Math.min(1, ev.velocity / 127));
    const rgb = ev.fromLoop
      ? '96, 165, 250'
      : ev.accent
      ? '253, 224, 71'
      : ev.glide
      ? '94, 234, 212'
      : '245, 158, 11';

    if (isFuture) {
      // Upcoming lookahead preview bar (translucent body + crisp leading strike edge)
      ctx.fillStyle = `rgba(${rgb}, ${velAlpha * 0.42})`;
      ctx.beginPath();
      ctx.roundRect(xStart, y - 4.5, barW, 9, 2);
      ctx.fill();

      ctx.strokeStyle = `rgba(${rgb}, ${Math.min(1, velAlpha * 0.85)})`;
      ctx.lineWidth = 1;
      ctx.stroke();

      // Bright leading-edge cap indicating exact Note-On strike moment
      ctx.fillStyle = `rgba(${rgb}, ${Math.min(1, velAlpha * 0.95)})`;
      ctx.fillRect(xStart, y - 4.5, 2.2, 9);
    } else {
      // Played / currently sounding bar
      const fadeLeft = xEnd < 28 ? Math.max(0.25, xEnd / 28) : 1;
      ctx.fillStyle = `rgba(${rgb}, ${velAlpha * fadeLeft})`;
      ctx.beginPath();
      ctx.roundRect(xStart, y - 4.5, barW, 9, 2);
      ctx.fill();

      // Active sounding highlight as note passes through center playhead
      if (isCrossingPlayhead) {
        ctx.strokeStyle = 'rgba(255, 251, 235, 0.92)';
        ctx.lineWidth = 1.2;
        ctx.stroke();
      }
    }

    // Ratchet trigger slice marks
    if (ev.ratchets > 1) {
      ctx.fillStyle = '#090c0f';
      for (let r = 1; r < ev.ratchets; r++) {
        const rx = xStart + (barW * r) / ev.ratchets;
        ctx.fillRect(rx, y - 4.5, 1.5, 9);
      }
    }

    // Note labels for currently sounding notes & next 4 upcoming notes approaching center
    if (isCrossingPlayhead) {
      ctx.fillStyle = '#fffbeb';
      ctx.font = '600 9px "IBM Plex Mono"';
      ctx.fillText(ev.noteName, Math.min(w - 24, xEnd + 4), y + 3);
    } else if (isFuture && deltaSec < 1.15 && upcomingLabeled < 4) {
      ctx.fillStyle = 'rgba(226, 232, 240, 0.82)';
      ctx.font = '500 8.5px "IBM Plex Mono"';
      ctx.fillText(ev.noteName, Math.min(w - 22, xEnd + 3), y + 3);
      upcomingLabeled++;
    }

    prevXEnd = xEnd;
    prevY = y;
  }

  // Center Playhead Glow Column + Reticle Beam
  const beamGrad = ctx.createLinearGradient(centerX - 10, 0, centerX + 10, 0);
  beamGrad.addColorStop(0, 'rgba(245, 158, 11, 0)');
  beamGrad.addColorStop(0.5, 'rgba(245, 158, 11, 0.16)');
  beamGrad.addColorStop(1, 'rgba(245, 158, 11, 0)');
  ctx.fillStyle = beamGrad;
  ctx.fillRect(centerX - 10, 0, 20, h);

  ctx.strokeStyle = 'rgba(251, 191, 36, 0.88)';
  ctx.lineWidth = 1.75;
  ctx.beginPath();
  ctx.moveTo(centerX, 0);
  ctx.lineTo(centerX, h);
  ctx.stroke();

  // Top & Bottom Playhead Pointer Triangles
  ctx.fillStyle = '#fbbf24';
  ctx.beginPath();
  ctx.moveTo(centerX - 5, 0);
  ctx.lineTo(centerX + 5, 0);
  ctx.lineTo(centerX, 6);
  ctx.closePath();
  ctx.fill();

  ctx.beginPath();
  ctx.moveTo(centerX - 5, h);
  ctx.lineTo(centerX + 5, h);
  ctx.lineTo(centerX, h - 6);
  ctx.closePath();
  ctx.fill();

  // Understated timeline orientation legends (PAST / NOW / UPCOMING)
  ctx.font = '600 8.5px "IBM Plex Mono"';
  ctx.fillStyle = 'rgba(148, 163, 184, 0.5)';
  ctx.textAlign = 'left';
  ctx.fillText('PAST', 6, 12);
  ctx.textAlign = 'center';
  ctx.fillStyle = 'rgba(251, 191, 36, 0.78)';
  ctx.fillText('NOW', centerX, 14);
  ctx.textAlign = 'right';
  ctx.fillStyle = 'rgba(148, 163, 184, 0.55)';
  ctx.fillText('UPCOMING', w - 6, 12);
  ctx.textAlign = 'left';

  // Loop freeze overlay border
  if (params.loopFrozen) {
    ctx.strokeStyle = 'rgba(96, 165, 250, 0.45)';
    ctx.lineWidth = 2;
    ctx.strokeRect(2, 2, w - 4, h - 4);
  }
}
