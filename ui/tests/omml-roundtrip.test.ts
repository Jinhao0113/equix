import { describe, expect, it } from 'vitest';
import { latexToMathMl, mathMlToOmml, ommlToLatex, stripLatexDelimiters } from '../src/math';

describe('stripLatexDelimiters', () => {
  it('detects display and inline delimiters', () => {
    expect(stripLatexDelimiters('$$x^2 + 1$$')).toEqual({ latex: 'x^2 + 1', display: true });
    expect(stripLatexDelimiters('\\[a/b\\]')).toEqual({ latex: 'a/b', display: true });
    expect(stripLatexDelimiters('\\(x+y\\)')).toEqual({ latex: 'x+y', display: false });
    expect(stripLatexDelimiters('$E=mc^2$')).toEqual({ latex: 'E=mc^2', display: false });
    expect(stripLatexDelimiters('x^2')).toEqual({ latex: 'x^2', display: false });
  });
});

describe('LaTeX -> MathML -> OMML -> LaTeX round-trip', () => {
  const cases: Array<{ name: string; latex: string; display?: boolean; expectContains: string[]; ommlContains?: string[] }> = [
    { name: 'simple polynomial', latex: 'x^2 + 2x + 1', expectContains: ['x', '^{2}', '+2', '+1'], ommlContains: ['<m:sSup>'] },
    { name: 'Einstein', latex: 'E = mc^{2}', expectContains: ['E', '=', 'mc^{2}'], ommlContains: ['<m:sSup>'] },
    { name: 'fraction', latex: '\\frac{a+b}{c-d}', expectContains: ['\\frac{', 'a+b', 'c-d'], ommlContains: ['<m:f>', '<m:num>', '<m:den>'] },
    { name: 'nested fraction', latex: '\\frac{1}{1+\\frac{1}{x}}', expectContains: ['\\frac{1}{1+\\frac{1}{x}}'], ommlContains: ['<m:f>'] },
    { name: 'binomial', latex: '\\binom{n}{k}', expectContains: ['\\binom{n}{k}'], ommlContains: ['noBar'] },
    { name: 'square root', latex: '\\sqrt{x^2+y^2}', expectContains: ['\\sqrt{', 'x^{2}', 'y^{2}'], ommlContains: ['<m:rad>', 'degHide'] },
    { name: 'nth root', latex: '\\sqrt[3]{x}', expectContains: ['\\sqrt[3]{x}'], ommlContains: ['<m:deg>'] },
    { name: 'subscript', latex: 'a_{i,j}', expectContains: ['a_{i,j}'], ommlContains: ['<m:sSub>'] },
    { name: 'sub and sup', latex: 'x_i^2', expectContains: ['x_{i}^{2}'], ommlContains: ['<m:sSubSup>'] },
    { name: 'sum with limits', latex: '\\sum_{i=1}^{n} i^2', display: true, expectContains: ['\\sum', '_{i=1}', '^{n}', 'i^{2}'], ommlContains: ['<m:nary>', '∑'] },
    { name: 'product with limits', latex: '\\prod_{k=1}^{m} a_k', display: true, expectContains: ['\\prod', '_{k=1}', '^{m}'], ommlContains: ['<m:nary>', '∏'] },
    { name: 'integral', latex: '\\int_{0}^{\\infty} e^{-x^2} dx', display: true, expectContains: ['\\int', '_{0}', '^{\\infty}', 'dx'], ommlContains: ['<m:nary>', '∫'] },
    { name: 'contour integral', latex: '\\oint_{C} F \\cdot dr', display: true, expectContains: ['\\oint', '\\cdot'], ommlContains: ['<m:nary>', '∮'] },
    { name: 'double integral', latex: '\\iint_{D} f(x,y) dx dy', display: true, expectContains: ['\\iint'], ommlContains: ['∬'] },
    { name: 'greek letters', latex: '\\alpha + \\beta = \\gamma \\Delta', expectContains: ['\\alpha', '\\beta', '\\gamma', '\\Delta'] },
    { name: 'relations', latex: 'x \\leq y \\geq z \\neq 0', expectContains: ['\\leq', '\\geq', '\\neq'] },
    { name: 'arrows', latex: 'A \\Rightarrow B \\leftrightarrow C', expectContains: ['\\Rightarrow', '\\leftrightarrow'] },
    { name: 'sets', latex: 'x \\in \\mathbb{R}, A \\subseteq B \\cup C', expectContains: ['\\in', '\\mathbb{R}', '\\subseteq', '\\cup'] },
    { name: 'delimiters with fraction', latex: '\\left(\\frac{x}{y}\\right)^2', expectContains: ['\\left(', '\\frac{x}{y}', '\\right)', '^{2}'], ommlContains: ['<m:d>'] },
    { name: 'matrix', latex: '\\begin{pmatrix} a & b \\\\ c & d \\end{pmatrix}', display: true, expectContains: ['\\begin{matrix}', 'a & b', 'c & d', '\\end{matrix}'], ommlContains: ['<m:m>', '<m:mr>'] },
    { name: 'cases', latex: 'f(x) = \\begin{cases} x^2 & x \\ge 0 \\\\ -x & x < 0 \\end{cases}', display: true, expectContains: ['\\begin{cases}', '\\\\', '\\end{cases}'], ommlContains: ['<m:d>', '<m:m>'] },
    { name: 'overline', latex: '\\overline{AB}', expectContains: ['\\overline{AB}'], ommlContains: ['<m:bar>'] },
    { name: 'underline', latex: '\\underline{x}', expectContains: ['\\underline{x}'], ommlContains: ['pos m:val="bot"'] },
    { name: 'hat and vec', latex: '\\hat{x} + \\vec{v}', expectContains: ['\\hat{x}', '\\vec{v}'], ommlContains: ['<m:acc>'] },
    { name: 'tilde and dot', latex: '\\tilde{y} + \\dot{q}', expectContains: ['\\tilde{y}', '\\dot{q}'], ommlContains: ['<m:acc>'] },
    { name: 'underbrace', latex: '\\underbrace{a+b+c}', expectContains: ['\\underbrace{a+b+c}'], ommlContains: ['<m:groupChr>'] },
    { name: 'quadratic formula', latex: 'x = \\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}', display: true, expectContains: ['\\frac{', '\\pm', '\\sqrt{', '2a'] },
    { name: 'text in math', latex: 'x = 1 \\text{ for all } x > 0', expectContains: ['for all'] },
    { name: 'partial derivative', latex: '\\frac{\\partial f}{\\partial x}', expectContains: ['\\frac{', '\\partial'] },
    { name: 'limit', latex: '\\lim_{x \\to 0} \\frac{\\sin x}{x} = 1', display: true, expectContains: ['lim', '\\frac{', 'sin', '=1'] },
  ];

  for (const tc of cases) {
    it(`handles ${tc.name}`, () => {
      const mml = latexToMathMl(tc.latex, Boolean(tc.display));
      expect(mml).toContain('<math');
      const omml = mathMlToOmml(mml, { display: Boolean(tc.display), fontFamily: 'Cambria Math', fontSizePt: 11 });
      expect(omml).toContain('<m:oMath');
      if (tc.display) expect(omml).toContain('<m:oMathPara');
      expect(omml).toContain('<w:rFonts w:ascii="Cambria Math"');
      expect(omml).toContain('<w:sz w:val="22"');

      if (tc.ommlContains) {
        for (const frag of tc.ommlContains) {
          expect(omml).toContain(frag);
        }
      }

      const back = ommlToLatex(omml);
      expect(back.isDisplay).toBe(Boolean(tc.display));
      for (const frag of tc.expectContains) {
        expect(back.latex).toContain(frag);
      }
    });
  }
});
