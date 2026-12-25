import { mtcodeToLatex } from './mtef-charset';

export interface MtefParseResult {
  latex: string;
  mtefVersion: number;
  warnings: string[];
}

// CFBF constants
const CFBF_MAGIC = [0xd0, 0xcf, 0x11, 0xe0, 0xa1, 0xb1, 0x1a, 0xe1];
const ENDOFCHAIN = 0xfffffffe;
const FREESECT = 0xffffffff;

function u16(buf: Uint8Array, off: number): number {
  return buf[off] | (buf[off + 1] << 8);
}

function u32(buf: Uint8Array, off: number): number {
  return (buf[off] | (buf[off + 1] << 8) | (buf[off + 2] << 16) | (buf[off + 3] << 24)) >>> 0;
}

function hasCfbfMagic(bytes: Uint8Array): boolean {
  if (bytes.length < 512) return false;
  for (let i = 0; i < 8; i++) {
    if (bytes[i] !== CFBF_MAGIC[i]) return false;
  }
  return true;
}

function base64ToBytes(b64: string): Uint8Array {
  const clean = b64.replace(/\s+/g, '');
  if (typeof atob === 'function') {
    const bin = atob(clean);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }
  return new Uint8Array(Buffer.from(clean, 'base64'));
}

/**
 * Extract the "Equation Native" stream from an OLE2 Compound Binary File (CFBF).
 * Properly supports both regular FAT sectors and the Root Entry mini-stream/mini-FAT
 * (which is where almost all MathType Equation Native streams < 4096 bytes live).
 */
