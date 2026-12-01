/**
 * Source inspection and ZIP export modal allowing users to browse, copy, or
 * download the complete open-source SEQ Lens JUCE 8 C++17 VST3/AU project,
 * MIT license, and GitHub Actions build workflow directly from the Web Studio.
 */
import React, { useState } from 'react';
import { Copy, Check, Download, X } from 'lucide-react';
import { createZipBlob } from '../engine/zipBuilder';

// Load exact repository MIT license, JUCE C++ sources, and GitHub Actions workflow via Vite raw imports
import licenseTxt from '../../LICENSE?raw';
import workflowYml from '../../.github/workflows/build-seq-lens.yml?raw';
import cmakeLists from '../../juce/CMakeLists.txt?raw';
import scaleQuantizerH from '../../juce/Source/ScaleQuantizer.h?raw';
import chordTrackH from '../../juce/Source/ChordTrack.h?raw';
import loopCaptureH from '../../juce/Source/LoopCaptureBuffer.h?raw';
import seqEnginesH from '../../juce/Source/SequencerEngines.h?raw';
import seqEnginesCpp from '../../juce/Source/SequencerEngines.cpp?raw';
import analogLnfH from '../../juce/Source/AnalogLookAndFeel.h?raw';
import analogLnfCpp from '../../juce/Source/AnalogLookAndFeel.cpp?raw';
import midiLensH from '../../juce/Source/MidiLensComponent.h?raw';
import midiLensCpp from '../../juce/Source/MidiLensComponent.cpp?raw';
import processorH from '../../juce/Source/PluginProcessor.h?raw';
import processorCpp from '../../juce/Source/PluginProcessor.cpp?raw';
import editorH from '../../juce/Source/PluginEditor.h?raw';
import editorCpp from '../../juce/Source/PluginEditor.cpp?raw';

interface SourceFileItem {
  path: string;
  label: string;
  content: string;
}

/** Ordered list of repository files exposed in the viewer and bundled into the exported ZIP. */
const SOURCE_FILES: SourceFileItem[] = [
  { path: 'LICENSE', label: 'LICENSE (MIT)', content: licenseTxt },
  { path: '.github/workflows/build-seq-lens.yml', label: 'GitHub Actions CI/CD (.yml)', content: workflowYml },
  { path: 'juce/CMakeLists.txt', label: 'CMakeLists.txt (JUCE 8)', content: cmakeLists },
  { path: 'juce/Source/PluginProcessor.h', label: 'PluginProcessor.h', content: processorH },
  { path: 'juce/Source/PluginProcessor.cpp', label: 'PluginProcessor.cpp', content: processorCpp },
  { path: 'juce/Source/PluginEditor.h', label: 'PluginEditor.h', content: editorH },
  { path: 'juce/Source/PluginEditor.cpp', label: 'PluginEditor.cpp', content: editorCpp },
  { path: 'juce/Source/SequencerEngines.h', label: 'SequencerEngines.h', content: seqEnginesH },
  { path: 'juce/Source/SequencerEngines.cpp', label: 'SequencerEngines.cpp', content: seqEnginesCpp },
  { path: 'juce/Source/AnalogLookAndFeel.h', label: 'AnalogLookAndFeel.h', content: analogLnfH },
  { path: 'juce/Source/AnalogLookAndFeel.cpp', label: 'AnalogLookAndFeel.cpp', content: analogLnfCpp },
  { path: 'juce/Source/MidiLensComponent.h', label: 'MidiLensComponent.h', content: midiLensH },
  { path: 'juce/Source/MidiLensComponent.cpp', label: 'MidiLensComponent.cpp', content: midiLensCpp },
  { path: 'juce/Source/ScaleQuantizer.h', label: 'ScaleQuantizer.h', content: scaleQuantizerH },
  { path: 'juce/Source/ChordTrack.h', label: 'ChordTrack.h', content: chordTrackH },
  { path: 'juce/Source/LoopCaptureBuffer.h', label: 'LoopCaptureBuffer.h', content: loopCaptureH },
];

interface CodeExportModalProps {
  open: boolean;
  onClose: () => void;
}

