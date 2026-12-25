import { describe, expect, it } from 'vitest';
import { buildCrossRefOoxml, buildWordEquationOoxml, latexToWordOoxml, ommlToLatex } from '../src/math';

function parseStrict(xml: string): Document {
  const doc = new DOMParser().parseFromString(xml, 'application/xml');
  const err = doc.getElementsByTagName('parsererror')[0];
  expect(err).toBeUndefined();
  return doc;
}

describe('OOXML Flat OPC templates', () => {
  it('builds valid inline equation Flat OPC', () => {
    const { ooxml } = latexToWordOoxml({ latex: 'a^2 + b^2 = c^2', mode: 'inline' });
    const doc = parseStrict(ooxml);
    expect(doc.documentElement.localName).toBe('package');
    expect(ooxml).toContain('/_rels/.rels');
    expect(ooxml).toContain('/word/document.xml');
    expect(ooxml).toContain('<m:oMath>');
    expect(ooxml).not.toContain('<m:oMathPara');
    const back = ommlToLatex(ooxml);
    expect(back.isDisplay).toBe(false);
    expect(back.latex).toContain('a^{2}');
  });

  it('builds valid display equation Flat OPC', () => {
    const { ooxml } = latexToWordOoxml({ latex: 'E=mc^2', mode: 'display' });
    parseStrict(ooxml);
    expect(ooxml).toContain('<m:oMathPara>');
    expect(ooxml).toContain('<w:jc w:val="center"/>');
    const back = ommlToLatex(ooxml);
    expect(back.isDisplay).toBe(true);
  });

  it('builds right-numbered borderless 1x3 table with SEQ and bookmark', () => {
    const { ooxml } = latexToWordOoxml({
      latex: '\\frac{1}{2}mv^2',
      mode: 'right-numbered',
      bookmarkId: 'test01',
      fontFamily: 'Times New Roman',
      fontSizePt: 12,
    });
    const doc = parseStrict(ooxml);
    const tcs = Array.from(doc.getElementsByTagName('*')).filter((el) => el.localName === 'tc');
    expect(tcs.length).toBe(3);
    expect(ooxml).toContain('SEQ EquixEq \\* ARABIC');
    expect(ooxml).toContain('w:name="EquixEq_test01"');
    expect(ooxml).toContain('<w:jc w:val="right"/>');
    expect(ooxml).not.toContain('STYLEREF 1 \\s');
    expect(ooxml).toContain('<w:top w:val="none"');
  });

  it('builds left-numbered table with chapter prefix STYLEREF', () => {
    const { ooxml } = buildWordEquationOoxml({
      omml: '<m:oMath><m:r><m:t>x</m:t></m:r></m:oMath>',
      mode: 'left-numbered',
      chapterPrefix: true,
      bookmarkId: 'ch2eq1',
    }) ? { ooxml: buildWordEquationOoxml({
      omml: '<m:oMath><m:r><m:t>x</m:t></m:r></m:oMath>',
      mode: 'left-numbered',
      chapterPrefix: true,
      bookmarkId: 'ch2eq1',
    }) } : { ooxml: '' };
    parseStrict(ooxml);
    expect(ooxml).toContain('STYLEREF 1 \\s');
    expect(ooxml).toContain('SEQ EquixEq \\* ARABIC');
    expect(ooxml).toContain('<w:jc w:val="left"/>');
    expect(ooxml).toContain('w:name="EquixEq_ch2eq1"');
  });

  it('builds valid hyperlinked REF cross-reference OOXML', () => {
    const xml = buildCrossRefOoxml('EquixEq_abcd1234', '(2.3)');
    parseStrict(xml);
    expect(xml).toContain('REF EquixEq_abcd1234 \\h');
    expect(xml).toContain('(2.3)');
  });
});
