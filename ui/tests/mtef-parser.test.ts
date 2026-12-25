import { describe, expect, it } from 'vitest';
import { latexToMathMl, mathMlToOmml, parseMtefToLatex } from '../src/math';

const END = 0;
const LINE = 1;
const CHAR = 2;
const TMPL = 3;
const MATRIX = 5;

function mtefHeader(): number[] {
  // MTEF v5 header: ver=5, platform=1(win), product=0(MT), pver=5, psub=0, "DSMT7\0", eqOpts=0
  return [5, 1, 0, 5, 0, 0x44, 0x53, 0x4d, 0x54, 0x37, 0x00, 0];
}

function charRec(mtcode: number, typeface = 1): number[] {
  return [CHAR, 0, typeface, mtcode & 0xff, (mtcode >> 8) & 0xff];
}

function lineRec(children: number[]): number[] {
  return [LINE, 0, ...children, END];
}

function tmplRec(selector: number, variation: number, slots: number[][]): number[] {
  return [TMPL, 0, selector, variation, 0, ...slots.flat(), END];
}

function eqnNative(mtefBody: number[]): Uint8Array {
  const mtef = [...mtefHeader(), ...mtefBody];
  const hdr = new Uint8Array(28);
  const dv = new DataView(hdr.buffer);
  dv.setUint16(0, 28, true); // cbHdr
  dv.setUint32(16, mtef.length, true); // cbSize
  const out = new Uint8Array(28 + mtef.length);
  out.set(hdr, 0);
  out.set(mtef, 28);
  return out;
}

/**
 * Construct a minimal valid OLE2 CFBF container storing "Equation Native" inside the mini-stream (< 4096 bytes).
 */
function buildSyntheticCfbf(eqNativeStream: Uint8Array): Uint8Array {
  const sectorSize = 512;
  const miniSectorSize = 64;
  const ENDOFCHAIN = 0xfffffffe;
  const FREESECT = 0xffffffff;
  const FATSECT = 0xfffffffd;

  const miniCount = Math.ceil(eqNativeStream.length / miniSectorSize);
  const miniStreamSize = miniCount * miniSectorSize;
  const miniStreamSectors = Math.ceil(miniStreamSize / sectorSize);

  // Sector layout:
  // 0: FAT
  // 1: Directory
  // 2: MiniFAT
  // 3..: Mini-stream data (Root Entry content)
  const totalSectors = 3 + miniStreamSectors;
  const buf = new Uint8Array((1 + totalSectors) * sectorSize);
  const dv = new DataView(buf.buffer);

  // Header
  buf.set([0xd0, 0xcf, 0x11, 0xe0, 0xa1, 0xb1, 0x1a, 0xe1], 0);
  dv.setUint16(24, 0x003e, true); // minor version
  dv.setUint16(26, 0x0003, true); // major version 3
  dv.setUint16(28, 0xfffe, true); // byte order
  dv.setUint16(30, 9, true);      // sectorShift = 512
  dv.setUint16(32, 6, true);      // miniSectorShift = 64
  dv.setUint32(44, 1, true);      // numFatSectors
  dv.setUint32(48, 1, true);      // firstDirSector
  dv.setUint32(56, 4096, true);   // miniStreamCutoff
  dv.setUint32(60, 2, true);      // firstMiniFatSector
  dv.setUint32(64, 1, true);      // numMiniFatSectors
  dv.setUint32(68, ENDOFCHAIN, true); // firstDifatSector
  dv.setUint32(72, 0, true);      // numDifatSectors
  dv.setUint32(76, 0, true);      // DIFAT[0] -> sector 0
  for (let i = 1; i < 109; i++) dv.setUint32(76 + i * 4, FREESECT, true);

  // Sector 0: FAT
  const fatBase = sectorSize * 1;
  for (let i = 0; i < 128; i++) dv.setUint32(fatBase + i * 4, FREESECT, true);
  dv.setUint32(fatBase + 0 * 4, FATSECT, true);
  dv.setUint32(fatBase + 1 * 4, ENDOFCHAIN, true); // Dir
  dv.setUint32(fatBase + 2 * 4, ENDOFCHAIN, true); // MiniFAT
  for (let i = 0; i < miniStreamSectors; i++) {
    dv.setUint32(
      fatBase + (3 + i) * 4,
      i === miniStreamSectors - 1 ? ENDOFCHAIN : 3 + i + 1,
      true,
    );
  }

  // Sector 1: Directory
  const dirBase = sectorSize * 2;
  const writeDirName = (off: number, name: string) => {
    for (let i = 0; i < name.length; i++) dv.setUint16(off + i * 2, name.charCodeAt(i), true);
    dv.setUint16(off + name.length * 2, 0, true);
    dv.setUint16(off + 64, (name.length + 1) * 2, true);
  };
  // Entry 0: Root Entry
  writeDirName(dirBase, 'Root Entry');
  buf[dirBase + 66] = 5; // Root Storage
  dv.setUint32(dirBase + 116, 3, true); // mini-stream starts at sector 3
  dv.setUint32(dirBase + 120, miniStreamSize, true);
  // Entry 1: Equation Native
  const e1 = dirBase + 128;
  writeDirName(e1, 'Equation Native');
  buf[e1 + 66] = 2; // Stream
  dv.setUint32(e1 + 116, 0, true); // starts at mini-sector 0
  dv.setUint32(e1 + 120, eqNativeStream.length, true);

  // Sector 2: MiniFAT
  const mfBase = sectorSize * 3;
  for (let i = 0; i < 128; i++) dv.setUint32(mfBase + i * 4, FREESECT, true);
  for (let i = 0; i < miniCount; i++) {
    dv.setUint32(mfBase + i * 4, i === miniCount - 1 ? ENDOFCHAIN : i + 1, true);
  }

  // Sector 3+: Mini-stream payload
  buf.set(eqNativeStream, sectorSize * 4);
  return buf;
}