export function extractEquationNativeStream(bytes: Uint8Array): Uint8Array {
  if (!hasCfbfMagic(bytes)) {
    // Caller may already have passed raw Equation Native or raw MTEF bytes
    return bytes;
  }

  const sectorShift = u16(bytes, 30);
  const miniSectorShift = u16(bytes, 32);
  const sectorSize = 1 << sectorShift;
  const miniSectorSize = 1 << miniSectorShift;

  const numFatSectors = u32(bytes, 44);
  const firstDirSector = u32(bytes, 48);
  const miniStreamCutoff = u32(bytes, 56);
  const firstMiniFatSector = u32(bytes, 60);
  const numMiniFatSectors = u32(bytes, 64);
  const firstDifatSector = u32(bytes, 68);
  const numDifatSectors = u32(bytes, 72);

  const sectorOffset = (sec: number) => (sec + 1) * sectorSize;

  // Build DIFAT -> list of FAT sector indices
  const fatSectorIndices: number[] = [];
  for (let i = 0; i < 109 && fatSectorIndices.length < numFatSectors; i++) {
    const s = u32(bytes, 76 + i * 4);
    if (s === FREESECT || s === ENDOFCHAIN) break;
    fatSectorIndices.push(s);
  }
  let difatSec = firstDifatSector;
  let difatRead = 0;
  while (difatSec !== ENDOFCHAIN && difatSec !== FREESECT && difatRead < numDifatSectors) {
    const base = sectorOffset(difatSec);
    const entries = sectorSize / 4 - 1;
    for (let i = 0; i < entries && fatSectorIndices.length < numFatSectors; i++) {
      const s = u32(bytes, base + i * 4);
      if (s === FREESECT || s === ENDOFCHAIN) break;
      fatSectorIndices.push(s);
    }
    difatSec = u32(bytes, base + entries * 4);
    difatRead++;
  }

  // Build FAT table
  const fat: number[] = [];
  for (const fs of fatSectorIndices) {
    const base = sectorOffset(fs);
    if (base + sectorSize > bytes.length) break;
    for (let i = 0; i < sectorSize; i += 4) {
      fat.push(u32(bytes, base + i));
    }
  }

  const readChain = (startSec: number, maxLen?: number): Uint8Array => {
    const chunks: Uint8Array[] = [];
    let sec = startSec;
    let guard = 0;
    while (sec !== ENDOFCHAIN && sec !== FREESECT && guard < 100000) {
      const base = sectorOffset(sec);
      if (base >= bytes.length) break;
      const end = Math.min(base + sectorSize, bytes.length);
      chunks.push(bytes.subarray(base, end));
      sec = sec < fat.length ? fat[sec] : ENDOFCHAIN;
      guard++;
    }
    const total = chunks.reduce((acc, c) => acc + c.length, 0);
    const len = maxLen !== undefined ? Math.min(maxLen, total) : total;
    const out = new Uint8Array(len);
    let pos = 0;
    for (const c of chunks) {
      const copyLen = Math.min(c.length, len - pos);
      if (copyLen <= 0) break;
      out.set(c.subarray(0, copyLen), pos);
      pos += copyLen;
    }
    return out;
  };

  // Read Directory Entries
  const dirBytes = readChain(firstDirSector);
  const entryCount = Math.floor(dirBytes.length / 128);
  let rootStart = ENDOFCHAIN;
  let rootSize = 0;
  let eqStart = ENDOFCHAIN;
  let eqSize = 0;

  for (let i = 0; i < entryCount; i++) {
    const off = i * 128;
    const nameLen = u16(dirBytes, off + 64);
    const type = dirBytes[off + 66];
    if (type === 0) continue;
    let name = '';
    const charBytes = Math.max(0, Math.min(nameLen, 64) - 2);
    for (let j = 0; j < charBytes; j += 2) {
      name += String.fromCharCode(u16(dirBytes, off + j));
    }
    const startSec = u32(dirBytes, off + 116);
    const streamSize = u32(dirBytes, off + 120);
    if (type === 5) {
      // Root Entry
      rootStart = startSec;
      rootSize = streamSize;
    } else if (type === 2 && name.toLowerCase() === 'equation native') {
      eqStart = startSec;
      eqSize = streamSize;
    }
  }

  if (eqStart === ENDOFCHAIN || eqSize === 0) {
    throw new Error('OLE2 compound file does not contain an "Equation Native" stream');
  }

  // Regular FAT stream
  if (eqSize >= miniStreamCutoff || firstMiniFatSector === ENDOFCHAIN || numMiniFatSectors === 0) {
    return readChain(eqStart, eqSize);
  }

  // Mini-stream (typical for MathType Equation Native < 4096 bytes)
  const miniStream = readChain(rootStart, rootSize);
  const miniFatBytes = readChain(firstMiniFatSector, numMiniFatSectors * sectorSize);
  const miniFat: number[] = [];
  for (let i = 0; i + 4 <= miniFatBytes.length; i += 4) {
    miniFat.push(u32(miniFatBytes, i));
  }

  const out = new Uint8Array(eqSize);
  let pos = 0;
  let msec = eqStart;
  let guard = 0;
  while (msec !== ENDOFCHAIN && msec !== FREESECT && pos < eqSize && guard < 100000) {
    const base = msec * miniSectorSize;
    const copyLen = Math.min(miniSectorSize, eqSize - pos, miniStream.length - base);
    if (copyLen <= 0) break;
    out.set(miniStream.subarray(base, base + copyLen), pos);
    pos += copyLen;
    msec = msec < miniFat.length ? miniFat[msec] : ENDOFCHAIN;
    guard++;
  }
  return out;
}

// MTEF Record Tags
const REC_END = 0;
const REC_LINE = 1;
const REC_CHAR = 2;
const REC_TMPL = 3;
const REC_PILE = 4;
const REC_MATRIX = 5;
const REC_EMBELL = 6;
const REC_RULER = 7;
const REC_FONT_STYLE_DEF = 8;
const REC_SIZE = 9;
const REC_FULL = 10;
const REC_SUB = 11;
const REC_SUB2 = 12;
const REC_SYM = 13;
const REC_SUBSYM = 14;
const REC_COLOR = 15;
const REC_COLOR_DEF = 16;
const REC_FONT_DEF = 17;
const REC_EQN_PREFS = 18;
const REC_ENCODING_DEF = 19;

