/**
 * Tactile 1970s brushed-chrome slide toggle switch with accessible ARIA switch role
 * and integrated context-aware hardware tooltip.
 */
import React from 'react';
import { ControlTooltip, TooltipSpec } from './ControlTooltip';

interface ToggleSwitchProps {
  label: string;
  checked: boolean;
  onLabel?: string;
  offLabel?: string;
  onChange: (next: boolean) => void;
  tooltip?: TooltipSpec;
}

/** Renders a two-position metal toggle switch with status legend (e.g., SYNC/FREE or BINARY/HUMAN). */
export const ToggleSwitch: React.FC<ToggleSwitchProps> = ({
  label,
  checked,
  onLabel = 'ON',
  offLabel = 'OFF',
  onChange,
  tooltip,
}) => {
  return (
    <ControlTooltip tooltip={tooltip}>
      <div className="flex flex-col items-center gap-1 select-none">
        <span className="text-[10px] font-semibold tracking-[0.05em] leading-tight text-[#2a2c2f] whitespace-nowrap">
          {label}
        </span>
        <button
          type="button"
          role="switch"
          aria-checked={checked}
          onClick={() => onChange(!checked)}
          className="group relative flex items-center gap-1.5 px-2 py-1 rounded-[3px] bg-[#b9bec4] border border-[#7c828a] shadow-[inset_0_1px_2px_rgba(0,0,0,0.22),0_1px_0_rgba(255,255,255,0.65)] focus-visible:outline-2 focus-visible:outline-amber-600 cursor-pointer"
        >
          {/* Chrome toggle housing */}
          <span className="relative w-8 h-4 rounded-[2px] bg-[#26292d] border border-[#5a6068] shadow-[inset_0_2px_4px_rgba(0,0,0,0.85)] flex items-center">
            <span
              className={`absolute w-3.5 h-3.5 rounded-[2px] border border-[#6a7078] transition-transform duration-150 ${
                checked ? 'translate-x-[15px]' : 'translate-x-[1px]'
              }`}
              style={{
                background: 'linear-gradient(180deg, #f3f5f8 0%, #b5bbc3 55%, #7d838c 100%)',
                boxShadow: '0 1px 3px rgba(0,0,0,0.6)',
              }}
            />
          </span>

          {/* State label */}
          <span
            className={`font-mono-tech text-[10px] font-semibold min-w-[28px] text-left whitespace-nowrap ${
              checked ? 'text-[#8c4308]' : 'text-[#3e4248]'
            }`}
          >
            {checked ? onLabel : offLabel}
          </span>
        </button>
      </div>
    </ControlTooltip>
  );
};
