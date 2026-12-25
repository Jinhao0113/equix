export type EquationInsertMode = 'inline' | 'display' | 'right-numbered' | 'left-numbered';

export interface WordEquationOoxmlParams {
  omml: string;
  mode: EquationInsertMode;
  chapterPrefix?: boolean;
  bookmarkId?: string;
  fontFamily?: string;
  fontSizePt?: number;
}

const PKG_NS = 'http://schemas.microsoft.com/office/2006/xmlPackage';
const REL_NS = 'http://schemas.openxmlformats.org/package/2006/relationships';
const W_NS = 'http://schemas.openxmlformats.org/wordprocessingml/2006/main';
const M_NS = 'http://schemas.openxmlformats.org/officeDocument/2006/math';
const R_NS = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships';

function escapeXml(text: string): string {
  return text
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

function stripRedundantXmlns(omml: string): string {
  return omml
    .replace(/\s+xmlns:m="[^"]*"/g, '')
    .replace(/\s+xmlns:w="[^"]*"/g, '')
    .trim();
}

function ensureOMathPara(cleanOmml: string): string {
  if (cleanOmml.startsWith('<m:oMathPara')) {
    return cleanOmml;
  }
  return `<m:oMathPara>${cleanOmml}</m:oMathPara>`;
}

function ensureOMathInline(cleanOmml: string): string {
  const m = cleanOmml.match(/^<m:oMathPara[^>]*>([\s\S]*)<\/m:oMathPara>$/);
  return m ? m[1].trim() : cleanOmml;
}

export function makeBookmarkName(rawId?: string): string {
  if (rawId) {
    const clean = rawId.replace(/[^a-zA-Z0-9_]/g, '').slice(0, 30);
    if (clean.startsWith('EquixEq_')) return clean;
    if (clean.length > 0) return `EquixEq_${clean}`;
  }
  const hex = Math.floor(Math.random() * 0xffffffff)
    .toString(16)
    .padStart(8, '0');
  return `EquixEq_${hex}`;
}

function makeNumericBookmarkId(name: string): number {
  let h = 2166136261;
  for (let i = 0; i < name.length; i++) {
    h ^= name.charCodeAt(i);
    h = Math.imul(h, 16777619);
  }
  return (h >>> 1) % 900000 + 1000;
}

function buildFieldRuns(instr: string, rPr: string, placeholder = '1'): string {
  return (
    `<w:r>${rPr}<w:fldChar w:fldCharType="begin"/></w:r>` +
    `<w:r>${rPr}<w:instrText xml:space="preserve"> ${escapeXml(instr)} </w:instrText></w:r>` +
    `<w:r>${rPr}<w:fldChar w:fldCharType="separate"/></w:r>` +
    `<w:r>${rPr}<w:t>${escapeXml(placeholder)}</w:t></w:r>` +
    `<w:r>${rPr}<w:fldChar w:fldCharType="end"/></w:r>`
  );
}

function buildRunPrXml(fontFamily?: string, fontSizePt?: number): string {
  const parts: string[] = [];
  if (fontFamily) {
    const f = escapeXml(fontFamily);
    parts.push(`<w:rFonts w:ascii="${f}" w:hAnsi="${f}" w:cs="${f}"/>`);
  }
  if (fontSizePt && fontSizePt > 0) {
    const sz = Math.round(fontSizePt * 2);
    parts.push(`<w:sz w:val="${sz}"/><w:szCs w:val="${sz}"/>`);
  }
  return parts.length ? `<w:rPr>${parts.join('')}</w:rPr>` : '';
}

function buildNumberCellXml(
  align: 'left' | 'right',
  chapterPrefix: boolean,
  bmName: string,
  bmId: number,
  fontFamily?: string,
  fontSizePt?: number,
): string {
  const rPr = buildRunPrXml(fontFamily ?? 'Times New Roman', fontSizePt);
  const seqField = buildFieldRuns('SEQ EquixEq \\* ARABIC', rPr, '1');
  const chapterPart = chapterPrefix
    ? buildFieldRuns('STYLEREF 1 \\s', rPr, '1') + `<w:r>${rPr}<w:t>.</w:t></w:r>`
    : '';
  return (
    `<w:tc>` +
    `<w:tcPr><w:tcW w:w="750" w:type="pct"/><w:vAlign w:val="center"/></w:tcPr>` +
    `<w:p>` +
    `<w:pPr><w:spacing w:before="0" w:after="0"/><w:jc w:val="${align}"/></w:pPr>` +
    `<w:bookmarkStart w:id="${bmId}" w:name="${escapeXml(bmName)}"/>` +
    `<w:r>${rPr}<w:t>(</w:t></w:r>` +
    chapterPart +
    seqField +
    `<w:r>${rPr}<w:t>)</w:t></w:r>` +
    `<w:bookmarkEnd w:id="${bmId}"/>` +
    `</w:p>` +
    `</w:tc>`
  );
}

function wrapFlatOpc(bodyContent: string): string {
  return (
    `<?xml version="1.0" encoding="UTF-8" standalone="yes"?>` +
    `<pkg:package xmlns:pkg="${PKG_NS}">` +
    `<pkg:part pkg:name="/_rels/.rels" pkg:contentType="application/vnd.openxmlformats-package.relationships+xml">` +
    `<pkg:xmlData>` +
    `<Relationships xmlns="${REL_NS}">` +
    `<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>` +
    `</Relationships>` +
    `</pkg:xmlData>` +
    `</pkg:part>` +
    `<pkg:part pkg:name="/word/document.xml" pkg:contentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml">` +
    `<pkg:xmlData>` +
    `<w:document xmlns:w="${W_NS}" xmlns:m="${M_NS}" xmlns:r="${R_NS}">` +
    `<w:body>${bodyContent}</w:body>` +
    `</w:document>` +
    `</pkg:xmlData>` +
    `</pkg:part>` +
    `</pkg:package>`
  );
}

/**
 * Wrap an OMML equation into a complete Word Flat OPC package suitable for Selection.InsertXML().
 */
export function buildWordEquationOoxml(params: WordEquationOoxmlParams): string {
  const cleanOmml = stripRedundantXmlns(params.omml);

  if (params.mode === 'inline') {
    const inlineMath = ensureOMathInline(cleanOmml);
    return wrapFlatOpc(`<w:p>${inlineMath}</w:p>`);
  }

  const paraMath = ensureOMathPara(cleanOmml);

  if (params.mode === 'display') {
    return wrapFlatOpc(
      `<w:p><w:pPr><w:jc w:val="center"/></w:pPr>${paraMath}</w:p>`,
    );
  }

  const bmName = makeBookmarkName(params.bookmarkId);
  const bmId = makeNumericBookmarkId(bmName);
  const chapter = Boolean(params.chapterPrefix);

  const emptyCell =
    `<w:tc>` +
    `<w:tcPr><w:tcW w:w="750" w:type="pct"/><w:vAlign w:val="center"/></w:tcPr>` +
    `<w:p><w:pPr><w:spacing w:before="0" w:after="0"/></w:pPr></w:p>` +
    `</w:tc>`;

  const eqCell =
    `<w:tc>` +
    `<w:tcPr><w:tcW w:w="3500" w:type="pct"/><w:vAlign w:val="center"/></w:tcPr>` +
    `<w:p><w:pPr><w:spacing w:before="0" w:after="0"/><w:jc w:val="center"/></w:pPr>${paraMath}</w:p>` +
    `</w:tc>`;

  const leftCell =
    params.mode === 'left-numbered'
      ? buildNumberCellXml('left', chapter, bmName, bmId, params.fontFamily, params.fontSizePt)
      : emptyCell;

  const rightCell =
    params.mode === 'right-numbered'
      ? buildNumberCellXml('right', chapter, bmName, bmId, params.fontFamily, params.fontSizePt)
      : emptyCell;

  const tableXml =
    `<w:tbl>` +
    `<w:tblPr>` +
    `<w:tblW w:w="5000" w:type="pct"/>` +
    `<w:tblBorders>` +
    `<w:top w:val="none" w:sz="0" w:space="0" w:color="auto"/>` +
    `<w:left w:val="none" w:sz="0" w:space="0" w:color="auto"/>` +
    `<w:bottom w:val="none" w:sz="0" w:space="0" w:color="auto"/>` +
    `<w:right w:val="none" w:sz="0" w:space="0" w:color="auto"/>` +
    `<w:insideH w:val="none" w:sz="0" w:space="0" w:color="auto"/>` +
    `<w:insideV w:val="none" w:sz="0" w:space="0" w:color="auto"/>` +
    `</w:tblBorders>` +
    `<w:tblLayout w:type="fixed"/>` +
    `<w:tblCellMar>` +
    `<w:top w:w="40" w:type="dxa"/><w:left w:w="0" w:type="dxa"/>` +
    `<w:bottom w:w="40" w:type="dxa"/><w:right w:w="0" w:type="dxa"/>` +
    `</w:tblCellMar>` +
    `</w:tblPr>` +
    `<w:tr>${leftCell}${eqCell}${rightCell}</w:tr>` +
    `</w:tbl>`;

  return wrapFlatOpc(tableXml);
}

/**
 * Build a Word Flat OPC package containing a hyperlinked REF cross-reference field.
 */
export function buildCrossRefOoxml(bookmarkName: string, displayText = '(1)'): string {
  const safeName = bookmarkName.replace(/[^a-zA-Z0-9_]/g, '');
  if (!safeName) {
    throw new Error('Bookmark name cannot be empty');
  }
  const field = buildFieldRuns(`REF ${safeName} \\h`, '', displayText);
  return wrapFlatOpc(`<w:p>${field}</w:p>`);
}
