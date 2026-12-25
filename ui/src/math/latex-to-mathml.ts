import { mathjax } from 'mathjax-full/js/mathjax.js';
import { TeX } from 'mathjax-full/js/input/tex.js';
import { AllPackages } from 'mathjax-full/js/input/tex/AllPackages.js';
import { liteAdaptor } from 'mathjax-full/js/adaptors/liteAdaptor.js';
import { RegisterHTMLHandler } from 'mathjax-full/js/handlers/html.js';
import { SerializedMmlVisitor } from 'mathjax-full/js/core/MmlTree/SerializedMmlVisitor.js';

const adaptor = liteAdaptor();
RegisterHTMLHandler(adaptor);

const texInput = new TeX({
  packages: AllPackages.filter((p) => p !== 'bussproofs'),
  formatError: (_jax: unknown, err: unknown) => {
    throw err;
  },
});

const mmlDoc = mathjax.document('', {
  InputJax: texInput,
});

const mmlVisitor = new SerializedMmlVisitor();

/**
 * Strip common LaTeX math delimiters ($...$, $$...$$, \(...\), \[...\])
 * and return the bare LaTeX body along with detected display mode.
 */
export function stripLatexDelimiters(raw: string): { latex: string; display: boolean } {
  let s = raw.trim();
  if (s.startsWith('$$') && s.endsWith('$$') && s.length >= 4) {
    return { latex: s.slice(2, -2).trim(), display: true };
  }
  if (s.startsWith('\\[') && s.endsWith('\\]') && s.length >= 4) {
    return { latex: s.slice(2, -2).trim(), display: true };
  }
  if (s.startsWith('\\(') && s.endsWith('\\)') && s.length >= 4) {
    return { latex: s.slice(2, -2).trim(), display: false };
  }
  if (s.startsWith('$') && s.endsWith('$') && s.length >= 2) {
    return { latex: s.slice(1, -1).trim(), display: false };
  }
  return { latex: s, display: false };
}

/**
 * Convert a LaTeX expression synchronously to Presentation MathML using MathJax 3.
 */
export function latexToMathMl(latex: string, display = false): string {
  const cleaned = latex.trim();
  if (!cleaned) {
    return '<math xmlns="http://www.w3.org/1998/Math/MathML"><mrow/></math>';
  }
  const node = mmlDoc.convert(cleaned, { display });
  const mml = mmlVisitor.visitTree(node);
  return mml.replace(/<math(?![^>]*xmlns=)/, '<math xmlns="http://www.w3.org/1998/Math/MathML"');
}

export { adaptor as sharedLiteAdaptor };