// Option flags
const OPT_NUDGE = 0x08;
const OPT_CHAR_EMBELL = 0x01;
const OPT_CHAR_FUNC_START = 0x02;
const OPT_CHAR_ENC_CHAR_8 = 0x04;
const OPT_CHAR_ENC_CHAR_16 = 0x10;
const OPT_CHAR_ENC_NO_MTCODE = 0x20;
const OPT_LINE_NULL = 0x01;
const OPT_LINE_LSPACE = 0x04;
const OPT_LP_RULER = 0x02;

// MTEF v5 Template Selector Codes
const TM_ANGLE = 0;
const TM_PAREN = 1;
const TM_BRACE = 2;
const TM_BRACK = 3;
const TM_BAR = 4;
const TM_DBAR = 5;
const TM_FLOOR = 6;
const TM_CEIL = 7;
const TM_OBRACK = 8;
const TM_INTERVAL = 9;
const TM_ROOT = 10;
const TM_FRACT = 11;
const TM_UBAR = 12;
const TM_OBAR = 13;
const TM_SUM = 15;
const TM_PROD = 16;
const TM_COPROD = 17;
const TM_UNION = 18;
const TM_INTER = 19;
const TM_INTOP = 20;
const TM_SUMOP = 21;
const TM_LIM = 22;
const TM_HBRACE = 23;
const TM_HBRACK = 24;
const TM_LDIV = 25;
const TM_SUB = 27;
const TM_SUP = 28;
const TM_SUBSUP = 29;
const TM_DIRAC = 30;
const TM_VEC = 31;
const TM_TILDE = 32;
const TM_HAT = 33;
const TM_ARC = 34;
const TM_STRIKE = 36;
const TM_BOX = 37;

// Embellishment codes
const EMB_DOT = 2;
const EMB_DDOT = 3;
const EMB_TDOT = 4;
const EMB_PRIME = 5;
const EMB_DPRIME = 6;
const EMB_BPRIME = 7;
const EMB_TILDE = 8;
const EMB_HAT = 9;
const EMB_NOT = 10;
const EMB_RARROW = 11;
const EMB_LARROW = 12;
const EMB_BARROW = 13;
const EMB_R1ARROW = 14;
const EMB_L1ARROW = 15;
const EMB_MBAR = 16;
const EMB_OBAR = 17;
const EMB_TPRIME = 18;
const EMB_FROWN = 19;
const EMB_SMILE = 20;
const EMB_U_BAR = 21;
const EMB_X_BAR = 22;

class ByteReader {
  pos = 0;
  constructor(private readonly buf: Uint8Array) {}
  get eof(): boolean {
    return this.pos >= this.buf.length;
  }
  readU8(): number {
    if (this.pos >= this.buf.length) return 0;
    return this.buf[this.pos++];
  }
  readU16(): number {
    const lo = this.readU8();
    const hi = this.readU8();
    return lo | (hi << 8);
  }
  readI16(): number {
    const v = this.readU16();
    return v >= 0x8000 ? v - 0x10000 : v;
  }
  readU32(): number {
    const b0 = this.readU8();
    const b1 = this.readU8();
    const b2 = this.readU8();
    const b3 = this.readU8();
    return (b0 | (b1 << 8) | (b2 << 16) | (b3 << 24)) >>> 0;
  }
  readCStr(): string {
    let s = '';
    while (!this.eof) {
      const c = this.readU8();
      if (c === 0) break;
      s += String.fromCharCode(c);
    }
    return s;
  }
  skip(n: number): void {
    this.pos = Math.min(this.buf.length, this.pos + Math.max(0, n));
  }
}

function skipNudge(r: ByteReader): void {
  const dx = r.readU8();
  const dy = r.readU8();
  if (dx === 0x80 && dy === 0x80) {
    r.skip(4); // two 16-bit values follow
  }
}

function skipRuler(r: ByteReader): void {
  const nStops = r.readU8();
  for (let i = 0; i < nStops; i++) {
    r.readU8(); // type
    r.readU16(); // offset
  }
}

