/**
 * Expandable 8, 16, or 32-bar Chord Progression Grid for the Follow Chords mode.
 * Allows adding, deleting, inline-renaming, quick-editing, dragging, and resizing
 * bar-aligned chord blocks, loading popular progressions transposed to the selected Root,
 * and clicking any bar on the ruler to cue the playhead.
 */
import React, { useEffect, useMemo, useRef, useState } from 'react';
import { Plus, Trash2, X } from 'lucide-react';
import { ChordBlock, ChordGridBars, ChordMatchMode, ScaleId } from '../engine/types';
import {
  CHORD_PROGRESSION_CATEGORIES,
  CHORD_PROGRESSION_PRESETS,
  getBarIndexForBeat,
  getChordToneNames,
  getProgressionChordNames,
  parseChordSymbol,
  resolveActiveHarmony,
} from '../engine/chords';
import { ROOT_NAMES, SCALES } from '../engine/scales';
import { ControlTooltip, TooltipSpec, useTooltipsEnabled } from './ControlTooltip';

interface ChordTrackGridProps {
  chords: ChordBlock[];
  totalBars: ChordGridBars;
  matchMode: ChordMatchMode;
  beatPosition: number;
  fallbackRoot: number;
  fallbackScale: ScaleId;
  selectedPresetId: string;
  onSelectPreset: (presetId: string) => void;
  onChangeTotalBars: (bars: ChordGridBars) => void;
  onChangeMatchMode: (mode: ChordMatchMode) => void;
  onChangeChords: (next: ChordBlock[]) => void;
  onSeekBar?: (barIndex: number) => void;
  barsTooltip: TooltipSpec;
  matchModeTooltip: TooltipSpec;
  presetTooltip: TooltipSpec;
}

/** Active pointer drag operation on a chord block. */
type DragMode = 'move' | 'resize-left' | 'resize-right';

interface DragState {
  chordId: string;
  mode: DragMode;
  startClientX: number;
  origStartBar: number;
  origLengthBars: number;
  minStartBar: number;
  maxEndBar: number;
}

const QUICK_ROOTS = ['C', 'C#', 'D', 'Eb', 'E', 'F', 'F#', 'G', 'Ab', 'A', 'Bb', 'B'];
const QUICK_QUALITIES = [
  { label: 'Maj', suffix: '' },
  { label: 'm', suffix: 'm' },
  { label: '7', suffix: '7' },
  { label: 'maj7', suffix: 'maj7' },
  { label: 'm7', suffix: 'm7' },
  { label: 'sus4', suffix: 'sus4' },
  { label: 'dim', suffix: 'dim' },
  { label: 'aug', suffix: 'aug' },
];

const SUGGESTED_NEW_CHORDS = ['Am', 'F', 'C', 'G', 'Dm', 'Em', 'Bm', 'D', 'A', 'E'];

/** Computes the non-overlapping bar boundaries (`minStartBar`, `maxEndBar`) for dragging `chordId`. */
function computeNeighbors(chords: ChordBlock[], chordId: string, totalBars: number) {
  const sorted = [...chords].sort((a, b) => a.startBar - b.startBar);
  const idx = sorted.findIndex((c) => c.id === chordId);
  const prevEnd = idx > 0 ? sorted[idx - 1].startBar + sorted[idx - 1].lengthBars : 0;
  const nextStart = idx >= 0 && idx < sorted.length - 1 ? sorted[idx + 1].startBar : totalBars;
  return { minStartBar: prevEnd, maxEndBar: nextStart };
}

/** Returns the first unoccupied bar index in [0, totalBars - 1], or `null` if the grid is full. */
function findFirstOpenBar(chords: ChordBlock[], totalBars: number): number | null {
  const occupied = new Array<boolean>(totalBars).fill(false);
  for (const c of chords) {
    for (let b = c.startBar; b < Math.min(totalBars, c.startBar + c.lengthBars); b++) {
      if (b >= 0) occupied[b] = true;
    }
  }
  const idx = occupied.findIndex((occ) => !occ);
  return idx === -1 ? null : idx;
}

