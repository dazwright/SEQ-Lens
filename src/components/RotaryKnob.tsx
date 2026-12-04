/**
 * Machined brushed-aluminum rotary potentiometer control with engraved radial ticks,
 * fine-adjustment (Shift+drag), mouse wheel, keyboard support, double-click reset,
 * and right-click drag random-range bands with live sampled-value indicator dot.
 */
import React, { useRef, useState } from 'react';
import { ControlTooltip, TooltipSpec } from './ControlTooltip';

interface RotaryKnobProps {
  label: string;
  value: number;
  min: number;
  max: number;
  step?: number;
  defaultValue?: number;
  unit?: string;
  formatValue?: (val: number) => string;
  size?: 'sm' | 'md' | 'lg';
  onChange: (next: number) => void;
  /** Optional right-click range endpoint (undefined = single fixed value). */
  rangeEnd?: number;
  onRangeChange?: (nextEnd: number | undefined) => void;
  /** Optional live randomly sampled value displayed as a traveling dot when a range is active. */
  sampledValue?: number;
  /** Greys out and disables interaction when the control does not apply to the active sequencer/mode. */
  disabled?: boolean;
  disabledReason?: string;
  /** Context-aware hardware tooltip specification. */
  tooltip?: TooltipSpec;
}

const START_DEG = -135;
const END_DEG = 135;

/** Converts a clockwise angle measured from 12 o'clock into SVG Cartesian coordinates. */
function polar(cx: number, cy: number, r: number, angleFromTopDeg: number) {
  const rad = ((angleFromTopDeg - 90) * Math.PI) / 180;
  return { x: cx + r * Math.cos(rad), y: cy + r * Math.sin(rad) };
}

/** Generates an SVG arc path string between `startDeg` and `endDeg` around `(cx, cy)`. */
function describeArc(cx: number, cy: number, r: number, startDeg: number, endDeg: number) {
  const s = polar(cx, cy, r, startDeg);
  const e = polar(cx, cy, r, endDeg);
  const sweep = endDeg - startDeg;
  const largeArc = Math.abs(sweep) > 180 ? 1 : 0;
  return `M ${s.x.toFixed(2)} ${s.y.toFixed(2)} A ${r.toFixed(2)} ${r.toFixed(2)} 0 ${largeArc} 1 ${e.x.toFixed(2)} ${e.y.toFixed(2)}`;
}

