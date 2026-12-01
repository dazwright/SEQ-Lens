/**
 * Minimal zero-dependency RFC-1951 store-mode ZIP archive builder for exporting
 * the complete SEQ Lens JUCE C++ project, MIT license, and GitHub Actions workflow.
 */

/** Single file entry to pack into the generated ZIP archive. */
export interface ZipEntryInput {
  /** Forward-slash relative path inside the archive (e.g. "juce/Source/PluginProcessor.cpp"). */
  path: string;
  /** UTF-8 text contents or raw binary payload (e.g. PNG/BMP/ICO installer assets). */
  content: string | Uint8Array;
}

/** Precomputed IEEE 802.3 CRC-32 lookup table for ZIP entry integrity checksums. */
const crcTable = (() => {
  const table = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i;
    for (let k = 0; k < 8; k++) {
      c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    }
    table[i] = c >>> 0;
  }
  return table;
})();

/** Computes the unsigned 32-bit CRC-32 checksum over `bytes`. */
function crc32(bytes: Uint8Array): number {
  let crc = 0xffffffff;
  for (let i = 0; i < bytes.length; i++) {
    crc = crcTable[(crc ^ bytes[i]) & 0xff] ^ (crc >>> 8);
  }
  return (crc ^ 0xffffffff) >>> 0;
}

/**
 * Serializes an array of UTF-8 text and binary files into a standard uncompressed
 * (store-mode) `.zip` `Blob` complete with local headers, central directory, and EOCD record.
 */
export function createZipBlob(entries: ZipEntryInput[]): Blob {
  const encoder = new TextEncoder();
  const localParts: Uint8Array[] = [];
  const centralParts: Uint8Array[] = [];
  let offset = 0;

  for (const entry of entries) {
    const nameBytes = encoder.encode(entry.path);
    const dataBytes =
      typeof entry.content === 'string' ? encoder.encode(entry.content) : entry.content;
    const crc = crc32(dataBytes);

    // Local file header (30 bytes + UTF-8 filename)
    const local = new Uint8Array(30 + nameBytes.length);
    const lv = new DataView(local.buffer);
    lv.setUint32(0, 0x04034b50, true); // Local file header signature
    lv.setUint16(4, 20, true);         // Version needed to extract (2.0)
    lv.setUint16(6, 0x0800, true);     // General purpose flag: UTF-8 filenames
    lv.setUint16(8, 0, true);          // Compression method: 0 = Store
    lv.setUint16(10, 0, true);
    lv.setUint16(12, 0, true);
    lv.setUint32(14, crc, true);
    lv.setUint32(18, dataBytes.length, true);
    lv.setUint32(22, dataBytes.length, true);
    lv.setUint16(26, nameBytes.length, true);
    lv.setUint16(28, 0, true);
    local.set(nameBytes, 30);

    localParts.push(local, dataBytes);

    // Central directory header (46 bytes + UTF-8 filename)
    const central = new Uint8Array(46 + nameBytes.length);
    const cv = new DataView(central.buffer);
    cv.setUint32(0, 0x02014b50, true); // Central directory signature
    cv.setUint16(4, 20, true);
    cv.setUint16(6, 20, true);
    cv.setUint16(8, 0x0800, true);
    cv.setUint16(10, 0, true);
    cv.setUint16(12, 0, true);
    cv.setUint16(14, 0, true);
    cv.setUint32(16, crc, true);
    cv.setUint32(20, dataBytes.length, true);
    cv.setUint32(24, dataBytes.length, true);
    cv.setUint16(28, nameBytes.length, true);
    cv.setUint16(30, 0, true);
    cv.setUint16(32, 0, true);
    cv.setUint16(34, 0, true);
    cv.setUint16(36, 0, true);
    cv.setUint32(38, 0, true);
    cv.setUint32(42, offset, true);    // Relative offset of local header
    central.set(nameBytes, 46);
    centralParts.push(central);

    offset += local.length + dataBytes.length;
  }

  // End of Central Directory (EOCD) record (22 bytes)
  const centralSize = centralParts.reduce((acc, p) => acc + p.length, 0);
  const eocd = new Uint8Array(22);
  const ev = new DataView(eocd.buffer);
  ev.setUint32(0, 0x06054b50, true);
  ev.setUint16(4, 0, true);
  ev.setUint16(6, 0, true);
  ev.setUint16(8, entries.length, true);
  ev.setUint16(10, entries.length, true);
  ev.setUint32(12, centralSize, true);
  ev.setUint32(16, offset, true);
  ev.setUint16(20, 0, true);

  // Concatenate all binary segments into one contiguous ArrayBuffer
  const allParts: Uint8Array[] = [...localParts, ...centralParts, eocd];
  const totalLen = allParts.reduce((sum, arr) => sum + arr.byteLength, 0);
  const out = new Uint8Array(new ArrayBuffer(totalLen));
  let cursor = 0;
  for (const part of allParts) {
    out.set(part, cursor);
    cursor += part.byteLength;
  }

  return new Blob([out], { type: 'application/zip' });
}