/** Calculates how many consecutive empty bars exist starting at `startBar` before the next chord or grid end. */
function maxSpanFromBar(chords: ChordBlock[], startBar: number, totalBars: number): number {
  let end = totalBars;
  for (const c of chords) {
    if (c.startBar > startBar && c.startBar < end) {
      end = c.startBar;
    }
  }
  return Math.max(1, end - startBar);
}

/** Interactive timeline editor for the Follow Chords progression track. */
export const ChordTrackGrid: React.FC<ChordTrackGridProps> = ({
  chords,
  totalBars,
  matchMode,
  beatPosition,
  fallbackRoot,
  fallbackScale,
  selectedPresetId,
  onSelectPreset,
  onChangeTotalBars,
  onChangeMatchMode,
  onChangeChords,
  onSeekBar,
  barsTooltip,
  matchModeTooltip,
  presetTooltip,
}) => {
  const tooltipsEnabled = useTooltipsEnabled();
  const [selectedId, setSelectedId] = useState<string | null>(chords[0]?.id ?? null);
  const [editingId, setEditingId] = useState<string | null>(null);
  const [draftName, setDraftName] = useState('');
  const [dragState, setDragState] = useState<DragState | null>(null);

  const trackRef = useRef<HTMLDivElement | null>(null);
  const inlineInputRef = useRef<HTMLInputElement | null>(null);

  const sortedChords = useMemo(
    () => [...chords].sort((a, b) => a.startBar - b.startBar),
    [chords]
  );

  // Keep selection valid if chords are replaced by a preset or deleted
  useEffect(() => {
    if (selectedId && !chords.some((c) => c.id === selectedId)) {
      setSelectedId(chords[0]?.id ?? null);
    }
  }, [chords, selectedId]);

  // Focus and select all text whenever inline chord renaming opens
  useEffect(() => {
    if (editingId && inlineInputRef.current) {
      inlineInputRef.current.focus();
      inlineInputRef.current.select();
    }
  }, [editingId]);

  const activeBar = getBarIndexForBeat(beatPosition, totalBars);
  const totalBeats = totalBars * 4;
  const playheadPct = ((((beatPosition % totalBeats) + totalBeats) % totalBeats) / totalBeats) * 100;

  const activeHarmony = resolveActiveHarmony(
    true,
    chords,
    totalBars,
    matchMode,
    beatPosition,
    fallbackRoot,
    fallbackScale
  );

  const fallbackScaleName = SCALES.find((s) => s.id === fallbackScale)?.name ?? fallbackScale;
  const fallbackKeyLabel = `${ROOT_NAMES[fallbackRoot] ?? 'C'} ${fallbackScaleName}`;

  const selectedChord = sortedChords.find((c) => c.id === selectedId) ?? null;
  const selectedParsed = selectedChord ? parseChordSymbol(selectedChord.name) : null;

  /** Saves an in-progress inline chord rename and closes the text field. */
  const commitInlineEdit = () => {
    if (!editingId) return;
    const cleaned = draftName.trim();
    if (cleaned) {
      onChangeChords(
        chords.map((c) => (c.id === editingId ? { ...c, name: cleaned } : c))
      );
    }
    setEditingId(null);
  };

  /** Inserts a new chord block at an empty bar and immediately opens inline rename. */
  const handleAddChordAtBar = (barIndex: number) => {
    const occupied = chords.some(
      (c) => barIndex >= c.startBar && barIndex < c.startBar + c.lengthBars
    );
    if (occupied) return;

    const available = maxSpanFromBar(chords, barIndex, totalBars);
    const defaultSpan = Math.min(available, 2);
    const nextName = SUGGESTED_NEW_CHORDS[chords.length % SUGGESTED_NEW_CHORDS.length];
    const newId = `ch-${Date.now()}-${Math.floor(Math.random() * 1000)}`;
    const newBlock: ChordBlock = {
      id: newId,
      name: nextName,
      startBar: barIndex,
      lengthBars: Math.max(1, defaultSpan),
    };
    onChangeChords([...chords, newBlock].sort((a, b) => a.startBar - b.startBar));
    setSelectedId(newId);
    setEditingId(newId);
    setDraftName(nextName);
  };

  /** Places a chord in the first open bar, or splits the longest chord if the grid is full. */
  const handleAddChordAuto = () => {
    const openBar = findFirstOpenBar(chords, totalBars);
    if (openBar !== null) {
      handleAddChordAtBar(openBar);
      return;
    }
    const longest = [...chords].sort((a, b) => b.lengthBars - a.lengthBars)[0];
    if (!longest || longest.lengthBars < 2) return;
    const firstHalf = Math.ceil(longest.lengthBars / 2);
    const secondHalf = longest.lengthBars - firstHalf;
    const newId = `ch-${Date.now()}-${Math.floor(Math.random() * 1000)}`;
    const nextName = SUGGESTED_NEW_CHORDS[chords.length % SUGGESTED_NEW_CHORDS.length];
    const updated = chords
      .map((c) => (c.id === longest.id ? { ...c, lengthBars: firstHalf } : c))
      .concat({
        id: newId,
        name: nextName,
        startBar: longest.startBar + firstHalf,
        lengthBars: secondHalf,
      })
      .sort((a, b) => a.startBar - b.startBar);
    onChangeChords(updated);
    setSelectedId(newId);
    setEditingId(newId);
    setDraftName(nextName);
  };

  /** Removes a chord block by ID and shifts selection to the next remaining chord. */
  const handleDeleteChord = (id: string) => {
    const next = chords.filter((c) => c.id !== id);
    onChangeChords(next);
    if (editingId === id) setEditingId(null);
    if (selectedId === id) setSelectedId(next[0]?.id ?? null);
  };

  /** Initiates a move or left/right edge resize drag while respecting neighboring chord bounds. */
  const startDrag = (
    e: React.PointerEvent,
    chord: ChordBlock,
    mode: DragMode
  ) => {
    e.stopPropagation();
    if (editingId === chord.id) return;
    setSelectedId(chord.id);
    const { minStartBar, maxEndBar } = computeNeighbors(chords, chord.id, totalBars);
    setDragState({
      chordId: chord.id,
      mode,
      startClientX: e.clientX,
      origStartBar: chord.startBar,
      origLengthBars: chord.lengthBars,
      minStartBar,
      maxEndBar,
    });
  };

  // Track window pointer movement while dragging/resizing a chord block across bar columns
  useEffect(() => {
    if (!dragState) return;

    const handlePointerMove = (e: PointerEvent) => {
      const trackEl = trackRef.current;
      if (!trackEl) return;
      const trackWidth = trackEl.getBoundingClientRect().width;
      if (trackWidth <= 0) return;
      const pxPerBar = trackWidth / totalBars;
      const deltaBars = Math.round((e.clientX - dragState.startClientX) / pxPerBar);

      onChangeChords(
        chords.map((c) => {
          if (c.id !== dragState.chordId) return c;
          if (dragState.mode === 'resize-right') {
            const maxLen = dragState.maxEndBar - dragState.origStartBar;
            const nextLen = Math.max(1, Math.min(maxLen, dragState.origLengthBars + deltaBars));
            return { ...c, lengthBars: nextLen };
          }
          if (dragState.mode === 'resize-left') {
            const origEnd = dragState.origStartBar + dragState.origLengthBars;
            const nextStart = Math.max(
              dragState.minStartBar,
              Math.min(origEnd - 1, dragState.origStartBar + deltaBars)
            );
            return { ...c, startBar: nextStart, lengthBars: origEnd - nextStart };
          }
          // Move body smoothly across non-overlapping gaps
          const maxStart = dragState.maxEndBar - dragState.origLengthBars;
          const nextStart = Math.max(
            dragState.minStartBar,
            Math.min(maxStart, dragState.origStartBar + deltaBars)
          );
          return { ...c, startBar: nextStart };
        })
      );
    };

    const handlePointerUp = () => {
      setDragState(null);
    };

    window.addEventListener('pointermove', handlePointerMove);
    window.addEventListener('pointerup', handlePointerUp);
    return () => {
      window.removeEventListener('pointermove', handlePointerMove);
      window.removeEventListener('pointerup', handlePointerUp);
    };
  }, [dragState, chords, totalBars, onChangeChords]);

  /** Supports Delete/Backspace keyboard removal of the selected chord block. */
  const handleGridKeyDown = (e: React.KeyboardEvent<HTMLDivElement>) => {
    if (editingId) return;
    if ((e.key === 'Delete' || e.key === 'Backspace') && selectedId) {
      e.preventDefault();
      handleDeleteChord(selectedId);
    }
  };

  /** Replaces the root pitch of the selected chord while preserving its quality suffix. */
  const applyQuickRoot = (rootText: string) => {
    if (!selectedChord) return;
    const match = selectedChord.name.trim().match(/^([A-Ga-g])([#b♯♭]?)(.*)$/);
    const existingSuffix = match ? match[3] : '';
    const nextName = `${rootText}${existingSuffix}`;
    onChangeChords(
      chords.map((c) => (c.id === selectedChord.id ? { ...c, name: nextName } : c))
    );
  };

  /** Replaces the quality suffix of the selected chord while preserving its root pitch. */
  const applyQuickQuality = (suffix: string) => {
    if (!selectedChord) return;
    const match = selectedChord.name.trim().match(/^([A-Ga-g])([#b♯♭]?)(.*)$/);
    const rootPart = match ? `${match[1].toUpperCase()}${match[2]}` : 'C';
    const nextName = `${rootPart}${suffix}`;
    onChangeChords(
      chords.map((c) => (c.id === selectedChord.id ? { ...c, name: nextName } : c))
    );
  };

  const canAddMore =
    findFirstOpenBar(chords, totalBars) !== null ||
    chords.some((c) => c.lengthBars >= 2);

  return (
    <section
      onKeyDown={handleGridKeyDown}
      tabIndex={0}
      aria-label="Chord Progression Grid"
      className="brushed-steel-recessed rounded-[4px] border border-[#8c929a] px-3.5 py-2 focus:outline-none focus-visible:ring-2 focus-visible:ring-amber-600/70"
    >
      {/* Top Toolbar */}
      <div className="flex flex-wrap items-center justify-between gap-2 pb-1.5 mb-2 border-b border-[#9da3ab]">
        <div className="flex flex-wrap items-baseline gap-2.5 min-w-0">
          <h2 className="font-display text-xs font-bold tracking-[0.1em] text-[#282b2f] uppercase whitespace-nowrap">
            Chord Progression Grid
          </h2>
          <span className="font-mono-tech text-[10.5px] text-[#35393f] whitespace-nowrap">
            Bar {activeBar + 1}/{totalBars} ·{' '}
            {activeHarmony.fromChord
              ? `Following ${activeHarmony.chordName} (${activeHarmony.qualityLabel})`
              : `Fallback ${fallbackKeyLabel}`}
          </span>
        </div>

        <div className="flex flex-wrap items-center gap-2.5">
          {/* Popular Chord Progressions Dropdown (transposed to selected Root key) */}
          <ControlTooltip tooltip={presetTooltip}>
            <label className="flex items-center gap-1.5">
              <span className="text-[10px] font-semibold text-[#31353a] whitespace-nowrap">
                Progressions ({ROOT_NAMES[fallbackRoot] ?? 'C'})
              </span>
              <select
                value={selectedPresetId}
                onChange={(e) => {
                  if (e.target.value) onSelectPreset(e.target.value);
                }}
                aria-label="Popular Chord Progressions"
                className="bg-[#181a1d] text-[#f3be59] font-mono-tech text-[11px] px-2 py-1 rounded-[3px] border border-[#555b63] max-w-[275px] cursor-pointer"
              >
                <option value="" className="bg-[#181a1d] text-[#9ea6b0]">
                  Custom / Load Progression…
                </option>
                {CHORD_PROGRESSION_CATEGORIES.map((category) => (
                  <optgroup
                    key={category}
                    label={category}
                    className="bg-[#121417] text-[#a7b0ba] font-semibold"
                  >
                    {CHORD_PROGRESSION_PRESETS.filter((p) => p.category === category).map((preset) => {
                      const chordList = getProgressionChordNames(preset, fallbackRoot).join(' – ');
                      return (
                        <option
                          key={preset.id}
                          value={preset.id}
                          className="bg-[#181a1d] text-[#f2f4f7]"
                        >
                          {preset.roman} ({chordList}) · {preset.name}
                        </option>
                      );
                    })}
                  </optgroup>
                ))}
              </select>
            </label>
          </ControlTooltip>

          {/* 8 / 16 / 32 Bar Length Selector */}
          <ControlTooltip tooltip={barsTooltip}>
            <div className="flex items-center gap-1.5">
              <span className="text-[10px] font-semibold text-[#31353a] whitespace-nowrap">
                Length
              </span>
              <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
                {([8, 16, 32] as const).map((bars) => (
                  <button
                    key={bars}
                    type="button"
                    onClick={() => onChangeTotalBars(bars)}
                    className={`px-2 py-0.5 text-[10.5px] font-mono-tech font-semibold rounded-[2px] transition-colors whitespace-nowrap cursor-pointer ${
                      totalBars === bars
                        ? 'bg-[#1a1c1f] text-[#f3b64c]'
                        : 'text-[#282b30] hover:bg-[#b8bec5]'
                    }`}
                  >
                    {bars}B
                  </button>
                ))}
              </div>
            </div>
          </ControlTooltip>

          {/* Harmonic Alignment Mode */}
          <ControlTooltip tooltip={matchModeTooltip}>
            <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
              {(
                [
                  { id: 'scale', label: 'Follow Key' },
                  { id: 'chord-tones', label: 'Chord Tones' },
                ] as const
              ).map((m) => (
                <button
                  key={m.id}
                  type="button"
                  onClick={() => onChangeMatchMode(m.id)}
                  className={`px-2 py-0.5 text-[10.5px] font-mono-tech font-semibold rounded-[2px] transition-colors whitespace-nowrap cursor-pointer ${
                    matchMode === m.id
                      ? 'bg-[#1a1c1f] text-[#f3b64c]'
                      : 'text-[#282b30] hover:bg-[#b8bec5]'
                  }`}
                >
                  {m.label}
                </button>
              ))}
            </div>
          </ControlTooltip>

          <button
            type="button"
            disabled={!canAddMore}
            onClick={handleAddChordAuto}
            className="flex items-center gap-1 px-2.5 py-1 rounded-[3px] bg-[#1a1c1f] hover:bg-[#272b30] text-[#f3be59] border border-[#4e545d] font-mono-tech text-[10.5px] font-semibold transition-colors whitespace-nowrap cursor-pointer disabled:opacity-40"
          >
            <Plus className="w-3 h-3" />
            Add Chord
          </button>

          <button
            type="button"
            disabled={chords.length === 0}
            onClick={() => {
              onChangeChords([]);
              setSelectedId(null);
              setEditingId(null);
            }}
            className="px-2 py-1 rounded-[3px] bg-[#c2c6cc] hover:bg-[#d1d5db] text-[#282b30] border border-[#787e86] font-mono-tech text-[10.5px] font-semibold transition-colors whitespace-nowrap cursor-pointer disabled:opacity-40"
          >
            Clear
          </button>
        </div>
      </div>

      {/* Scrollable Horizontal Bar Timeline */}
      <div className="overflow-x-auto pb-1">
        <div
          className={
            totalBars === 32
              ? 'min-w-[1040px]'
              : totalBars === 16
              ? 'min-w-[740px]'
              : 'min-w-[520px]'
          }
        >
          {/* Bar Ruler (click any bar to cue playhead; syncs to DAW playhead in VST3/AU) */}
          <div
            className="grid border-x border-t border-[#3b414a] rounded-t-[3px] bg-[#14171a] select-none"
            style={{ gridTemplateColumns: `repeat(${totalBars}, minmax(0, 1fr))` }}
          >
            {Array.from({ length: totalBars }, (_, barIdx) => {
              const isPhraseStart = barIdx > 0 && barIdx % 4 === 0;
              const isCurrent = barIdx === activeBar;
              return (
                <button
                  key={barIdx}
                  type="button"
                  onClick={() => onSeekBar?.(barIdx)}
                  title={
                    tooltipsEnabled
                      ? `Click to cue playhead to Bar ${barIdx + 1} (syncs to DAW playhead automatically in VST3/AU)`
                      : undefined
                  }
                  className={`py-1 px-1 text-center font-mono-tech text-[9.5px] leading-none border-r last:border-r-0 transition-colors cursor-pointer ${
                    isPhraseStart ? 'border-l border-l-[#4e5764]' : ''
                  } ${
                    isCurrent
                      ? 'bg-[#2b2213] text-[#fbbf24] font-bold border-r-[#3a3529]'
                      : 'text-[#87929e] hover:bg-[#1e242c] hover:text-[#e2e8f0] border-r-[#232830]'
                  }`}
                >
                  {barIdx + 1}
                </button>
              );
            })}
          </div>

          {/* Interactive Chord Track Lane */}
          <div
            ref={trackRef}
            className="relative h-[52px] bg-[#0b0e11] border border-[#3b414a] rounded-b-[3px] overflow-hidden select-none"
          >
            {/* Clickable Empty Bar Cells */}
            <div
              className="absolute inset-0 grid"
              style={{ gridTemplateColumns: `repeat(${totalBars}, minmax(0, 1fr))` }}
            >
              {Array.from({ length: totalBars }, (_, barIdx) => {
                const isPhraseStart = barIdx > 0 && barIdx % 4 === 0;
                const isCurrent = barIdx === activeBar;
                return (
                  <button
                    key={barIdx}
                    type="button"
                    onClick={() => handleAddChordAtBar(barIdx)}
                    title={tooltipsEnabled ? `Click to add a chord at Bar ${barIdx + 1}` : undefined}
                    className={`group h-full border-r last:border-r-0 flex items-center justify-center transition-colors cursor-pointer ${
                      isPhraseStart ? 'border-l border-l-[#3c4552]' : ''
                    } ${
                      isCurrent
                        ? 'bg-[#f59e0b]/[0.06] border-r-[#2b3038]'
                        : 'hover:bg-[#192028] border-r-[#1d2229]'
                    }`}
                  >
                    <Plus className="w-3 h-3 text-[#4b5866] opacity-0 group-hover:opacity-100 transition-opacity" />
                  </button>
                );
              })}
            </div>

            {/* Draggable & Resizable Chord Blocks */}
            {sortedChords.map((chord) => {
              const parsed = parseChordSymbol(chord.name);
              const toneList = parsed.valid ? getChordToneNames(parsed).join(' ') : 'Invalid';
              const leftPct = (chord.startBar / totalBars) * 100;
              const widthPct = (chord.lengthBars / totalBars) * 100;
              const isSelected = chord.id === selectedId;
              const isPlayingHere =
                activeBar >= chord.startBar && activeBar < chord.startBar + chord.lengthBars;
              const isEditing = editingId === chord.id;
              const isDraggingThis = dragState?.chordId === chord.id;

              return (
                <div
                  key={chord.id}
                  onPointerDown={(e) => startDrag(e, chord, 'move')}
                  onDoubleClick={(e) => {
                    e.stopPropagation();
                    setSelectedId(chord.id);
                    setEditingId(chord.id);
                    setDraftName(chord.name);
                  }}
                  style={{
                    left: `calc(${leftPct}% + 2px)`,
                    width: `calc(${widthPct}% - 4px)`,
                  }}
                  className={`absolute top-1.5 bottom-1.5 rounded-[3px] border flex flex-col justify-center items-center px-2 transition-colors ${
                    isDraggingThis ? 'cursor-grabbing z-20' : 'cursor-grab z-10'
                  } ${
                    !parsed.valid
                      ? 'bg-[#361717] border-[#b91c1c] text-[#fca5a5]'
                      : isPlayingHere
                      ? 'bg-[#2c2110] border-[#f59e0b] text-[#fffbeb] shadow-[inset_0_0_12px_rgba(245,158,11,0.28)]'
                      : isSelected
                      ? 'bg-[#1a252d] border-[#5eead4] text-[#f0fdfa]'
                      : 'bg-[#161c22] hover:bg-[#1d252e] border-[#4b5663] text-[#e5e9ef]'
                  }`}
                >
                  {/* Left Drag Handle */}
                  <div
                    onPointerDown={(e) => startDrag(e, chord, 'resize-left')}
                    title={tooltipsEnabled ? 'Drag left edge to adjust start bar' : undefined}
                    className="absolute left-0 top-0 bottom-0 w-2 cursor-ew-resize flex items-center justify-center group/lh"
                  >
                    <span className="w-[2px] h-5 rounded-full bg-[#64748b]/50 group-hover/lh:bg-[#fbbf24]" />
                  </div>

                  {/* Right Drag Handle */}
                  <div
                    onPointerDown={(e) => startDrag(e, chord, 'resize-right')}
                    title={tooltipsEnabled ? 'Drag right edge to resize chord bar length' : undefined}
                    className="absolute right-0 top-0 bottom-0 w-2 cursor-ew-resize flex items-center justify-center group/rh"
                  >
                    <span className="w-[2px] h-5 rounded-full bg-[#64748b]/50 group-hover/rh:bg-[#fbbf24]" />
                  </div>

                  {/* Delete Button */}
                  <button
                    type="button"
                    aria-label={`Delete chord ${chord.name}`}
                    title={tooltipsEnabled ? 'Delete chord' : undefined}
                    onPointerDown={(e) => e.stopPropagation()}
                    onClick={(e) => {
                      e.stopPropagation();
                      handleDeleteChord(chord.id);
                    }}
                    className="absolute top-0.5 right-1.5 p-0.5 rounded-[2px] text-[#94a3b8] hover:text-[#fca5a5] hover:bg-black/40 cursor-pointer"
                  >
                    <X className="w-2.5 h-2.5" />
                  </button>

                  {/* Chord Name (click/double-click to type inline) */}
                  {isEditing ? (
                    <input
                      ref={inlineInputRef}
                      type="text"
                      value={draftName}
                      onPointerDown={(e) => e.stopPropagation()}
                      onChange={(e) => setDraftName(e.target.value)}
                      onBlur={commitInlineEdit}
                      onKeyDown={(e) => {
                        e.stopPropagation();
                        if (e.key === 'Enter') commitInlineEdit();
                        if (e.key === 'Escape') setEditingId(null);
                      }}
                      placeholder="Am"
                      className="w-full max-w-[78px] bg-[#090c0f] text-[#fde047] font-mono-tech text-xs font-bold text-center px-1 py-0.5 rounded-[2px] border border-[#f59e0b] focus:outline-none"
                    />
                  ) : (
                    <button
                      type="button"
                      onPointerDown={(e) => e.stopPropagation()}
                      onClick={(e) => {
                        e.stopPropagation();
                        setSelectedId(chord.id);
                        setEditingId(chord.id);
                        setDraftName(chord.name);
                      }}
                      title={
                        tooltipsEnabled
                          ? 'Click to rename chord (e.g. A, Am, Bm, F#m7, Cmaj7, G7)'
                          : undefined
                      }
                      className="font-mono-tech text-xs font-bold tracking-tight leading-tight truncate max-w-full hover:underline cursor-text"
                    >
                      {chord.name}
                    </button>
                  )}

                  {/* Chord tones & span readout */}
                  <span className="font-mono-tech text-[9px] text-[#94a3b8] truncate max-w-full mt-0.5">
                    {toneList} · {chord.lengthBars}B
                  </span>
                </div>
              );
            })}

            {/* Live Moving Playhead Line */}
            <div
              className="pointer-events-none absolute top-0 bottom-0 w-[2px] bg-[#fbbf24] shadow-[0_0_8px_rgba(251,191,36,0.85)] z-30"
              style={{ left: `${playheadPct}%` }}
            />
          </div>
        </div>
      </div>

      {/* Bottom Quick-Edit & Instructions Strip */}
      <div className="mt-1.5 pt-1.5 border-t border-[#9da3ab] flex flex-wrap items-center justify-between gap-2">
        {selectedChord ? (
          <div className="flex flex-wrap items-center gap-2.5">
            <label className="flex items-center gap-1.5">
              <span className="text-[10px] font-semibold text-[#31353a] whitespace-nowrap">
                Chord
              </span>
              <input
                type="text"
                value={selectedChord.name}
                onChange={(e) => {
                  const val = e.target.value;
                  onChangeChords(
                    chords.map((c) => (c.id === selectedChord.id ? { ...c, name: val } : c))
                  );
                }}
                placeholder="Am, Bm, G7..."
                className="w-[82px] bg-[#181a1d] text-[#f3be59] font-mono-tech text-xs font-semibold px-2 py-1 rounded-[3px] border border-[#555b63] focus:outline-none focus:border-amber-500"
              />
            </label>

            {/* Quick Root Picker */}
            <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
              {QUICK_ROOTS.map((r) => {
                const isRootActive =
                  selectedParsed?.valid &&
                  selectedParsed.rootSemitone === parseChordSymbol(r).rootSemitone;
                return (
                  <button
                    key={r}
                    type="button"
                    onClick={() => applyQuickRoot(r)}
                    className={`px-1.5 py-0.5 font-mono-tech text-[10px] font-semibold rounded-[2px] cursor-pointer transition-colors ${
                      isRootActive
                        ? 'bg-[#1a1c1f] text-[#f3b64c]'
                        : 'text-[#282b30] hover:bg-[#b8bec5]'
                    }`}
                  >
                    {r}
                  </button>
                );
              })}
            </div>

            {/* Quick Quality Picker */}
            <div className="flex items-center bg-[#a8aeb5] p-0.5 rounded-[3px] border border-[#7a8088]">
              {QUICK_QUALITIES.map((q) => (
                <button
                  key={q.label}
                  type="button"
                  onClick={() => applyQuickQuality(q.suffix)}
                  className="px-1.5 py-0.5 font-mono-tech text-[10px] font-semibold rounded-[2px] text-[#282b30] hover:bg-[#1a1c1f] hover:text-[#f3b64c] cursor-pointer transition-colors whitespace-nowrap"
                >
                  {q.label}
                </button>
              ))}
            </div>

            <span className="font-mono-tech text-[10px] text-[#42474f] whitespace-nowrap">
              Bars {selectedChord.startBar + 1}
              {selectedChord.lengthBars > 1
                ? `–${selectedChord.startBar + selectedChord.lengthBars}`
                : ''}{' '}
              ({selectedChord.lengthBars}B)
            </span>

            <button
              type="button"
              onClick={() => handleDeleteChord(selectedChord.id)}
              className="flex items-center gap-1 px-2 py-1 rounded-[3px] bg-[#c2c6cc] hover:bg-[#fca5a5]/40 text-[#6e1c1c] border border-[#8e7474] font-mono-tech text-[10px] font-semibold cursor-pointer whitespace-nowrap"
            >
              <Trash2 className="w-3 h-3" />
              Delete
            </button>
          </div>
        ) : (
          <span className="font-mono-tech text-[10.5px] text-[#454a52]">
            Click any empty bar above or press Add Chord to place chords. Drag block edges to fit bars.
          </span>
        )}

        <span className="font-mono-tech text-[10px] text-[#4c5158] whitespace-nowrap hidden xl:inline">
          Click empty bar to add · Drag edges to stretch bars · Click name to type (A, Am, Bm, G7, Cmaj7)
        </span>
      </div>
    </section>
  );
};
