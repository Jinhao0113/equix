export { latexToMathMl, stripLatexDelimiters } from './latex-to-mathml';
export { mathMlToOmml, type MathMlToOmmlOptions } from './mathml-to-omml';
export { ommlToLatex, type OmmlToLatexResult } from './omml-to-latex';
export {
  buildWordEquationOoxml,
  buildCrossRefOoxml,
  makeBookmarkName,
  type EquationInsertMode,
  type WordEquationOoxmlParams,
} from './ooxml-templates';
export { latexToSvg, svgToPngBase64, type LatexToSvgOptions, type LatexToSvgResult } from './svg-export';
export {
  extractEquationNativeStream,
  parseMtefToLatex,
  type MtefParseResult,
} from './mtef-parser';
export {
  buildPptxEquationPackage,
  extractLatexFromPptClipboardZip,
  type PptxEquationParams,
  type PptxEquationPackage,
} from './pptx-builder';
export { bytesToBase64, base64ToBytes, createZipBytes, extractXmlFromZip } from './zip-util';

import { latexToMathMl } from './latex-to-mathml';
import { mathMlToOmml } from './mathml-to-omml';
import { buildWordEquationOoxml, type EquationInsertMode } from './ooxml-templates';

export interface LatexToWordOoxmlParams {
  latex: string;
  mode: EquationInsertMode;
  chapterPrefix?: boolean;
  bookmarkId?: string;
  fontFamily?: string;
  fontSizePt?: number;
}

export function latexToWordOoxml(params: LatexToWordOoxmlParams): { omml: string; ooxml: string } {
  const display = params.mode !== 'inline';
  const mathml = latexToMathMl(params.latex, display);
  const omml = mathMlToOmml(mathml, {
    display,
    fontFamily: params.fontFamily,
    fontSizePt: params.fontSizePt,
  });
  const ooxml = buildWordEquationOoxml({
    omml,
    mode: params.mode,
    chapterPrefix: params.chapterPrefix,
    bookmarkId: params.bookmarkId,
    fontFamily: params.fontFamily,
    fontSizePt: params.fontSizePt,
  });
  return { omml, ooxml };
}
