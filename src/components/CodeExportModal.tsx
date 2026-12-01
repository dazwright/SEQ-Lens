/**
 * Source inspection and ZIP export modal allowing users to browse, copy, or
 * download the complete open-source SEQ Lens JUCE 8 C++17 VST3/AU project,
 * MIT license, and GitHub Actions build workflow directly from the Web Studio.
 */
import React, { useState } from 'react';
import { Copy, Check, Download, X } from 'lucide-react';
import { createZipBlob, ZipEntryInput } from '../engine/zipBuilder';

// Load exact repository MIT license, JUCE C++ sources, GitHub Actions workflow, and installer scripts via Vite raw imports
import licenseTxt from '../../LICENSE?raw';
import workflowYml from '../../.github/workflows/build-seq-lens.yml?raw';
import macDistributionXml from '../../installer/macos/distribution.xml?raw';
import macWelcomeHtml from '../../installer/macos/welcome.html?raw';
import winInnoScript from '../../installer/windows/seq-lens.iss?raw';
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

// Binary Daz Corp logo assets used by macOS .pkg, Windows Inno Setup .exe, and Standalone icons
import dazLogoPngUrl from '../../installer/assets/daz-corp-logo.png?url';
import macBgPngUrl from '../../installer/macos/background.png?url';
import winSidebarBmpUrl from '../../installer/windows/wizard-sidebar.bmp?url';
import winSmallBmpUrl from '../../installer/windows/wizard-small.bmp?url';
import winIconIcoUrl from '../../installer/windows/daz-corp.ico?url';

interface SourceFileItem {
  path: string;
  label: string;
  kind: 'text' | 'image';
  content?: string;
  assetUrl?: string;
  imageNote?: string;
}

/** Ordered list of repository files exposed in the viewer and bundled into the exported ZIP. */
const SOURCE_FILES: SourceFileItem[] = [
  { path: 'LICENSE', label: 'LICENSE (MIT)', kind: 'text', content: licenseTxt },
  { path: '.github/workflows/build-seq-lens.yml', label: 'GitHub Actions CI/CD (.yml)', kind: 'text', content: workflowYml },
  { path: 'installer/macos/distribution.xml', label: 'macOS Installer distribution.xml', kind: 'text', content: macDistributionXml },
  { path: 'installer/macos/welcome.html', label: 'macOS Installer welcome.html', kind: 'text', content: macWelcomeHtml },
  { path: 'installer/windows/seq-lens.iss', label: 'Windows Installer (Inno Setup .iss)', kind: 'text', content: winInnoScript },
  {
    path: 'installer/assets/daz-corp-logo.png',
    label: 'Daz Corp Logo (512px PNG)',
    kind: 'image',
    assetUrl: dazLogoPngUrl,
    imageNote: 'Used in the macOS Installer welcome banner and Standalone app icon on macOS & Windows.',
  },
  {
    path: 'installer/macos/background.png',
    label: 'macOS Installer Sidebar Badge',
    kind: 'image',
    assetUrl: macBgPngUrl,
    imageNote: '176x176 rounded Daz Corp badge displayed in the bottom-left of macOS Installer.app (Light & Dark Mode).',
  },
  {
    path: 'installer/windows/wizard-sidebar.bmp',
    label: 'Windows Wizard Sidebar (164x314)',
    kind: 'image',
    assetUrl: winSidebarBmpUrl,
    imageNote: '24-bit BMP displayed on the Welcome and Finish pages of the Windows Inno Setup installer.',
  },
  {
    path: 'installer/windows/wizard-small.bmp',
    label: 'Windows Wizard Header (55x55)',
    kind: 'image',
    assetUrl: winSmallBmpUrl,
    imageNote: '24-bit BMP displayed in the top-right header of inner Windows installer wizard pages.',
  },
  {
    path: 'installer/windows/daz-corp.ico',
    label: 'Windows Installer Icon (.ico)',
    kind: 'image',
    assetUrl: winIconIcoUrl,
    imageNote: 'Multi-resolution Windows icon (16px to 256px) embedded into Setup.exe and Apps & Features.',
  },
  { path: 'juce/CMakeLists.txt', label: 'CMakeLists.txt (JUCE 8)', kind: 'text', content: cmakeLists },
  { path: 'juce/Source/PluginProcessor.h', label: 'PluginProcessor.h', kind: 'text', content: processorH },
  { path: 'juce/Source/PluginProcessor.cpp', label: 'PluginProcessor.cpp', kind: 'text', content: processorCpp },
  { path: 'juce/Source/PluginEditor.h', label: 'PluginEditor.h', kind: 'text', content: editorH },
  { path: 'juce/Source/PluginEditor.cpp', label: 'PluginEditor.cpp', kind: 'text', content: editorCpp },
  { path: 'juce/Source/SequencerEngines.h', label: 'SequencerEngines.h', kind: 'text', content: seqEnginesH },
  { path: 'juce/Source/SequencerEngines.cpp', label: 'SequencerEngines.cpp', kind: 'text', content: seqEnginesCpp },
  { path: 'juce/Source/AnalogLookAndFeel.h', label: 'AnalogLookAndFeel.h', kind: 'text', content: analogLnfH },
  { path: 'juce/Source/AnalogLookAndFeel.cpp', label: 'AnalogLookAndFeel.cpp', kind: 'text', content: analogLnfCpp },
  { path: 'juce/Source/MidiLensComponent.h', label: 'MidiLensComponent.h', kind: 'text', content: midiLensH },
  { path: 'juce/Source/MidiLensComponent.cpp', label: 'MidiLensComponent.cpp', kind: 'text', content: midiLensCpp },
  { path: 'juce/Source/ScaleQuantizer.h', label: 'ScaleQuantizer.h', kind: 'text', content: scaleQuantizerH },
  { path: 'juce/Source/ChordTrack.h', label: 'ChordTrack.h', kind: 'text', content: chordTrackH },
  { path: 'juce/Source/LoopCaptureBuffer.h', label: 'LoopCaptureBuffer.h', kind: 'text', content: loopCaptureH },
];