function skipMtefDimension(r: ByteReader): void {
  // Nibble-encoded floating point / dimension in EQN_PREFS
  let hi = 0;
  while (!r.eof) {
    const b = r.readU8();
    hi = (b >> 4) & 0x0f;
    const lo = b & 0x0f;
    if (hi === 0x0f || lo === 0x0f) break;
  }
}

function joinLatexParts(parts: string[]): string {
  let out = '';
  for (const p of parts) {
    if (!p) continue;
    if (out) {
      const lastCmd = out.match(/\\[a-zA-Z]+$/);
      if (lastCmd && /^[a-zA-Z]/.test(p)) {
        out += ' ';
      }
    }
    out += p;
  }
  return out;
}

function applyEmbellishments(base: string, embells: number[]): string {
  let out = base;
  for (const e of embells) {
    switch (e) {
      case EMB_DOT: out = `\\dot{${out}}`; break;
      case EMB_DDOT: out = `\\ddot{${out}}`; break;
      case EMB_TDOT: out = `\\dddot{${out}}`; break;
      case EMB_PRIME: out = `${out}'`; break;
      case EMB_DPRIME: out = `${out}''`; break;
      case EMB_TPRIME: out = `${out}'''`; break;
      case EMB_BPRIME: out = `\`${out}`; break;
      case EMB_TILDE: out = `\\tilde{${out}}`; break;
      case EMB_HAT: out = `\\hat{${out}}`; break;
      case EMB_NOT: out = `\\not ${out}`; break;
      case EMB_RARROW:
      case EMB_R1ARROW: out = `\\vec{${out}}`; break;
      case EMB_LARROW:
      case EMB_L1ARROW: out = `\\overleftarrow{${out}}`; break;
      case EMB_BARROW: out = `\\overleftrightarrow{${out}}`; break;
      case EMB_OBAR: out = `\\bar{${out}}`; break;
      case EMB_MBAR:
      case EMB_X_BAR: out = `\\cancel{${out}}`; break;
      case EMB_U_BAR: out = `\\underline{${out}}`; break;
      case EMB_FROWN: out = `\\frown{${out}}`; break;
      case EMB_SMILE: out = `\\smile{${out}}`; break;
      default: break;
    }
  }
  return out;
}

