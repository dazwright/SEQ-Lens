/**
 * Portal-rendered hardware tooltip wrapper for faceplate dials, switches, and selectors.
 * Automatically flips above or below the trigger element and clamps within viewport bounds
 * so tooltips are never clipped by overflow-hidden panel bays.
 */
import React, { createContext, useCallback, useContext, useEffect, useRef, useState } from 'react';
import { createPortal } from 'react-dom';

/** Global context controlling whether hover/focus tooltips are currently enabled. */
const TooltipSettingsContext = createContext<boolean>(true);

interface TooltipSettingsProviderProps {
  enabled: boolean;
  children: React.ReactNode;
}

/** Provides the global tooltip visibility toggle to all nested controls without prop-drilling. */
export const TooltipSettingsProvider: React.FC<TooltipSettingsProviderProps> = ({ enabled, children }) => (
  <TooltipSettingsContext.Provider value={enabled}>{children}</TooltipSettingsContext.Provider>
);

/** Returns whether faceplate tooltips are currently enabled by the user. */
export function useTooltipsEnabled(): boolean {
  return useContext(TooltipSettingsContext);
}

/** Structured content rendered inside a hover/focus control tooltip. */
export interface TooltipSpec {
  title: string;
  body: string;
  /** Optional dynamic readout badge reflecting live state (e.g. active random range). */
  context?: string;
  /** Optional interaction shortcut line shown below a divider. */
  hint?: string;
  tone?: 'default' | 'amber' | 'muted';
}

interface ControlTooltipProps {
  tooltip?: TooltipSpec;
  children: React.ReactNode;
  className?: string;
  /** Delay in milliseconds before showing on hover. */
  delayMs?: number;
}

/** Wraps a control element and displays a floating hardware-styled tooltip on hover or keyboard focus. */
export const ControlTooltip: React.FC<ControlTooltipProps> = ({
  tooltip,
  children,
  className = '',
  delayMs = 260,
}) => {
  const tooltipsEnabled = useTooltipsEnabled();
  const triggerRef = useRef<HTMLDivElement | null>(null);
  const timerRef = useRef<number | null>(null);
  const [visible, setVisible] = useState(false);
  const [pos, setPos] = useState<{ left: number; top: number; placement: 'top' | 'bottom' }>({
    left: 0,
    top: 0,
    placement: 'top',
  });

  const clearTimer = useCallback(() => {
    if (timerRef.current !== null) {
      window.clearTimeout(timerRef.current);
      timerRef.current = null;
    }
  }, []);

  /** Computes viewport-clamped anchor coordinates relative to the trigger element's bounding box. */
  const updatePosition = useCallback(() => {
    const el = triggerRef.current;
    if (!el) return;
    const rect = el.getBoundingClientRect();
    const tooltipMaxW = 264;
    const margin = 10;

    let left = rect.left + rect.width / 2;
    const minCenter = tooltipMaxW / 2 + margin;
    const maxCenter = window.innerWidth - tooltipMaxW / 2 - margin;
    if (maxCenter > minCenter) {
      left = Math.max(minCenter, Math.min(maxCenter, left));
    }

    const preferTop = rect.top > 138;
    const top = preferTop ? rect.top - 8 : rect.bottom + 8;
    setPos({ left, top, placement: preferTop ? 'top' : 'bottom' });
  }, []);

  const scheduleShow = useCallback(() => {
    if (!tooltip || !tooltipsEnabled) return;
    clearTimer();
    timerRef.current = window.setTimeout(() => {
      updatePosition();
      setVisible(true);
    }, delayMs);
  }, [clearTimer, delayMs, tooltip, tooltipsEnabled, updatePosition]);

  const hideNow = useCallback(() => {
    clearTimer();
    setVisible(false);
  }, [clearTimer]);

  // Immediately dismiss any pending or visible tooltip when tooltips are turned off
  useEffect(() => {
    if (!tooltipsEnabled) {
      hideNow();
    }
  }, [tooltipsEnabled, hideNow]);

  // Keep tooltip anchored if the user scrolls or resizes the window while visible
  useEffect(() => {
    if (!visible) return;
    const handleScrollOrResize = () => updatePosition();
    window.addEventListener('scroll', handleScrollOrResize, true);
    window.addEventListener('resize', handleScrollOrResize);
    return () => {
      window.removeEventListener('scroll', handleScrollOrResize, true);
      window.removeEventListener('resize', handleScrollOrResize);
    };
  }, [updatePosition, visible]);

  useEffect(() => () => clearTimer(), [clearTimer]);

  if (!tooltip) {
    return <>{children}</>;
  }

  const contextColor =
    tooltip.tone === 'muted'
      ? 'text-[#f8b4b4] border-[#5f3434] bg-[#2a1717]/80'
      : tooltip.tone === 'amber'
      ? 'text-[#fcd34d] border-[#6b4814] bg-[#2b1f0d]/85'
      : 'text-[#99f6e4] border-[#264b43] bg-[#102621]/85';

  return (
    <div
      ref={triggerRef}
      className={`inline-flex ${className}`}
      onMouseEnter={scheduleShow}
      onMouseLeave={hideNow}
      onPointerDown={hideNow}
      onFocus={(e) => {
        if (!tooltipsEnabled) return;
        if (e.target === e.currentTarget || (e.target as HTMLElement).matches(':focus-visible')) {
          updatePosition();
          setVisible(true);
        }
      }}
      onBlur={hideNow}
    >
      {children}

      {tooltipsEnabled &&
        visible &&
        typeof document !== 'undefined' &&
        createPortal(
          <div
            role="tooltip"
            className="fixed z-[9999] pointer-events-none w-[264px] max-w-[calc(100vw-20px)] rounded-[4px] bg-[#121619]/96 border border-[#565f6a] shadow-[0_12px_28px_rgba(0,0,0,0.72),inset_0_1px_0_rgba(255,255,255,0.08)] px-3 py-2 text-left"
            style={{
              left: `${pos.left}px`,
              top: `${pos.top}px`,
              transform: pos.placement === 'top' ? 'translate(-50%, -100%)' : 'translate(-50%, 0)',
            }}
          >
            <div className="flex items-center justify-between gap-2 mb-1">
              <span className="font-display text-[12px] font-bold tracking-[0.08em] uppercase text-[#f5b95b]">
                {tooltip.title}
              </span>
            </div>

            <p className="text-[11px] leading-[1.42] text-[#dce2ea]">{tooltip.body}</p>

            {tooltip.context && (
              <div
                className={`mt-1.5 px-2 py-1 rounded-[2px] border font-mono-tech text-[10px] leading-[1.35] ${contextColor}`}
              >
                {tooltip.context}
              </div>
            )}

            {tooltip.hint && (
              <p className="mt-1.5 pt-1 border-t border-[#293038] font-mono-tech text-[9.5px] leading-snug text-[#8f99a6]">
                {tooltip.hint}
              </p>
            )}
          </div>,
          document.body
        )}
    </div>
  );
};