interface CodeExportModalProps {
  open: boolean;
  onClose: () => void;
}

/** Modal dialog displaying repository source files and installer assets with one-click copy and ZIP download. */
export const CodeExportModal: React.FC<CodeExportModalProps> = ({ open, onClose }) => {
  const [selectedPath, setSelectedPath] = useState<string>(SOURCE_FILES[0].path);
  const [copied, setCopied] = useState(false);
  const [downloading, setDownloading] = useState(false);

  if (!open) return null;

  const activeFile = SOURCE_FILES.find((f) => f.path === selectedPath) ?? SOURCE_FILES[0];

  /** Copies the currently inspected text file's contents to the clipboard. */
  const handleCopy = async () => {
    if (activeFile.kind !== 'text' || activeFile.content === undefined) return;
    try {
      await navigator.clipboard.writeText(activeFile.content);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 1800);
    } catch {
      // Clipboard blocked in sandbox fallback ignored cleanly
    }
  };

  /** Packs all listed text sources and binary installer logo assets into an uncompressed ZIP and downloads it. */
  const handleDownloadZip = async () => {
    if (downloading) return;
    setDownloading(true);
    try {
      const entries: ZipEntryInput[] = await Promise.all(
        SOURCE_FILES.map(async (f): Promise<ZipEntryInput> => {
          if (f.kind === 'image' && f.assetUrl) {
            const resp = await fetch(f.assetUrl);
            const buf = await resp.arrayBuffer();
            return { path: f.path, content: new Uint8Array(buf) };
          }
          return { path: f.path, content: f.content ?? '' };
        })
      );

      const blob = createZipBlob(entries);
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = 'SEQ-Lens-DazCorp-JUCE-VST-AU.zip';
      document.body.appendChild(a);
      a.click();
      document.body.removeChild(a);
      URL.revokeObjectURL(url);
    } finally {
      setDownloading(false);
    }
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
              Daz Corp · MIT Open Source · JUCE 8 C++17 · Branded macOS Universal .pkg + Windows x64 .exe Installer & VST3
            </p>
          </div>
          <div className="flex items-center gap-2.5 shrink-0">
            <button
              type="button"
              onClick={handleDownloadZip}
              disabled={downloading}
              className="flex items-center gap-2 px-4 py-2 rounded-[4px] bg-[#c9761c] hover:bg-[#dc8624] disabled:opacity-60 text-[#121315] text-xs font-semibold transition-colors whitespace-nowrap cursor-pointer"
            >
              <Download className="w-3.5 h-3.5" />
              {downloading ? 'Packing ZIP…' : 'Download JUCE Project (.zip)'}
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

          {/* Code / Asset Viewer */}
          <div className="flex-1 flex flex-col min-w-0 bg-[#0d0f12]">
            <div className="flex items-center justify-between px-4 py-2 border-b border-[#252a30] bg-[#14171b]">
              <span className="font-mono-tech text-xs text-[#cfd6df] truncate">{activeFile.path}</span>
              {activeFile.kind === 'text' && (
                <button
                  type="button"
                  onClick={handleCopy}
                  className="flex items-center gap-1.5 px-3 py-1 rounded-[3px] bg-[#252930] hover:bg-[#313740] text-xs text-[#e2e7ed] transition-colors whitespace-nowrap cursor-pointer"
                >
                  {copied ? <Check className="w-3.5 h-3.5 text-emerald-400" /> : <Copy className="w-3.5 h-3.5" />}
                  {copied ? 'Copied' : 'Copy File'}
                </button>
              )}
            </div>

            {activeFile.kind === 'image' && activeFile.assetUrl ? (
              <div className="flex-1 flex flex-col items-center justify-center gap-4 p-8 overflow-auto">
                <div className="p-6 rounded-[6px] border border-[#2c313a] bg-[#181b20]">
                  <img
                    src={activeFile.assetUrl}
                    alt={activeFile.label}
                    className="max-w-[320px] max-h-[340px] object-contain block mx-auto"
                  />
                </div>
                {activeFile.imageNote && (
                  <p className="text-xs text-[#9ea6b0] text-center max-w-md">{activeFile.imageNote}</p>
                )}
              </div>
            ) : (
              <pre className="flex-1 overflow-auto p-4 font-mono-tech text-[12px] leading-relaxed text-[#d7dee8]">
                <code>{activeFile.content}</code>
              </pre>
            )}
          </div>
        </div>
      </div>
    </div>
  );
};