function formatTemplate(selector: number, variation: number, slots: string[]): string {
  const s = (i: number) => slots[i] ?? '';
  switch (selector) {
    case TM_ANGLE: {
      const l = (variation & 0x01) ? '\\langle ' : '';
      const r = (variation & 0x02) ? ' \\rangle' : '';
      return l || r ? `\\left${l || '.'}${s(0)}\\right${r || '.'}` : s(0);
    }
    case TM_PAREN:
      return `\\left(${s(0)}\\right)`;
    case TM_BRACE:
      return `\\left\\{${s(0)}\\right\\}`;
    case TM_BRACK:
      return `\\left[${s(0)}\\right]`;
    case TM_BAR:
      return `\\left|${s(0)}\\right|`;
    case TM_DBAR:
      return `\\left\\|${s(0)}\\right\\|`;
    case TM_FLOOR:
      return `\\left\\lfloor ${s(0)}\\right\\rfloor`;
    case TM_CEIL:
      return `\\left\\lceil ${s(0)}\\right\\rceil`;
    case TM_OBRACK:
      return `\\left[${s(0)}\\right]`;
    case TM_INTERVAL:
      return `\\left(${s(0)}\\right]`;
    case TM_ROOT:
      if (variation === 1 && s(1)) {
        return `\\sqrt[${s(1)}]{${s(0)}}`;
      }
      return `\\sqrt{${s(0)}}`;
    case TM_FRACT:
      return `\\frac{${s(0)}}{${s(1)}}`;
    case TM_UBAR:
      return `\\underline{${s(0)}}`;
    case TM_OBAR:
      return `\\overline{${s(0)}}`;
    case TM_SUM:
    case TM_SUMOP: {
      const body = s(0);
      const lo = s(1);
      const hi = s(2);
      const op = s(3) || '\\sum';
      let out = op;
      if (lo) out += `_{${lo}}`;
      if (hi) out += `^{${hi}}`;
      if (body) out += ` ${body}`;
      return out;
    }
    case TM_PROD: {
      let out = '\\prod';
      if (s(1)) out += `_{${s(1)}}`;
      if (s(2)) out += `^{${s(2)}}`;
      if (s(0)) out += ` ${s(0)}`;
      return out;
    }
    case TM_COPROD: {
      let out = '\\coprod';
      if (s(1)) out += `_{${s(1)}}`;
      if (s(2)) out += `^{${s(2)}}`;
      if (s(0)) out += ` ${s(0)}`;
      return out;
    }
    case TM_UNION: {
      let out = '\\bigcup';
      if (s(1)) out += `_{${s(1)}}`;
      if (s(2)) out += `^{${s(2)}}`;
      if (s(0)) out += ` ${s(0)}`;
      return out;
    }
    case TM_INTER: {
      let out = '\\bigcap';
      if (s(1)) out += `_{${s(1)}}`;
      if (s(2)) out += `^{${s(2)}}`;
      if (s(0)) out += ` ${s(0)}`;
      return out;
    }
    case TM_INTOP: {
      const cnt = variation & 0x0f;
      const isLoop = (variation & 0x10) !== 0;
      let op = '\\int';
      if (isLoop) {
        op = '\\oint';
      } else if (cnt === 2) {
        op = '\\iint';
      } else if (cnt === 3) {
        op = '\\iiint';
      }
      if (s(3)) op = s(3);
      let out = op;
      if (s(1)) out += `_{${s(1)}}`;
      if (s(2)) out += `^{${s(2)}}`;
      if (s(0)) out += ` ${s(0)}`;
      return out;
    }
    case TM_LIM: {
      const base = s(0) || '\\lim';
      const lo = s(1);
      const hi = s(2);
      let out = base;
      if (lo) out += `_{${lo}}`;
      if (hi) out += `^{${hi}}`;
      return out;
    }
    case TM_HBRACE:
      return (variation & 0x01)
        ? `\\overbrace{${s(0)}}^{${s(1)}}`
        : `\\underbrace{${s(0)}}_{${s(1)}}`;
    case TM_HBRACK:
      return (variation & 0x01)
        ? `\\overset{${s(1)}}{${s(0)}}`
        : `\\underset{${s(1)}}{${s(0)}}`;
    case TM_SUB:
      return `_{${s(0)}}`;
    case TM_SUP:
      return `^{${s(1) || s(0)}}`;
    case TM_SUBSUP:
      return `_{${s(0)}}^{${s(1)}}`;
    case TM_DIRAC:
      return `\\left\\langle ${s(0)}\\middle| ${s(1)}\\right\\rangle`;
    case TM_VEC:
      return `\\vec{${s(0)}}`;
    case TM_TILDE:
      return `\\tilde{${s(0)}}`;
    case TM_HAT:
      return `\\hat{${s(0)}}`;
    case TM_ARC:
      return `\\overset{\\frown}{${s(0)}}`;
    case TM_STRIKE:
      return `\\cancel{${s(0)}}`;
    case TM_BOX:
      return `\\boxed{${s(0)}}`;
    case TM_LDIV:
      return `${s(1)}\\overline{)${s(0)}}`;
    default:
      return joinLatexParts(slots);
  }
}

function readEqnNativeHeader(bytes: Uint8Array): { mtefBytes: Uint8Array } {
  // Check for 28-byte EQNOLEFILEHDR (cbHdr == 28 as u16 LE at offset 0)
  if (bytes.length > 28 && u16(bytes, 0) === 28) {
    const cbSize = u32(bytes, 16);
    if (cbSize > 0 && 28 + cbSize <= bytes.length) {
      return { mtefBytes: bytes.subarray(28, 28 + cbSize) };
    }
    return { mtefBytes: bytes.subarray(28) };
  }
  return { mtefBytes: bytes };
}

