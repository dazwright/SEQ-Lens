/**
 * Dedicated Vite configuration for building the 100% offline SEQ Lens plugin UI bundle
 * embedded into the JUCE 8 AU / VST3 / Standalone binary via `juce_add_binary_data`
 * and served in-memory through `juce::WebBrowserComponent::withResourceProvider`.
 *
 * Strips all external CDN/font `<link>` tags and `crossorigin` attributes so macOS
 * AUHostingService and Windows DAW WebView2 sandboxes load strictly from memory with
 * zero network or `file://` requests.
 *
 * MIT License — Copyright (c) 2026 Daz Corp
 */
import tailwindcss from '@tailwindcss/vite';
import react from '@vitejs/plugin-react';
import path from 'path';
import { defineConfig, Plugin } from 'vite';

/** Strips external CDN/Google Font links and CORS attributes for strict offline DAW WebViews. */
function offlinePluginHtml(): Plugin {
  return {
    name: 'offline-plugin-html',
    transformIndexHtml(html) {
      return html
        .replace(/<link[^>]+href="https?:\/\/[^"]*"[^>]*\/?>\s*/gi, '')
        .replace(/<meta[^>]+property="og:[^"]*"[^>]*\/?>\s*/gi, '')
        .replace(/<meta[^>]+name="twitter:[^"]*"[^>]*\/?>\s*/gi, '')
        .replace(/\s+crossorigin(?:="[^"]*")?/gi, '');
    },
  };
}

export default defineConfig({
  base: '/',
  publicDir: false,
  define: {
    __JUCE_PLUGIN_BUILD__: JSON.stringify(true),
  },
  plugins: [react(), tailwindcss(), offlinePluginHtml()],
  resolve: {
    alias: {
      '@': path.resolve(import.meta.dirname, '.'),
    },
  },
  build: {
    outDir: path.resolve(import.meta.dirname, 'juce/WebUI'),
    emptyOutDir: true,
    assetsDir: '',
    cssCodeSplit: false,
    sourcemap: false,
    assetsInlineLimit: 100_000_000,
    rollupOptions: {
      output: {
        entryFileNames: 'app.js',
        chunkFileNames: 'app.js',
        assetFileNames: 'app[extname]',
        codeSplitting: false,
      },
    },
  },
});