/** Modal dialog displaying repository source files with one-click copy and ZIP download. */
export const CodeExportModal: React.FC<CodeExportModalProps> = ({ open, onClose }) => {
  const [selectedPath, setSelectedPath] = useState<string>(SOURCE_FILES[0].path);
  const [copied, setCopied] = useState(false);

  if (!open) return null;

  const activeFile = SOURCE_FILES.find((f) => f.path === selectedPath) ?? SOURCE_FILES[0];

  /** Copies the currently inspected file's text to the clipboard. */
  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(activeFile.content);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 1800);
    } catch {
      // Clipboard blocked in sandbox fallback ignored cleanly
    }
  };

  /** Packs all listed repository files into an uncompressed ZIP and triggers browser download. */
  const handleDownloadZip = () => {
    const blob = createZipBlob(
      SOURCE_FILES.map((f) => ({ path: f.path, content: f.content }))
    );
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = 'SEQ-Lens-DazCorp-JUCE-VST-AU.zip';
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    URL.revokeObjectURL(url);
  };

  return (
    <div
      className="fixed inset-0 z-50 bg-black/75 flex items-center justify-center p-4"
      role="dialog"
      aria-modal="true"
      aria-label="JUCE C++ VST3 AU Source and GitHub Actions Workflow"
    >
      <div className="w-full max-w-6xl h-[84vh] bg-[#16181b] border border-[#4c525a] rounded-[6px] shadow-2xl flex flex-col overflow-hidden text-[#e6e8eb]">
        {/* Header */}
        <div className="flex items-center justify-between gap-4 px-5 py-3.5 border-b border-[#2e333a] bg-[#1d2024]">
          <div className="min-w-0">
            <h2 className="font-display text-xl font-bold tracking-wide text-[#f2f4f7]">
              SEQ Lens Native VST3 / AU MIDI FX Build Package
            </h2>
            <p className="text-xs text-[#9ea6b0] mt-0.5">
              Daz Corp · MIT Open Source · JUCE 8 C++17 · AU MIDI Processor (Logic Pro MIDI FX) · macOS Universal .pkg + Windows x64 VST3
            </p>
          </div>
          <div className="flex items-center gap-2.5 shrink-0">
            <button
              type="button"
              onClick={handleDownloadZip}
              className="flex items-center gap-2 px-4 py-2 rounded-[4px] bg-[#c9761c] hover:bg-[#dc8624] text-[#121315] text-xs font-semibold transition-colors whitespace-nowrap cursor-pointer"
            >
              <Download className="w-3.5 h-3.5" />
              Download JUCE Project (.zip)
            </button>
            <button
              type="button"
              onClick={onClose}
              aria-label="Close source viewer"
              className="p-2 rounded-[4px] bg-[#292d33] hover:bg-[#363c44] text-[#d5dbe2] transition-colors cursor-pointer"
            >
              <X className="w-4 h-4" />
            </button>
          </div>
        </div>

        {/* Body Split */}
        <div className="flex-1 flex min-h-0">
          {/* File Tree */}
          <aside className="w-64 shrink-0 border-r border-[#2b3037] bg-[#121417] overflow-y-auto p-2.5">
            <div className="text-[11px] font-semibold text-[#8c949f] px-2 pb-2">
              Repository Files ({SOURCE_FILES.length})
            </div>
            <div className="flex flex-col gap-0.5">
              {SOURCE_FILES.map((file) => {
                const isSelected = file.path === activeFile.path;
                return (
                  <button
                    key={file.path}
                    type="button"
                    onClick={() => setSelectedPath(file.path)}
                    className={`text-left px-2.5 py-2 rounded-[3px] text-xs font-mono-tech truncate transition-colors cursor-pointer ${
                      isSelected
                        ? 'bg-[#c9761c]/20 text-[#f5b95b] border border-[#c9761c]/45'
                        : 'text-[#b8c0ca] hover:bg-[#1e2228] border border-transparent'
                    }`}
                    title={file.path}
                  >
                    {file.label}
                  </button>
                );
              })}
            </div>
          </aside>

          {/* Code Viewer */}
          <div className="flex-1 flex flex-col min-w-0 bg-[#0d0f12]">
            <div className="flex items-center justify-between px-4 py-2 border-b border-[#252a30] bg-[#14171b]">
              <span className="font-mono-tech text-xs text-[#cfd6df] truncate">{activeFile.path}</span>
              <button
                type="button"
                onClick={handleCopy}
                className="flex items-center gap-1.5 px-3 py-1 rounded-[3px] bg-[#252930] hover:bg-[#313740] text-xs text-[#e2e7ed] transition-colors whitespace-nowrap cursor-pointer"
              >
                {copied ? <Check className="w-3.5 h-3.5 text-emerald-400" /> : <Copy className="w-3.5 h-3.5" />}
                {copied ? 'Copied' : 'Copy File'}
              </button>
            </div>
            <pre className="flex-1 overflow-auto p-4 font-mono-tech text-[12px] leading-relaxed text-[#d7dee8]">
              <code>{activeFile.content}</code>
            </pre>
          </div>
        </div>
      </div>
    </div>
  );
};
