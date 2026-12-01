/**
 * Warm backlit 1970s analog needle panel meter used to display real-time
 * MIDI Velocity (0–127) and MIDI Pitch (C1–C7) telemetry beside the CRT bays.
 */
import React from 'react';

/** Calibration mark along the meter scale arc. */
export interface MeterTick {
  /** Normalized position along the meter sweep (0..1). */
  position: number;
  label?: string;
  major?: boolean;
  accentZone?: boolean;
}

interface VuMeterProps {
  label: string;
  /** Normalized needle deflection in [0, 1]. */
  level: number;
  readout?: string;
  ticks: MeterTick[];
  /** Optional normalized start point (0..1) for the crimson high-velocity accent arc. */
  accentStart?: number;
}

const CX = 80;
const CY = 86;
const ARC_R = 54;
const INNER_ARC_R = 48;
const START_ANGLE = -50; // degrees from 12 o'clock (negative = left)
const END_ANGLE = 50;    // degrees from 12 o'clock (positive = right)

/** Converts a clockwise angle measured from 12 o'clock into SVG Cartesian coordinates. */
function polarToCartesian(cx: number, cy: number, radius: number, angleFromTopDeg: number) {
  const rad = ((angleFromTopDeg - 90) * Math.PI) / 180;
  return {
    x: cx + radius * Math.cos(rad),
    y: cy + radius * Math.sin(rad),
  };
}

/** Generates an SVG arc path string between `startDeg` and `endDeg` around `(cx, cy)`. */
function describeArc(cx: number, cy: number, radius: number, startDeg: number, endDeg: number): string {
  const start = polarToCartesian(cx, cy, radius, startDeg);
  const end = polarToCartesian(cx, cy, radius, endDeg);
  const largeArcFlag = Math.abs(endDeg - startDeg) <= 180 ? '0' : '1';
  return `M ${start.x.toFixed(2)} ${start.y.toFixed(2)} A ${radius} ${radius} 0 ${largeArcFlag} 1 ${end.x.toFixed(2)} ${end.y.toFixed(2)}`;
}

/** Renders a backlit SVG analog needle meter with calibrated radial scale ticks and digital legend. */
export const VuMeter: React.FC<VuMeterProps> = ({
  label,
  level,
  readout,
  ticks,
  accentStart,
}) => {
  const clamped = Math.max(0, Math.min(1, level));
  const needleAngle = START_ANGLE + clamped * (END_ANGLE - START_ANGLE);
  const splitDeg =
    accentStart !== undefined
      ? START_ANGLE + Math.max(0, Math.min(1, accentStart)) * (END_ANGLE - START_ANGLE)
      : END_ANGLE;

  const mainArcPath = describeArc(CX, CY, ARC_R, START_ANGLE, splitDeg);
  const accentArcPath =
    accentStart !== undefined && accentStart < 1
      ? describeArc(CX, CY, ARC_R, splitDeg, END_ANGLE)
      : null;
  const innerArcPath = describeArc(CX, CY, INNER_ARC_R, START_ANGLE, END_ANGLE);

  return (
    <div className="vu-window relative rounded-[4px] border border-[#4c381f] overflow-hidden flex flex-col justify-between px-2 pt-1.5 pb-1.5 h-[96px] select-none">
      {/* Subtle vintage glass reflection */}
      <div
        className="absolute inset-x-0 top-0 h-5 pointer-events-none"
        style={{
          background: 'linear-gradient(180deg, rgba(255,255,255,0.28) 0%, rgba(255,255,255,0) 100%)',
        }}
      />

      <svg viewBox="0 0 160 88" className="w-full h-[68px] block">
        {/* Inner Hairline Reference Arc */}
        <path
          d={innerArcPath}
          fill="none"
          stroke="rgba(45, 30, 15, 0.35)"
          strokeWidth="0.9"
        />

        {/* Exact Concentric Main Scale Arc */}
        <path
          d={mainArcPath}
          fill="none"
          stroke="#26190c"
          strokeWidth="1.6"
          strokeLinecap="round"
        />

        {/* Optional High-Velocity / Accent Zone Arc */}
        {accentArcPath && (
          <path
            d={accentArcPath}
            fill="none"
            stroke="#a61e16"
            strokeWidth="2.3"
            strokeLinecap="round"
          />
        )}

        {/* Concentric Ticks & Calibrated Labels */}
        {ticks.map((tk, idx) => {
          const deg = START_ANGLE + tk.position * (END_ANGLE - START_ANGLE);
          const pInner = polarToCartesian(CX, CY, tk.major ? ARC_R - 5.5 : ARC_R - 3.5, deg);
          const pOuter = polarToCartesian(CX, CY, tk.major ? ARC_R + 4 : ARC_R + 2, deg);
          const pLabel = polarToCartesian(CX, CY, ARC_R + 14.5, deg);
          const color = tk.accentZone ? '#a61e16' : '#26190c';

          return (
            <g key={idx}>
              <line
                x1={pInner.x}
                y1={pInner.y}
                x2={pOuter.x}
                y2={pOuter.y}
                stroke={color}
                strokeWidth={tk.major ? 1.5 : 0.95}
                strokeLinecap="round"
              />
              {tk.label && (
                <text
                  x={pLabel.x}
                  y={pLabel.y + 2.5}
                  textAnchor="middle"
                  fontSize="8"
                  fontWeight="700"
                  fill={color}
                  fontFamily="IBM Plex Mono, monospace"
                >
                  {tk.label}
                </text>
              )}
            </g>
          );
        })}

        {/* Tapered Analog Needle pivoting from exact arc center (CX, CY) */}
        <g
          transform={`rotate(${needleAngle.toFixed(2)} ${CX} ${CY})`}
          style={{ transition: 'transform 65ms cubic-bezier(0.22, 1, 0.36, 1)' }}
        >
          {/* Subtle shadow */}
          <line
            x1={CX + 1.2}
            y1={CY}
            x2={CX + 1.2}
            y2={CY - (ARC_R + 2)}
            stroke="rgba(35, 18, 0, 0.25)"
            strokeWidth="2.1"
            strokeLinecap="round"
          />
          {/* Pointer */}
          <polygon
            points={`${CX - 1.5},${CY} ${CX + 1.5},${CY} ${CX + 0.45},${CY - (ARC_R + 3)} ${CX - 0.45},${CY - (ARC_R + 3)}`}
            fill="#1a1108"
          />
        </g>

        {/* Recessed Black & Brass Pivot Escutcheon */}
        <path
          d={`M ${CX - 12} 88 A 12 12 0 0 1 ${CX + 12} 88 Z`}
          fill="#221910"
        />
        <circle cx={CX} cy={CY - 1} r="3.2" fill="#8e6b3a" />
      </svg>

      {/* Bottom Calibrated Legend */}
      <div className="flex items-center justify-between px-0.5 pt-0.5 border-t border-[#8f6729]/40">
        <span className="font-mono-tech text-[8.5px] font-bold tracking-[0.06em] text-[#3a2510] whitespace-nowrap">
          {label}
        </span>
        {readout && (
          <span className="font-mono-tech text-[9.5px] font-semibold text-[#1f1307] whitespace-nowrap">
            {readout}
          </span>
        )}
      </div>
    </div>
  );
};