/**
 * Parse a MathType OLE2 CFBF binary, Equation Native stream, or raw MTEF v5/v3 bytes to LaTeX.
 */
export function parseMtefToLatex(input: string | Uint8Array): MtefParseResult {
  const warnings: string[] = [];
  const rawBytes = typeof input === 'string' ? base64ToBytes(input) : input;
  const streamBytes = extractEquationNativeStream(rawBytes);
  const { mtefBytes } = readEqnNativeHeader(streamBytes);

  if (mtefBytes.length < 5) {
    throw new Error('MTEF stream is too short');
  }

  const r = new ByteReader(mtefBytes);
  const mtefVersion = r.readU8();
  const _platform = r.readU8();
  const _product = r.readU8();
  const _prodVer = r.readU8();
  const _prodSubVer = r.readU8();

  if (mtefVersion === 5) {
    r.readCStr(); // appKey
    r.readU8();   // eqOptions
  } else if (mtefVersion !== 3) {
    warnings.push(`Unsupported MTEF version ${mtefVersion}; attempting best-effort v5 parse`);
  }

  const parseEmbellList = (): number[] => {
    const embells: number[] = [];
    while (!r.eof) {
      const tagByte = r.readU8();
      if (tagByte === REC_END) break;
      const tag = tagByte & 0x0f;
      const opt = (tagByte >> 4) & 0x0f;
      if (tag === REC_EMBELL) {
        if (opt & OPT_NUDGE) skipNudge(r);
        embells.push(r.readU8());
      } else {
        // Rewind if unexpected tag
        r.pos--;
        break;
      }
    }
    return embells;
  };

  const parseObjectList = (stopAtEnd: boolean): string[] => {
    const items: string[] = [];
    while (!r.eof) {
      const rawTag = r.readU8();
      const tag = mtefVersion === 5 ? (rawTag & 0x7f) : (rawTag & 0x0f);
      // In MTEF v5, tag and options are separate bytes (option byte only if tag expects it;
      // bit 0x80 on tag means future record with explicit byte length).
      if (mtefVersion === 5 && (rawTag & 0x80)) {
        const skipLen = r.readU8();
        r.skip(skipLen);
        continue;
      }

      if (tag === REC_END) {
        if (stopAtEnd) break;
        continue;
      }

      const v5Opt = (): number => (mtefVersion === 5 ? r.readU8() : ((rawTag >> 4) & 0x0f));

      switch (tag) {
        case REC_LINE: {
          const opt = v5Opt();
          if (opt & OPT_NUDGE) skipNudge(r);
          if (opt & OPT_LINE_LSPACE) r.readU16();
          if (opt & OPT_LP_RULER) {
            r.readU8(); // RULER tag
            skipRuler(r);
          }
          if (!(opt & OPT_LINE_NULL)) {
            const parts = parseObjectList(true);
            items.push(joinLatexParts(parts));
          } else {
            items.push('');
          }
          break;
        }

        case REC_CHAR: {
          const opt = v5Opt();
          if (opt & OPT_NUDGE) skipNudge(r);
          const typefaceRaw = r.readU8();
          const typeface = typefaceRaw >= 0x80 ? typefaceRaw - 0x80 : typefaceRaw;
          let mtcode = 0;
          let char8 = -1;
          if (!(opt & OPT_CHAR_ENC_NO_MTCODE)) {
            mtcode = r.readU16();
          }
          if (opt & OPT_CHAR_ENC_CHAR_8) {
            char8 = r.readU8();
          } else if (opt & OPT_CHAR_ENC_CHAR_16) {
            r.readU16();
          }
          let chLatex = mtcodeToLatex(mtcode, typeface, char8);
          if (opt & OPT_CHAR_EMBELL) {
            const embells = parseEmbellList();
            chLatex = applyEmbellishments(chLatex, embells);
          }
          if (opt & OPT_CHAR_FUNC_START) {
            // Marker only; keep character
          }
          if (chLatex) items.push(chLatex);
          break;
        }

        case REC_TMPL: {
          const opt = v5Opt();
          if (opt & OPT_NUDGE) skipNudge(r);
          const selector = r.readU8();
          let variation = r.readU8();
          if (variation & 0x80) {
            const hi = r.readU8();
            variation = (variation & 0x7f) | (hi << 8);
          }
          const _tmplOpts = r.readU8();
          const slots = parseObjectList(true);
          items.push(formatTemplate(selector, variation, slots));
          break;
        }

        case REC_PILE: {
          const opt = v5Opt();
          if (opt & OPT_NUDGE) skipNudge(r);
          const _halign = r.readU8();
          const _valign = r.readU8();
          if (opt & OPT_LP_RULER) {
            r.readU8();
            skipRuler(r);
          }
          const lines = parseObjectList(true);
          items.push(`\\begin{gathered} ${lines.join(' \\\\ ')} \\end{gathered}`);
          break;
        }

        case REC_MATRIX: {
          const opt = v5Opt();
          if (opt & OPT_NUDGE) skipNudge(r);
          const _valign = r.readU8();
          const _hJust = r.readU8();
          const _vJust = r.readU8();
          const rows = r.readU8();
          const cols = r.readU8();
          const rowPartBytes = Math.ceil((rows + 1) / 4);
          const colPartBytes = Math.ceil((cols + 1) / 4);
          r.skip(rowPartBytes + colPartBytes);
          const cells = parseObjectList(true);
          const matrixRows: string[] = [];
          for (let ri = 0; ri < rows; ri++) {
            const rowCells: string[] = [];
            for (let ci = 0; ci < cols; ci++) {
              rowCells.push(cells[ri * cols + ci] ?? '');
            }
            matrixRows.push(rowCells.join(' & '));
          }
          items.push(`\\begin{matrix} ${matrixRows.join(' \\\\ ')} \\end{matrix}`);
          break;
        }

        case REC_EMBELL: {
          const opt = v5Opt();
          if (opt & OPT_NUDGE) skipNudge(r);
          r.readU8();
          break;
        }

        case REC_RULER:
          skipRuler(r);
          break;

        case REC_FONT_STYLE_DEF:
          r.readU8(); // fontDefIndex
          r.readU8(); // charStyle
          break;

        case REC_SIZE: {
          const lsize = r.readU8();
          if (lsize === 101) {
            r.readI16(); // explicit point size
          } else if (lsize === 100) {
            r.readU8();
            r.readI16();
          } else {
            r.readI16(); // dsize
          }
          break;
        }

        case REC_FULL:
        case REC_SUB:
        case REC_SUB2:
        case REC_SYM:
        case REC_SUBSYM:
          break;

        case REC_COLOR:
          r.readU8(); // color index
          break;

        case REC_COLOR_DEF: {
          const opt = r.readU8();
          if (opt & 0x01) {
            r.skip(8); // CMYK
          } else {
            r.skip(6); // RGB
          }
          if (opt & 0x04) {
            r.readCStr(); // name
          }
          break;
        }

        case REC_FONT_DEF:
          r.readU8(); // encDefIndex
          r.readCStr(); // font name
          break;

        case REC_EQN_PREFS: {
          r.readU8(); // options
          const sizeCount = r.readU8();
          for (let i = 0; i < sizeCount; i++) skipMtefDimension(r);
          const spaceCount = r.readU8();
          for (let i = 0; i < spaceCount; i++) skipMtefDimension(r);
          const styleCount = r.readU8();
          for (let i = 0; i < styleCount; i++) {
            const fontDef = r.readU8();
            if (fontDef !== 0) r.readU8(); // charStyle
          }
          break;
        }

        case REC_ENCODING_DEF:
          r.readCStr();
          break;

        default:
          warnings.push(`Unknown MTEF tag ${tag} at offset ${r.pos - 1}`);
          if (tag >= 100) {
            const len = r.readU8();
            r.skip(len);
          }
          break;
      }
    }
    return items;
  };

  const parts = parseObjectList(false);
  const latex = joinLatexParts(parts).trim();
  return { latex, mtefVersion, warnings };
}
