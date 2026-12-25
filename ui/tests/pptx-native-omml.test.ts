import { describe, expect, it } from 'vitest';
import { deflateRawSync } from 'node:zlib';
import {
  buildPptxEquationPackage,
  extractLatexFromPptClipboardZip,
  extractXmlFromZip,
} from '../src/math';

function buildDeflateZip(entryName: string, xmlText: string): Uint8Array {
  const nameBytes = Buffer.from(entryName, 'utf-8');
  const rawBytes = Buffer.from(xmlText, 'utf-8');
  const compBytes = deflateRawSync(rawBytes);

  const lfh = Buffer.alloc(30 + nameBytes.length);
  lfh.writeUInt32LE(0x04034b50, 0);
  lfh.writeUInt16LE(20, 4);
  lfh.writeUInt16LE(0x0800, 6);
  lfh.writeUInt16LE(8, 8); // DEFLATE
  lfh.writeUInt32LE(0, 14); // crc skipped by extractor
  lfh.writeUInt32LE(compBytes.length, 18);
  lfh.writeUInt32LE(rawBytes.length, 22);
  lfh.writeUInt16LE(nameBytes.length, 26);
  nameBytes.copy(lfh, 30);

  const cdOffset = lfh.length + compBytes.length;
  const cdh = Buffer.alloc(46 + nameBytes.length);
  cdh.writeUInt32LE(0x02014b50, 0);
  cdh.writeUInt16LE(20, 4);
  cdh.writeUInt16LE(20, 6);
  cdh.writeUInt16LE(0x0800, 8);
  cdh.writeUInt16LE(8, 10); // DEFLATE
  cdh.writeUInt32LE(compBytes.length, 20);
  cdh.writeUInt32LE(rawBytes.length, 24);
  cdh.writeUInt16LE(nameBytes.length, 28);
  cdh.writeUInt32LE(0, 42);
  nameBytes.copy(cdh, 46);

  const eocd = Buffer.alloc(22);
  eocd.writeUInt32LE(0x06054b50, 0);
  eocd.writeUInt16LE(1, 8);
  eocd.writeUInt16LE(1, 10);
  eocd.writeUInt32LE(cdh.length, 12);
  eocd.writeUInt32LE(cdOffset, 16);

  return new Uint8Array(Buffer.concat([lfh, compBytes, cdh, eocd]));
}

describe('PowerPoint native OMML (.pptx & clipboard ZIP)', () => {
  it('builds a valid 11-part minimal PPTX with DrawingML OMML and zero Word w:rPr tags', async () => {
    const pkg = buildPptxEquationPackage({
      latex: '\\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}',
      display: true,
      fontFamily: 'Cambria Math',
      fontSizePt: 32,
      color: '#1d4ed8',
    });

    expect(pkg.pptxBytes.length).toBeGreaterThan(2000);
    expect(pkg.slideXml).toContain('<a14:m ');
    expect(pkg.slideXml).toContain('<m:oMathPara>');
    expect(pkg.slideXml).toContain('<m:oMath>');
    expect(pkg.slideXml).toContain('sz="3200"');
    expect(pkg.slideXml).toContain('<a:srgbClr val="1D4ED8"/>');
    expect(pkg.slideXml).toContain('<a:latin typeface="Cambria Math"/>');
    expect(pkg.slideXml).not.toContain('<w:rPr');
    expect(pkg.slideXml).not.toContain('w:rFonts');

    // Confirm all 11 OOXML parts exist and parse cleanly as XML
    const entries = await extractXmlFromZip(pkg.pptxBytes);
    expect(entries.length).toBe(11);
    const names = entries.map((e) => e.name);
    expect(names).toContain('[Content_Types].xml');
    expect(names).toContain('ppt/presentation.xml');
    expect(names).toContain('ppt/slides/slide1.xml');

    const parser = new DOMParser();
    for (const entry of entries) {
      const doc = parser.parseFromString(entry.content, 'application/xml');
      expect(doc.getElementsByTagName('parsererror').length).toBe(0);
    }

    // Round-trip back from the generated .pptx base64
    const back = await extractLatexFromPptClipboardZip(pkg.pptxBase64);
    expect(back.isDisplay).toBe(true);
    expect(back.latex).toContain('\\frac{');
    expect(back.latex).toContain('\\pm');
    expect(back.latex).toContain('\\sqrt{');
  });

  it('extracts inline OMML from DEFLATE-compressed Art::GVML ClipFormat ZIP', async () => {
    const drawingXml =
      `<?xml version="1.0" encoding="UTF-8" standalone="yes"?>` +
      `<a:graphic xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main">` +
      `<a:graphicData><a:sp><a:txBody><a:p>` +
      `<mc:AlternateContent xmlns:mc="http://schemas.openxmlformats.org/markup-compatibility/2006">` +
      `<mc:Choice xmlns:a14="http://schemas.microsoft.com/office/drawing/2010/main" Requires="a14">` +
      `<a14:m xmlns:m="http://schemas.openxmlformats.org/officeDocument/2006/math">` +
      `<m:oMath><m:f><m:num><m:r><a:rPr sz="2400"/><m:t>α</m:t></m:r></m:num>` +
      `<m:den><m:r><a:rPr sz="2400"/><m:t>β</m:t></m:r></m:den></m:f></m:oMath>` +
      `</a14:m></mc:Choice><mc:Fallback/></mc:AlternateContent></a:p></a:txBody></a:sp>` +
      `</a:graphicData></a:graphic>`;

    const zipBytes = buildDeflateZip('clipboard/drawings/drawing1.xml', drawingXml);
    const res = await extractLatexFromPptClipboardZip(zipBytes);
    expect(res.isDisplay).toBe(false);
    expect(res.latex).toBe('\\frac{\\alpha}{\\beta}');
  });
});