/** Hardware-modeled rotary knob supporting both fixed values and right-drag random ranges. */
export const RotaryKnob: React.FC<RotaryKnobProps> = ({
  label,
  value,
  min,
  max,
  step = 0.01,
  defaultValue,
  unit = '',
  formatValue,
  size = 'md',
  onChange,
  rangeEnd,
  onRangeChange,
  sampledValue,
  disabled = false,
  disabledReason,
  tooltip,
}) => {
  const dragRef = useRef<{
    mode: 'value' | 'range';
    startY: number;
    startVal: number;
    moved: boolean;
  } | null>(null);

  const [dragMode, setDragMode] = useState<'none' | 'value' | 'range'>('none');

  const clamped = Math.max(min, Math.min(max, value));
  const norm = (clamped - min) / (max - min || 1);
  const rotationDeg = START_DEG + norm * (END_DEG - START_DEG);

  const hasRange =
    !disabled &&
    rangeEnd !== undefined &&
    Math.abs(rangeEnd - clamped) > (step >= 1 ? 0.5 : 0.005);

  const clampedRangeEnd =
    rangeEnd !== undefined ? Math.max(min, Math.min(max, rangeEnd)) : clamped;
  const rangeLo = Math.min(clamped, clampedRangeEnd);
  const rangeHi = Math.max(clamped, clampedRangeEnd);
  const loNorm = (rangeLo - min) / (max - min || 1);
  const hiNorm = (rangeHi - min) / (max - min || 1);
  const loDeg = START_DEG + loNorm * (END_DEG - START_DEG);
  const hiDeg = START_DEG + hiNorm * (END_DEG - START_DEG);

  const diameter = size === 'lg' ? 52 : size === 'sm' ? 36 : 42;
  const ringSize = diameter + 20;
  const center = ringSize / 2;
  const rangeArcR = diameter / 2 + 4.5;
  const tickInner = diameter / 2 + 3.5;
  const tickOuter = diameter / 2 + 7.5;

  /** Clamps and quantizes raw drag/scroll input to the configured step increment. */
  const snapValue = (raw: number) => {
    const limited = Math.max(min, Math.min(max, raw));
    if (step >= 1) return Math.round(limited / step) * step;
    const inv = 1 / step;
    return Math.round(limited * inv) / inv;
  };

  /** Captures left-button drags for primary value and right-button drags for random range endpoints. */
  const handlePointerDown = (e: React.PointerEvent<HTMLDivElement>) => {
    if (disabled) return;
    const isRight = e.button === 2;
    if (isRight && !onRangeChange) return;
    if (!isRight && e.button !== 0) return;

    e.preventDefault();
    e.currentTarget.setPointerCapture(e.pointerId);

    if (isRight && onRangeChange) {
      dragRef.current = {
        mode: 'range',
        startY: e.clientY,
        startVal: clamped,
        moved: false,
      };
      setDragMode('range');
    } else {
      dragRef.current = {
        mode: 'value',
        startY: e.clientY,
        startVal: clamped,
        moved: false,
      };
      setDragMode('value');
    }
  };

  /** Translates vertical pointer travel into scaled parameter or range changes (Shift = fine mode). */
  const handlePointerMove = (e: React.PointerEvent<HTMLDivElement>) => {
    if (disabled || !dragRef.current) return;
    const dy = dragRef.current.startY - e.clientY;
    if (Math.abs(dy) > 3) {
      dragRef.current.moved = true;
    }
    const sensitivity = e.shiftKey ? 400 : 145;
    const delta = (dy / sensitivity) * (max - min);
    const next = snapValue(dragRef.current.startVal + delta);

    if (dragRef.current.mode === 'range' && onRangeChange) {
      if (Math.abs(next - clamped) <= (step >= 1 ? 0.5 : 0.005)) {
        onRangeChange(undefined);
      } else {
        onRangeChange(next);
      }
    } else if (dragRef.current.mode === 'value') {
      onChange(next);
    }
  };

  /** Clears the active random range on a plain right-click without drag, then ends capture. */
  const handlePointerUp = () => {
    if (disabled) return;
    if (dragRef.current?.mode === 'range' && !dragRef.current.moved && onRangeChange) {
      onRangeChange(undefined);
    }
    dragRef.current = null;
    setDragMode('none');
  };

  const handleWheel = (e: React.WheelEvent<HTMLDivElement>) => {
    if (disabled) return;
    e.preventDefault();
    const dir = e.deltaY < 0 ? 1 : -1;
    const increment = step >= 1 ? step : (max - min) * 0.03;
    onChange(snapValue(clamped + dir * increment));
  };

  const handleDoubleClick = () => {
    if (disabled) return;
    if (onRangeChange) {
      onRangeChange(undefined);
    }
    if (defaultValue !== undefined) {
      onChange(defaultValue);
    }
  };

  const fmt = (v: number) =>
    formatValue
      ? formatValue(v)
      : `${step >= 1 ? Math.round(v) : v.toFixed(2)}${unit}`;

  const fmtCompact = (v: number) => {
    const raw = fmt(v);
    return raw.replace(/\s*(bpm|oct)$/i, '');
  };

  const displayText = disabled
    ? '—'
    : hasRange
    ? `${fmtCompact(rangeLo)}–${fmtCompact(rangeHi)}`
    : fmt(clamped);

  // Precompute 11 radial dial tick marks around the 270-degree sweep
  const ticks = Array.from({ length: 11 }, (_, i) => {
    const t = i / 10;
    const deg = START_DEG + t * (END_DEG - START_DEG);
    const isMajor = i === 0 || i === 5 || i === 10;
    const p1 = polar(center, center, tickInner, deg);
    const p2 = polar(center, center, isMajor ? tickOuter + 1.8 : tickOuter, deg);
    const inRange = hasRange && t >= loNorm - 0.01 && t <= hiNorm + 0.01;
    const active = !disabled && !hasRange && t <= norm + 0.015;
    return {
      x1: p1.x,
      y1: p1.y,
      x2: p2.x,
      y2: p2.y,
      inRange,
      active,
      isMajor,
    };
  });

  const sampledDot =
    hasRange && sampledValue !== undefined
      ? polar(
          center,
          center,
          rangeArcR,
          START_DEG +
            Math.max(0, Math.min(1, (sampledValue - min) / (max - min || 1))) *
              (END_DEG - START_DEG)
        )
      : null;

  const rangeStartCap = hasRange ? polar(center, center, rangeArcR, loDeg) : null;
  const rangeEndCap = hasRange ? polar(center, center, rangeArcR, hiDeg) : null;

  const resolvedTooltip: TooltipSpec = tooltip ?? {
    title: disabled ? `${label} (Inactive)` : label,
    body: disabled
      ? disabledReason ?? 'Not used by this sequencer.'
      : `Adjusts ${label.toLowerCase()}.`,
    hint: disabled
      ? undefined
      : onRangeChange
      ? 'Left-drag: set value · Right-drag: random range · Double-click: reset'
      : 'Left-drag or scroll to adjust · Double-click to reset',
    tone: disabled ? 'muted' : hasRange ? 'amber' : 'default',
  };

  return (
    <ControlTooltip tooltip={resolvedTooltip}>
      <div
        className={`flex flex-col items-center select-none gap-0.5 transition-opacity duration-150 ${
          disabled ? 'opacity-35 grayscale' : ''
        }`}
      >
        <span
          className={`text-[10px] font-semibold tracking-[0.05em] leading-tight whitespace-nowrap ${
            disabled ? 'text-[#5b6067]' : 'text-[#2a2c2f]'
          }`}
        >
          {label}
        </span>

        <div
          role="slider"
          tabIndex={disabled ? -1 : 0}
          aria-label={label}
          aria-disabled={disabled}
          aria-valuemin={min}
          aria-valuemax={max}
          aria-valuenow={clamped}
          onContextMenu={(e) => {
            if (onRangeChange || disabled) e.preventDefault();
          }}
          onPointerDown={handlePointerDown}
          onPointerMove={handlePointerMove}
          onPointerUp={handlePointerUp}
          onPointerCancel={handlePointerUp}
          onWheel={handleWheel}
          onDoubleClick={handleDoubleClick}
          onKeyDown={(e) => {
            if (disabled) return;
            const inc = step >= 1 ? step : (max - min) * 0.04;
            if (e.key === 'ArrowUp' || e.key === 'ArrowRight') {
              e.preventDefault();
              onChange(snapValue(clamped + inc));
            } else if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') {
              e.preventDefault();
              onChange(snapValue(clamped - inc));
            } else if (e.key === 'Escape' && onRangeChange) {
              onRangeChange(undefined);
            }
          }}
          className={`relative flex items-center justify-center rounded-full focus-visible:outline-2 focus-visible:outline-amber-600 ${
            disabled ? 'cursor-not-allowed' : 'cursor-ns-resize'
          } ${!disabled && dragMode !== 'none' ? 'scale-[1.02]' : ''} transition-transform duration-100`}
          style={{ width: ringSize, height: ringSize }}
        >
          <svg
            width={ringSize}
            height={ringSize}
            viewBox={`0 0 ${ringSize} ${ringSize}`}
            className="absolute inset-0 pointer-events-none"
          >
            {/* Engraved radial scale ticks */}
            {ticks.map((tk, idx) => (
              <line
                key={idx}
                x1={tk.x1}
                y1={tk.y1}
                x2={tk.x2}
                y2={tk.y2}
                stroke={
                  disabled
                    ? '#6b7078'
                    : tk.inRange
                    ? '#b8530b'
                    : tk.active
                    ? '#b85d12'
                    : '#4a4f56'
                }
                strokeWidth={tk.isMajor ? 1.8 : 1.1}
                strokeLinecap="round"
              />
            ))}

            {/* Solid Range Bar Arc covering the active random range span */}
            {hasRange && hiDeg - loDeg > 0.5 && (
              <g>
                <path
                  d={describeArc(center, center, rangeArcR, loDeg, hiDeg)}
                  fill="none"
                  stroke="#2b1808"
                  strokeWidth="6.4"
                  strokeLinecap="butt"
                  opacity="0.45"
                />
                <path
                  d={describeArc(center, center, rangeArcR, loDeg, hiDeg)}
                  fill="none"
                  stroke="#d96b12"
                  strokeWidth="4.4"
                  strokeLinecap="butt"
                />
                {rangeStartCap && (
                  <circle cx={rangeStartCap.x} cy={rangeStartCap.y} r="2.2" fill="#231206" />
                )}
                {rangeEndCap && (
                  <circle cx={rangeEndCap.x} cy={rangeEndCap.y} r="2.2" fill="#231206" />
                )}
                {sampledDot && (
                  <circle
                    cx={sampledDot.x}
                    cy={sampledDot.y}
                    r="2.8"
                    fill="#fff7d6"
                    stroke="#7c2d06"
                    strokeWidth="1.1"
                  />
                )}
              </g>
            )}
          </svg>

          {/* Knurled dark outer skirt */}
          <div
            className="rounded-full flex items-center justify-center bg-[#32363b] border border-[#1f2124] shadow-[0_6px_10px_rgba(0,0,0,0.45)]"
            style={{ width: diameter, height: diameter }}
          >
            {/* Machined Brushed Aluminum Cap */}
            <div
              className="aluminum-knob-cap rounded-full relative flex items-center justify-center border border-[#7c828b]"
              style={{
                width: diameter - 7,
                height: diameter - 7,
                transform: `rotate(${rotationDeg}deg)`,
              }}
            >
              <div className="absolute inset-1.5 rounded-full border border-white/35 pointer-events-none" />
              <div
                className="absolute top-[3px] w-[2.5px] rounded-full bg-[#1a1c1e] shadow-[0_0_1px_rgba(255,255,255,0.6)]"
                style={{ height: Math.round((diameter - 7) * 0.36) }}
              />
            </div>
          </div>
        </div>

        <span
          className={`font-mono-tech text-[10px] font-medium px-1.5 py-[2px] rounded-[2px] border min-w-[54px] text-center leading-none whitespace-nowrap ${
            disabled
              ? 'text-[#5d626a] bg-[#b8bdc3]/45 border-[#8e949c]/40'
              : hasRange
              ? 'text-[#6c2b06] bg-[#f4c98d]/75 border-[#b8621a]'
              : 'text-[#1b1d20] bg-[#b8bdc3]/65 border-[#8e949c]/60'
          }`}
        >
          {displayText}
        </span>
      </div>
    </ControlTooltip>
  );
};
