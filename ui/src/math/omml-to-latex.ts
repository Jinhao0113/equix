export interface OmmlToLatexResult {
  latex: string;
  isDisplay: boolean;
}

const UNICODE_TO_LATEX: Record<string, string> = {
  // Lowercase Greek
  '\u03B1': '\\alpha', '\u03B2': '\\beta', '\u03B3': '\\gamma', '\u03B4': '\\delta',
  '\u03B5': '\\varepsilon', '\u03F5': '\\epsilon', '\u03B6': '\\zeta', '\u03B7': '\\eta',
  '\u03B8': '\\theta', '\u03D1': '\\vartheta', '\u03B9': '\\iota', '\u03BA': '\\kappa',
  '\u03BB': '\\lambda', '\u03BC': '\\mu', '\u03BD': '\\nu', '\u03BE': '\\xi',
  '\u03C0': '\\pi', '\u03D6': '\\varpi', '\u03C1': '\\rho', '\u03F1': '\\varrho',
  '\u03C3': '\\sigma', '\u03C2': '\\varsigma', '\u03C4': '\\tau', '\u03C5': '\\upsilon',
  '\u03C6': '\\varphi', '\u03D5': '\\phi', '\u03C7': '\\chi', '\u03C8': '\\psi',
  '\u03C9': '\\omega',
  // Uppercase Greek
  '\u0393': '\\Gamma', '\u0394': '\\Delta', '\u0398': '\\Theta', '\u039B': '\\Lambda',
  '\u039E': '\\Xi', '\u03A0': '\\Pi', '\u03A3': '\\Sigma', '\u03A5': '\\Upsilon',
  '\u03A6': '\\Phi', '\u03A8': '\\Psi', '\u03A9': '\\Omega',
  // N-ary & big ops
  '\u2211': '\\sum', '\u220F': '\\prod', '\u2210': '\\coprod',
  '\u222B': '\\int', '\u222C': '\\iint', '\u222D': '\\iiint',
  '\u222E': '\\oint', '\u22C0': '\\bigwedge', '\u22C1': '\\bigvee',
  '\u22C2': '\\bigcap', '\u22C3': '\\bigcup', '\u2A01': '\\bigoplus',
  '\u2A02': '\\bigotimes',
  // Operators & relations
  '\u00D7': '\\times', '\u00F7': '\\div', '\u00B1': '\\pm', '\u2213': '\\mp',
  '\u00B7': '\\cdot', '\u22C5': '\\cdot', '\u2217': '\\ast', '\u2218': '\\circ',
  '\u2219': '\\bullet', '\u2295': '\\oplus', '\u2297': '\\otimes',
  '\u2264': '\\leq', '\u2265': '\\geq', '\u2260': '\\neq', '\u2248': '\\approx',
  '\u2261': '\\equiv', '\u223C': '\\sim', '\u2243': '\\simeq', '\u2245': '\\cong',
  '\u221D': '\\propto', '\u226A': '\\ll', '\u226B': '\\gg',
  '\u2208': '\\in', '\u2209': '\\notin', '\u220B': '\\ni',
  '\u2282': '\\subset', '\u2283': '\\supset', '\u2286': '\\subseteq', '\u2287': '\\supseteq',
  '\u222A': '\\cup', '\u2229': '\\cap', '\u2216': '\\setminus',
  '\u22A5': '\\perp', '\u2225': '\\parallel', '\u2223': '\\mid',
  '\u22A2': '\\vdash', '\u22A8': '\\models',
  // Calculus & logic
  '\u221E': '\\infty', '\u2202': '\\partial', '\u2207': '\\nabla',
  '\u2200': '\\forall', '\u2203': '\\exists', '\u2204': '\\nexists',
  '\u2205': '\\emptyset', '\u2300': '\\varnothing',
  '\u00AC': '\\neg', '\u2227': '\\land', '\u2228': '\\lor',
  '\u2234': '\\therefore', '\u2235': '\\because',
  '\u210F': '\\hbar', '\u2113': '\\ell', '\u211C': '\\Re', '\u2111': '\\Im',
  '\u2135': '\\aleph',
  // Arrows
  '\u2190': '\\leftarrow', '\u2192': '\\rightarrow', '\u2194': '\\leftrightarrow',
  '\u21D0': '\\Leftarrow', '\u21D2': '\\Rightarrow', '\u21D4': '\\Leftrightarrow',
  '\u21A6': '\\mapsto', '\u2191': '\\uparrow', '\u2193': '\\downarrow',
  '\u27F6': '\\longrightarrow', '\u27F5': '\\longleftarrow', '\u27F9': '\\Longrightarrow',
  // Dots & misc
  '\u2026': '\\ldots', '\u22EF': '\\cdots', '\u22EE': '\\vdots', '\u22F1': '\\ddots',
  '\u2212': '-', '\u2032': "'", '\u2033': "''",
  '\u2003': '\\quad', '\u2009': '\\,',
  '\u27E8': '\\langle', '\u27E9': '\\rangle',
  '\u2308': '\\lceil', '\u2309': '\\rceil',
  '\u230A': '\\lfloor', '\u230B': '\\rfloor',
  '\u2016': '\\|',
  '{': '\\{', '}': '\\}',
  '%': '\\%', '#': '\\#', '_': '\\_',
};