describe('MTEF v5 & CFBF parser', () => {
  it('parses simple fraction + Greek letters from CFBF mini-stream', () => {
    // \frac{\alpha}{\beta} + 1
    const body = lineRec([
      ...tmplRec(11, 0, [
        lineRec(charRec(0x03b1)), // α
        lineRec(charRec(0x03b2)), // β
      ]),
      ...charRec(0x2b), // +
      ...charRec(0x31), // 1
    ]);
    const cfbf = buildSyntheticCfbf(eqnNative(body));
    const res = parseMtefToLatex(cfbf);
    expect(res.mtefVersion).toBe(5);
    expect(res.latex).toBe('\\frac{\\alpha}{\\beta}+1');

    // Verify downstream conversion to OMML succeeds
    const omml = mathMlToOmml(latexToMathMl(res.latex));
    expect(omml).toContain('<m:f>');
    expect(omml).toContain('α');
    expect(omml).toContain('β');
  });

  it('parses integral with limits and sqrt', () => {
    const body = lineRec([
      ...tmplRec(20, 1, [
        lineRec(charRec(0x78)), // x
        lineRec(charRec(0x30)), // 0
        lineRec(charRec(0x221e)), // ∞
      ]),
      ...tmplRec(10, 0, [lineRec(charRec(0x79))]), // \sqrt{y}
    ]);
    const b64 = Buffer.from(buildSyntheticCfbf(eqnNative(body))).toString('base64');
    const res = parseMtefToLatex(b64);
    expect(res.latex).toContain('\\int_{0}^{\\infty} x');
    expect(res.latex).toContain('\\sqrt{y}');
  });

  it('parses 2x2 matrix', () => {
    const matrix = [
      MATRIX, 0, 0, 0, 0, 2, 2, 0, 0,
      ...lineRec(charRec(0x61)),
      ...lineRec(charRec(0x62)),
      ...lineRec(charRec(0x63)),
      ...lineRec(charRec(0x64)),
      END,
    ];
    const res = parseMtefToLatex(eqnNative(lineRec(matrix)));
    expect(res.latex).toBe('\\begin{matrix} a & b \\\\ c & d \\end{matrix}');
  });
});