const DOUBLE_STRUCK_ASCII = new Map<string, string>([
  ['\u2102', 'C'], ['\u210D', 'H'], ['\u2115', 'N'], ['\u2119', 'P'],
  ['\u211A', 'Q'], ['\u211D', 'R'], ['\u2124', 'Z'],
]);

const KNOWN_FUNCS = new Set([
  'sin', 'cos', 'tan', 'cot', 'sec', 'csc',
  'arcsin', 'arccos', 'arctan', 'sinh', 'cosh', 'tanh', 'coth',
  'log', 'ln', 'lg', 'exp', 'lim', 'max', 'min', 'sup', 'inf',
  'det', 'dim', 'ker', 'deg', 'gcd', 'arg', 'mod', 'Pr',
]);

function decodeMathAlphanum(ch: string): { text: string; style?: 'b' | 'ds' | 's' } | null {
  const cp = ch.codePointAt(0);
  if (cp === undefined) return null;
  if (DOUBLE_STRUCK_ASCII.has(ch)) {
    return { text: DOUBLE_STRUCK_ASCII.get(ch)!, style: 'ds' };
  }
  // Mathematical Double-Struck A-Z: U+1D538..U+1D551
  if (cp >= 0x1d538 && cp <= 0x1d551) {
    return { text: String.fromCharCode(0x41 + (cp - 0x1d538)), style: 'ds' };
  }
  // Mathematical Bold A-Z / a-z: U+1D400..U+1D433
  if (cp >= 0x1d400 && cp <= 0x1d419) {
    return { text: String.fromCharCode(0x41 + (cp - 0x1d400)), style: 'b' };
  }
  if (cp >= 0x1d41a && cp <= 0x1d433) {
    return { text: String.fromCharCode(0x61 + (cp - 0x1d41a)), style: 'b' };
  }
  // Mathematical Italic A-Z / a-z: U+1D434..U+1D467
  if (cp >= 0x1d434 && cp <= 0x1d44d) {
    return { text: String.fromCharCode(0x41 + (cp - 0x1d434)) };
  }
  if (cp >= 0x1d44e && cp <= 0x1d467) {
    return { text: String.fromCharCode(0x61 + (cp - 0x1d44e)) };
  }
  // Mathematical Script A-Z: U+1D49C..U+1D4B5
  if (cp >= 0x1d49c && cp <= 0x1d4b5) {
    return { text: String.fromCharCode(0x41 + (cp - 0x1d49c)), style: 's' };
  }
  return null;
}

function escapeLatexText(text: string): string {
  return text
    .replace(/\\/g, '\\textbackslash ')
    .replace(/([{}%#&_$])/g, '\\$1');
}

function elementChildren(node: Element): Element[] {
  const out: Element[] = [];
  for (let i = 0; i < node.childNodes.length; i++) {
    const c = node.childNodes[i];
    if (c.nodeType === 1) out.push(c as Element);
  }
  return out;
}

function firstChild(node: Element, localName: string): Element | null {
  for (let i = 0; i < node.childNodes.length; i++) {
    const c = node.childNodes[i];
    if (c.nodeType === 1 && (c as Element).localName === localName) return c as Element;
  }
  return null;
}

function getValAttr(node: Element | null, localName = 'val'): string | null {
  if (!node) return null;
  for (let i = 0; i < node.attributes.length; i++) {
    const a = node.attributes[i];
    if (a.localName === localName) return a.value;
  }
  return null;
}

function isOneVal(val: string | null): boolean {
  return val === '1' || val === 'on' || val === 'true';
}

function convertDelimChar(ch: string, side: 'beg' | 'end'): string {
  if (!ch) return '.';
  switch (ch) {
    case '{': return '\\{';
    case '}': return '\\}';
    case '|': return '|';
    case '\u2016': return '\\|';
    case '\u2308': return '\\lceil';
    case '\u2309': return '\\rceil';
    case '\u230A': return '\\lfloor';
    case '\u230B': return '\\rfloor';
    case '\u2329': case '\u27E8': return '\\langle';
    case '\u232A': case '\u27E9': return '\\rangle';
    default:
      if (ch === '(' || ch === ')' || ch === '[' || ch === ']') return ch;
      return side === 'beg' ? ch : ch;
  }
}

function needsCmdSpace(cmd: string, next: string): boolean {
  if (!cmd.startsWith('\\') || !next) return false;
  if (!/^\\[a-zA-Z]+$/.test(cmd)) return false;
  return /^[a-zA-Z]/.test(next);
}

function joinTokens(tokens: string[]): string {
  let out = '';
  for (const t of tokens) {
    if (!t) continue;
    if (out && needsCmdSpace(out.match(/\\[a-zA-Z]+$/)?.[0] ?? '', t)) {
      out += ' ';
    }
    out += t;
  }
  return out;
}

function convertMathText(raw: string): string {
  const tokens: string[] = [];
  for (const ch of raw) {
    if (ch === '\u2061' || ch === '\u2062' || ch === '\u2063') continue;
    const ma = decodeMathAlphanum(ch);
    if (ma) {
      if (ma.style === 'ds') tokens.push(`\\mathbb{${ma.text}}`);
      else if (ma.style === 'b') tokens.push(`\\mathbf{${ma.text}}`);
      else if (ma.style === 's') tokens.push(`\\mathcal{${ma.text}}`);
      else tokens.push(ma.text);
      continue;
    }
    if (Object.prototype.hasOwnProperty.call(UNICODE_TO_LATEX, ch)) {
      tokens.push(UNICODE_TO_LATEX[ch]);
    } else {
      tokens.push(ch);
    }
  }
  return joinTokens(tokens);
}

function convertRun(node: Element): string {
  const rPr = firstChild(node, 'rPr');
  const tEl = firstChild(node, 't');
  const raw = tEl?.textContent ?? '';
  if (!raw) return '';

  const sty = getValAttr(rPr ? firstChild(rPr, 'sty') : null);
  const scr = getValAttr(rPr ? firstChild(rPr, 'scr') : null);
  const nor = rPr ? firstChild(rPr, 'nor') : null;

  if (nor !== null) {
    return `\\text{${escapeLatexText(raw)}}`;
  }
  if (scr === 'double-struck') {
    return `\\mathbb{${raw}}`;
  }
  if (scr === 'script') {
    return `\\mathcal{${raw}}`;
  }
  if (scr === 'fraktur') {
    return `\\mathfrak{${raw}}`;
  }
  if (sty === 'b' || sty === 'bi') {
    return `\\mathbf{${convertMathText(raw)}}`;
  }
  if (sty === 'p') {
    const trimmed = raw.trim();
    if (KNOWN_FUNCS.has(trimmed)) {
      return `\\${trimmed}`;
    }
    // Preserve pure numbers and single/symbol operators directly
    if (/^[0-9.,]+$/.test(trimmed)) {
      return raw;
    }
    // Multi-letter upright alphabetic text -> \text{...} (except math symbols)
    if (/^[a-zA-Z][a-zA-Z\s]+$/.test(raw) && !KNOWN_FUNCS.has(trimmed)) {
      return `\\text{${escapeLatexText(raw)}}`;
    }
    return convertMathText(raw);
  }
  return convertMathText(raw);
}

function convertChildren(node: Element): string {
  const kids = elementChildren(node).filter((k) => !k.localName.endsWith('Pr'));
  return joinTokens(kids.map((k) => convertOmmlNode(k)));
}

function wrapArg(s: string): string {
  return s;
}

function convertAcc(node: Element): string {
  const pr = firstChild(node, 'accPr');
  const chr = getValAttr(pr ? firstChild(pr, 'chr') : null) ?? '\u0302';
  const e = convertChildren(firstChild(node, 'e') ?? node);
  switch (chr) {
    case '^': case '\u02C6': case '\u0302': return `\\hat{${e}}`;
    case '~': case '\u02DC': case '\u0303': return `\\tilde{${e}}`;
    case '\u02C7': case '\u030C': return `\\check{${e}}`;
    case '\u02D8': case '\u0306': return `\\breve{${e}}`;
    case '\u02D9': case '\u0307': return `\\dot{${e}}`;
    case '\u00A8': case '\u0308': return `\\ddot{${e}}`;
    case '\u20DB': return `\\dddot{${e}}`;
    case '\u00B4': case '\u0301': return `\\acute{${e}}`;
    case '`': case '\u0300': return `\\grave{${e}}`;
    case '\u2192': case '\u20D7': return `\\vec{${e}}`;
    case '\u2190': case '\u20D6': return `\\overleftarrow{${e}}`;
    case '\u2194': case '\u20E1': return `\\overleftrightarrow{${e}}`;
    case '\u0304': case '\u00AF': case '\u203E': return `\\bar{${e}}`;
    case '\u030A': case '\u02DA': return `\\mathring{${e}}`;
    default: return `\\hat{${e}}`;
  }
}

function convertOmmlNode(node: Element): string {
  switch (node.localName) {
    case 'oMath':
    case 'oMathPara':
    case 'e':
      return convertChildren(node);

    case 'r':
      return convertRun(node);

    case 'f': {
      const pr = firstChild(node, 'fPr');
      const type = getValAttr(pr ? firstChild(pr, 'type') : null);
      const num = firstChild(node, 'num');
      const den = firstChild(node, 'den');
      const numLatex = num ? convertChildren(num) : '';
      const denLatex = den ? convertChildren(den) : '';
      if (type === 'noBar') {
        return `\\binom{${numLatex}}{${denLatex}}`;
      }
      return `\\frac{${numLatex}}{${denLatex}}`;
    }

    case 'rad': {
      const pr = firstChild(node, 'radPr');
      const degHide = isOneVal(getValAttr(pr ? firstChild(pr, 'degHide') : null));
      const deg = firstChild(node, 'deg');
      const degLatex = deg ? convertChildren(deg).trim() : '';
      const e = firstChild(node, 'e');
      const eLatex = e ? convertChildren(e) : '';
      if (degHide || !degLatex) {
        return `\\sqrt{${eLatex}}`;
      }
      return `\\sqrt[${degLatex}]{${eLatex}}`;
    }

    case 'sSup': {
      const e = firstChild(node, 'e');
      const sup = firstChild(node, 'sup');
      return `${e ? convertChildren(e) : ''}^{${sup ? convertChildren(sup) : ''}}`;
    }

    case 'sSub': {
      const e = firstChild(node, 'e');
      const sub = firstChild(node, 'sub');
      return `${e ? convertChildren(e) : ''}_{${sub ? convertChildren(sub) : ''}}`;
    }

    case 'sSubSup': {
      const e = firstChild(node, 'e');
      const sub = firstChild(node, 'sub');
      const sup = firstChild(node, 'sup');
      return `${e ? convertChildren(e) : ''}_{${sub ? convertChildren(sub) : ''}}^{${sup ? convertChildren(sup) : ''}}`;
    }

    case 'sPre': {
      const sub = firstChild(node, 'sub');
      const sup = firstChild(node, 'sup');
      const e = firstChild(node, 'e');
      const s1 = sub ? convertChildren(sub) : '';
      const s2 = sup ? convertChildren(sup) : '';
      return `{}_{${s1}}^{${s2}}${e ? convertChildren(e) : ''}`;
    }

    case 'nary': {
      const pr = firstChild(node, 'naryPr');
      const chr = getValAttr(pr ? firstChild(pr, 'chr') : null) ?? '\u222B';
      const subHide = isOneVal(getValAttr(pr ? firstChild(pr, 'subHide') : null));
      const supHide = isOneVal(getValAttr(pr ? firstChild(pr, 'supHide') : null));
      const opLatex = UNICODE_TO_LATEX[chr] ?? chr;
      const sub = firstChild(node, 'sub');
      const sup = firstChild(node, 'sup');
      const e = firstChild(node, 'e');
      const subLatex = !subHide && sub ? convertChildren(sub) : '';
      const supLatex = !supHide && sup ? convertChildren(sup) : '';
      const eLatex = e ? convertChildren(e) : '';
      let out = opLatex;
      if (subLatex) out += `_{${subLatex}}`;
      if (supLatex) out += `^{${supLatex}}`;
      if (eLatex) out += (needsCmdSpace(out, eLatex) ? ' ' : '') + eLatex;
      return out;
    }

    case 'd': {
      const pr = firstChild(node, 'dPr');
      const begRaw = getValAttr(pr ? firstChild(pr, 'begChr') : null);
      const endRaw = getValAttr(pr ? firstChild(pr, 'endChr') : null);
      const begChr = begRaw === null ? '(' : begRaw;
      const endChr = endRaw === null ? ')' : endRaw;
      const sepChr = getValAttr(pr ? firstChild(pr, 'sepChr') : null) ?? ',';
      const es = elementChildren(node).filter((k) => k.localName === 'e');
      // Special-case \begin{cases}: left '{', empty right, single matrix inside
      if (begChr === '{' && endChr === '' && es.length === 1) {
        const maybeM = firstChild(es[0], 'm');
        if (maybeM) {
          const rows = elementChildren(maybeM).filter((k) => k.localName === 'mr');
          const rowStrs = rows.map((r) =>
            elementChildren(r)
              .filter((c) => c.localName === 'e')
              .map((c) => convertChildren(c))
              .join(' & '),
          );
          return `\\begin{cases} ${rowStrs.join(' \\\\ ')} \\end{cases}`;
        }
      }
      const body = es.map((el) => convertChildren(el)).join(sepChr);
      const l = convertDelimChar(begChr, 'beg');
      const r = convertDelimChar(endChr, 'end');
      return `\\left${l}${body}\\right${r}`;
    }

    case 'm': {
      const rows = elementChildren(node).filter((k) => k.localName === 'mr');
      const rowStrs = rows.map((r) =>
        elementChildren(r)
          .filter((c) => c.localName === 'e')
          .map((c) => convertChildren(c))
          .join(' & '),
      );
      return `\\begin{matrix} ${rowStrs.join(' \\\\ ')} \\end{matrix}`;
    }

    case 'eqArr': {
      const es = elementChildren(node).filter((k) => k.localName === 'e');
      return `\\begin{aligned} ${es.map((el) => convertChildren(el)).join(' \\\\ ')} \\end{aligned}`;
    }

    case 'acc':
      return convertAcc(node);

    case 'bar': {
      const pr = firstChild(node, 'barPr');
      const pos = getValAttr(pr ? firstChild(pr, 'pos') : null) ?? 'top';
      const e = convertChildren(firstChild(node, 'e') ?? node);
      return pos === 'bot' ? `\\underline{${e}}` : `\\overline{${e}}`;
    }

    case 'groupChr': {
      const pr = firstChild(node, 'groupChrPr');
      const chr = getValAttr(pr ? firstChild(pr, 'chr') : null) ?? '\u23DF';
      const pos = getValAttr(pr ? firstChild(pr, 'pos') : null) ?? 'bot';
      const e = convertChildren(firstChild(node, 'e') ?? node);
      if (chr === '\u23DE' || pos === 'top') return `\\overbrace{${e}}`;
      return `\\underbrace{${e}}`;
    }

    case 'limLow': {
      const e = firstChild(node, 'e');
      const lim = firstChild(node, 'lim');
      const eLatex = e ? convertChildren(e) : '';
      const limLatex = lim ? convertChildren(lim) : '';
      return `${eLatex}_{${limLatex}}`;
    }

    case 'limUpp': {
      const e = firstChild(node, 'e');
      const lim = firstChild(node, 'lim');
      const eLatex = e ? convertChildren(e) : '';
      const limLatex = lim ? convertChildren(lim) : '';
      return `\\overset{${limLatex}}{${eLatex}}`;
    }

    case 'func': {
      const fName = firstChild(node, 'fName');
      const e = firstChild(node, 'e');
      const nameLatex = fName ? convertChildren(fName) : '';
      const eLatex = e ? convertChildren(e) : '';
      return joinTokens([nameLatex, eLatex]);
    }

    case 'box':
    case 'phant':
    case 'borderBox': {
      const e = firstChild(node, 'e');
      return e ? wrapArg(convertChildren(e)) : '';
    }

    default:
      return convertChildren(node);
  }
}

/**
 * Convert Word OMML (<m:oMath>, <m:oMathPara>, or full Flat OPC <pkg:package>) back to LaTeX.
 */
export function ommlToLatex(xml: string): OmmlToLatexResult {
  const parser = new DOMParser();
  const doc = parser.parseFromString(xml, 'application/xml');
  const err = doc.getElementsByTagName('parsererror')[0];
  if (err) {
    throw new Error(`Invalid OMML/OOXML XML: ${err.textContent ?? 'parse error'}`);
  }

  const all = doc.getElementsByTagName('*');
  let oMathEl: Element | null = null;
  for (let i = 0; i < all.length; i++) {
    if (all[i].localName === 'oMath') {
      oMathEl = all[i];
      break;
    }
  }
  if (!oMathEl) {
    throw new Error('No <m:oMath> element found in XML');
  }

  const parent = oMathEl.parentElement;
  const isDisplay = parent !== null && parent.localName === 'oMathPara';
  const latex = convertOmmlNode(oMathEl).trim();
  return { latex, isDisplay };
}
