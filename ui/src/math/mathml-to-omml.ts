export interface MathMlToOmmlOptions {
  fontFamily?: string;
  fontSizePt?: number;
  display?: boolean;
  target?: 'word' | 'powerpoint';
  color?: string;
}

function escapeXml(text: string): string {
  return text
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

function parseXml(xml: string): Document {
  const parser = new DOMParser();
  const doc = parser.parseFromString(xml, 'application/xml');
  const err = doc.getElementsByTagName('parsererror')[0];
  if (err) {
    throw new Error(`Invalid MathML XML: ${err.textContent ?? 'parse error'}`);
  }
  return doc;
}

const NARY_OPS = new Set([
  '\u2211', // ∑
  '\u220F', // ∏
  '\u2210', // ∐
  '\u222B', // ∫
  '\u222C', // ∬
  '\u222D', // ∭
  '\u222E', // ∮
  '\u222F', // ∯
  '\u2230', // ∰
  '\u22C0', // ⋀
  '\u22C1', // ⋁
  '\u22C2', // ⋂
  '\u22C3', // ⋃
  '\u2A00', // ⨀
  '\u2A01', // ⨁
  '\u2A02', // ⨂
]);

const ACCENT_CHARS = new Set([
  '^', '\u02C6', '\u0302', // hat
  '~', '\u02DC', '\u0303', // tilde
  '\u02C7', '\u030C',      // check
  '\u02D8', '\u0306',      // breve
  '\u02D9', '\u0307',      // dot
  '\u00A8', '\u0308',      // ddot
  '\u20DB',                // dddot
  '\u00B4', '\u0301',      // acute
  '`', '\u0300',           // grave
  '\u2192', '\u20D7',      // vec
  '\u2190', '\u20D6',      // lvec
  '\u2194', '\u20E1',      // lrvec
  '\u030A', '\u02DA',      // ring
]);

const BAR_CHARS = new Set(['\u00AF', '\u203E', '_', '\u0332', '\u0304', '\u2015', '\u2500']);
const OVER_GROUP_CHARS = new Set(['\u23DE', '\u23B4', '\u23DC']); // ⏞ ⎴ ⏜
const UNDER_GROUP_CHARS = new Set(['\u23DF', '\u23B5', '\u23DD']); // ⏟ ⎵ ⏝

const OPEN_DELIMS = new Map<string, string>([
  ['(', ')'],
  ['[', ']'],
  ['{', '}'],
  ['|', '|'],
  ['\u2016', '\u2016'], // ‖
  ['\u2308', '\u2309'], // ⌈ ⌉
  ['\u230A', '\u230B'], // ⌊ ⌋
  ['\u2329', '\u232A'], // 〈 〉
  ['\u27E8', '\u27E9'], // ⟨ ⟩
]);

const CLOSE_DELIMS = new Set([')', ']', '}', '|', '\u2016', '\u2309', '\u230B', '\u232A', '\u27E9']);

const KNOWN_FUNCS = new Set([
  'sin', 'cos', 'tan', 'cot', 'sec', 'csc',
  'arcsin', 'arccos', 'arctan', 'arccot',
  'sinh', 'cosh', 'tanh', 'coth',
  'log', 'ln', 'lg', 'exp',
  'lim', 'limsup', 'liminf', 'max', 'min', 'sup', 'inf',
  'det', 'dim', 'ker', 'deg', 'gcd', 'lcm', 'arg', 'mod', 'Pr', 'Re', 'Im',
]);

function normalizeAccentChar(ch: string): string {
  switch (ch) {
    case '^': case '\u02C6': return '\u0302';
    case '~': case '\u02DC': return '\u0303';
    case '\u02C7': return '\u030C';
    case '\u02D8': return '\u0306';
    case '\u02D9': return '\u0307';
    case '\u00A8': return '\u0308';
    case '\u00B4': return '\u0301';
    case '`': return '\u0300';
    case '\u2192': return '\u20D7';
    case '\u2190': return '\u20D6';
    case '\u2194': return '\u20E1';
    case '\u02DA': return '\u030A';
    default: return ch;
  }
}

function buildRunPr(options: MathMlToOmmlOptions, style?: 'p' | 'b' | 'i' | 'bi' | 's' | 'ds'): string {
  const parts: string[] = [];
  if (style === 'p') {
    parts.push('<m:rPr><m:sty m:val="p"/></m:rPr>');
  } else if (style === 'b') {
    parts.push('<m:rPr><m:sty m:val="b"/></m:rPr>');
  } else if (style === 'bi') {
    parts.push('<m:rPr><m:sty m:val="bi"/></m:rPr>');
  } else if (style === 's') {
    parts.push('<m:rPr><m:scr m:val="script"/><m:sty m:val="p"/></m:rPr>');
  } else if (style === 'ds') {
    parts.push('<m:rPr><m:scr m:val="double-struck"/><m:sty m:val="p"/></m:rPr>');
  }

  if (options.target === 'powerpoint') {
    const attrs: string[] = ['lang="en-US"'];
    if (options.fontSizePt && options.fontSizePt > 0) {
      attrs.push(`sz="${Math.round(options.fontSizePt * 100)}"`);
    }
    if (style === 'b' || style === 'bi') {
      attrs.push('b="1"');
    }
    attrs.push('smtClean="0"');

    const aKids: string[] = [];
    if (options.color) {
      const hex = options.color.replace(/^#/, '').toUpperCase();
      if (/^[0-9A-F]{6}$/.test(hex)) {
        aKids.push(`<a:solidFill><a:srgbClr val="${hex}"/></a:solidFill>`);
      }
    }
    if (options.fontFamily) {
      const f = escapeXml(options.fontFamily);
      aKids.push(`<a:latin typeface="${f}"/>`);
    }

    if (aKids.length > 0) {
      parts.push(`<a:rPr ${attrs.join(' ')}>${aKids.join('')}</a:rPr>`);
    } else {
      parts.push(`<a:rPr ${attrs.join(' ')}/>`);
    }
    return parts.join('');
  }

  const wParts: string[] = [];
  if (options.fontFamily) {
    const f = escapeXml(options.fontFamily);
    wParts.push(`<w:rFonts w:ascii="${f}" w:hAnsi="${f}"/>`);
  }
  if (options.fontSizePt && options.fontSizePt > 0) {
    const halfPt = Math.round(options.fontSizePt * 2);
    wParts.push(`<w:sz w:val="${halfPt}"/><w:szCs w:val="${halfPt}"/>`);
  }
  if (style === 'b' || style === 'bi') {
    wParts.push('<w:b/>');
  }
  if (wParts.length > 0) {
    parts.push(`<w:rPr>${wParts.join('')}</w:rPr>`);
  }
  return parts.join('');
}

function makeRun(text: string, options: MathMlToOmmlOptions, style?: 'p' | 'b' | 'i' | 'bi' | 's' | 'ds'): string {
  if (!text) return '';
  const needsSpace = /^\s|\s$/.test(text);
  const spaceAttr = needsSpace ? ' xml:space="preserve"' : '';
  const rPr = buildRunPr(options, style);
  return `<m:r>${rPr}<m:t${spaceAttr}>${escapeXml(text)}</m:t></m:r>`;
}

function elementChildren(node: Element): Element[] {
  const out: Element[] = [];
  for (let i = 0; i < node.childNodes.length; i++) {
    const c = node.childNodes[i];
    if (c.nodeType === 1) {
      out.push(c as Element);
    }
  }
  return out;
}

function directText(node: Element): string {
  return (node.textContent ?? '').trim();
}

function mapMathVariant(mv: string | null): 'p' | 'b' | 'i' | 'bi' | 's' | 'ds' | undefined {
  switch (mv) {
    case 'normal': return 'p';
    case 'bold': return 'b';
    case 'italic': return 'i';
    case 'bold-italic': return 'bi';
    case 'script':
    case 'bold-script': return 's';
    case 'double-struck': return 'ds';
    default: return undefined;
  }
}

function unwrapSingleOp(node: Element): string | null {
  const tag = node.localName;
  if (tag === 'mo' || tag === 'mi') {
    return directText(node);
  }
  if (tag === 'mrow' || tag === 'mstyle' || tag === 'mpadded') {
    const kids = elementChildren(node);
    if (kids.length === 1) return unwrapSingleOp(kids[0]);
  }
  return null;
}

function isStretchyDelim(node: Element): { char: string; isOpen: boolean; isClose: boolean } | null {
  if (node.localName !== 'mo') return null;
  const ch = directText(node);
  const fenceAttr = node.getAttribute('fence');
  const stretchyAttr = node.getAttribute('stretchy');
  const isKnownOpen = OPEN_DELIMS.has(ch);
  const isKnownClose = CLOSE_DELIMS.has(ch);
  if (!isKnownOpen && !isKnownClose) return null;
  if (fenceAttr === 'false' && stretchyAttr !== 'true') return null;
  return { char: ch, isOpen: isKnownOpen, isClose: isKnownClose };
}

function convertChildren(nodes: Element[], options: MathMlToOmmlOptions): string {
  const out: string[] = [];
  let i = 0;
  while (i < nodes.length) {
    const cur = nodes[i];
    // Detect stretchy delimiter pair: <mo>(</mo> ... <mo>)</mo>
    const open = isStretchyDelim(cur);
    if (open && open.isOpen && cur.getAttribute('fence') !== 'false') {
      const expectedClose = OPEN_DELIMS.get(open.char)!;
      // Only group into <m:d> if there is a matching close delimiter at depth 0
      // and either the pair is explicitly fenced/stretchy OR contains a tall construct (frac, mtable, etc.)
      let depth = 1;
      let matchIdx = -1;
      let hasTall = false;
      for (let j = i + 1; j < nodes.length; j++) {
        const inner = nodes[j];
        if (inner.localName === 'mfrac' || inner.localName === 'mtable' || inner.localName === 'mroot' || inner.localName === 'msqrt' || inner.localName === 'munderover') {
          hasTall = true;
        }
        const d = isStretchyDelim(inner);
        if (d) {
          if (d.char === open.char && d.char !== expectedClose) {
            depth++;
          } else if (d.char === expectedClose) {
            depth--;
            if (depth === 0) {
              matchIdx = j;
              break;
            }
          }
        }
      }
      const explicitStretch =
        cur.getAttribute('stretchy') === 'true' ||
        (matchIdx > i && nodes[matchIdx].getAttribute('stretchy') === 'true');
      if (matchIdx > i && (explicitStretch || hasTall)) {
        const innerXml = convertChildren(nodes.slice(i + 1, matchIdx), options);
        const beg = escapeXml(open.char);
        const end = escapeXml(expectedClose);
        out.push(`<m:d><m:dPr><m:begChr m:val="${beg}"/><m:endChr m:val="${end}"/></m:dPr><m:e>${innerXml}</m:e></m:d>`);
        i = matchIdx + 1;
        continue;
      }
    }

    // Handle MathJax's <mo> cases / <mtable> inside single <mrow>
    out.push(convertNode(cur, options));
    i++;
  }
  return out.join('');
}

function makeNary(
  chr: string,
  subXml: string,
  supXml: string,
  bodyXml: string,
  limLoc: 'undOvr' | 'subSup',
): string {
  const subHide = subXml ? '' : '<m:subHide m:val="1"/>';
  const supHide = supXml ? '' : '<m:supHide m:val="1"/>';
  return (
    `<m:nary>` +
    `<m:naryPr><m:chr m:val="${escapeXml(chr)}"/><m:limLoc m:val="${limLoc}"/>${subHide}${supHide}</m:naryPr>` +
    `<m:sub>${subXml}</m:sub>` +
    `<m:sup>${supXml}</m:sup>` +
    `<m:e>${bodyXml}</m:e>` +
    `</m:nary>`
  );
}

function convertNode(node: Element, options: MathMlToOmmlOptions): string {
  const tag = node.localName;
  const kids = elementChildren(node);

  switch (tag) {
    case 'math':
    case 'mrow':
    case 'mstyle':
    case 'mpadded':
    case 'semantics': {
      // For <semantics>, only convert the first child (Presentation MathML)
      const list = tag === 'semantics' ? kids.slice(0, 1) : kids;
      // Handle <mrow> containing n-ary operator + trailing integrand/body
      const naryResult = tryConvertMrowNary(list, options);
      if (naryResult) return naryResult;
      // Handle single-sided stretchy brace (e.g. \begin{cases}: <mo>{</mo><mtable>...</mtable>[<mo/>])
      const nonEmpty = list.filter((el) => !(el.localName === 'mo' && directText(el) === ''));
      if (nonEmpty.length === 2 && nonEmpty[0].localName === 'mo' && nonEmpty[1].localName === 'mtable') {
        const ch = directText(nonEmpty[0]);
        if (ch === '{' || ch === '(' || ch === '[' || ch === '|') {
          const tableXml = convertNode(nonEmpty[1], options);
          return `<m:d><m:dPr><m:begChr m:val="${escapeXml(ch)}"/><m:endChr m:val=""/></m:dPr><m:e>${tableXml}</m:e></m:d>`;
        }
      }
      return convertChildren(list, options);
    }

    case 'mphantom': {
      return `<m:phant><m:phantPr><m:show m:val="0"/></m:phantPr><m:e>${convertChildren(kids, options)}</m:e></m:phant>`;
    }

    case 'menclose': {
      return `<m:borderBox><m:e>${convertChildren(kids, options)}</m:e></m:borderBox>`;
    }

    case 'mi': {
      const text = directText(node);
      if (!text) return '';
      const mv = mapMathVariant(node.getAttribute('mathvariant'));
      if (mv) return makeRun(text, options, mv);
      // Multi-character identifiers (sin, cos, lim, etc.) default to upright in MathML
      if (text.length > 1 || KNOWN_FUNCS.has(text)) {
        return makeRun(text, options, 'p');
      }
      return makeRun(text, options);
    }

    case 'mn': {
      const mv = mapMathVariant(node.getAttribute('mathvariant')) ?? 'p';
      return makeRun(directText(node), options, mv);
    }

    case 'mo': {
      const text = node.textContent ?? '';
      // Skip invisible function application / invisible times
      if (text === '\u2061' || text === '\u2062' || text === '\u2063' || text === '\u2064') {
        return '';
      }
      return makeRun(text, options, 'p');
    }

    case 'mtext': {
      const text = node.textContent ?? '';
      return makeRun(text, options, 'p');
    }

    case 'mspace': {
      const w = node.getAttribute('width') ?? '';
      if (w.startsWith('2') || w.startsWith('1')) {
        return makeRun('\u2003', options, 'p'); // em space
      }
      return makeRun('\u2009', options, 'p'); // thin space
    }

    case 'mfrac': {
      const num = kids[0] ? convertNode(kids[0], options) : '';
      const den = kids[1] ? convertNode(kids[1], options) : '';
      const thick = node.getAttribute('linethickness');
      if (thick === '0' || thick === '0pt' || thick === '0px') {
        return `<m:f><m:fPr><m:type m:val="noBar"/></m:fPr><m:num>${num}</m:num><m:den>${den}</m:den></m:f>`;
      }
      const bevelled = node.getAttribute('bevelled') === 'true';
      const fPr = bevelled ? '<m:fPr><m:type m:val="skw"/></m:fPr>' : '';
      return `<m:f>${fPr}<m:num>${num}</m:num><m:den>${den}</m:den></m:f>`;
    }

    case 'msqrt': {
      return `<m:rad><m:radPr><m:degHide m:val="1"/></m:radPr><m:deg/><m:e>${convertChildren(kids, options)}</m:e></m:rad>`;
    }

    case 'mroot': {
      const base = kids[0] ? convertNode(kids[0], options) : '';
      const deg = kids[1] ? convertNode(kids[1], options) : '';
      return `<m:rad><m:deg>${deg}</m:deg><m:e>${base}</m:e></m:rad>`;
    }

    case 'msup': {
      const base = kids[0];
      const sup = kids[1];
      const op = base ? unwrapSingleOp(base) : null;
      if (op && NARY_OPS.has(op)) {
        const limLoc = op.includes('\u222B') || op.includes('\u222E') || op === '\u222C' || op === '\u222D' || op === '\u222F' || op === '\u2230' ? 'subSup' : 'undOvr';
        return makeNary(op, '', sup ? convertNode(sup, options) : '', '', limLoc);
      }
      return `<m:sSup><m:e>${base ? convertNode(base, options) : ''}</m:e><m:sup>${sup ? convertNode(sup, options) : ''}</m:sup></m:sSup>`;
    }

    case 'msub': {
      const base = kids[0];
      const sub = kids[1];
      const op = base ? unwrapSingleOp(base) : null;
      if (op && NARY_OPS.has(op)) {
        const limLoc = op === '\u222B' || op === '\u222C' || op === '\u222D' || op === '\u222E' || op === '\u222F' || op === '\u2230' ? 'subSup' : 'undOvr';
        return makeNary(op, sub ? convertNode(sub, options) : '', '', '', limLoc);
      }
      return `<m:sSub><m:e>${base ? convertNode(base, options) : ''}</m:e><m:sub>${sub ? convertNode(sub, options) : ''}</m:sub></m:sSub>`;
    }

    case 'msubsup': {
      const base = kids[0];
      const sub = kids[1];
      const sup = kids[2];
      const op = base ? unwrapSingleOp(base) : null;
      if (op && NARY_OPS.has(op)) {
        return makeNary(
          op,
          sub ? convertNode(sub, options) : '',
          sup ? convertNode(sup, options) : '',
          '',
          'subSup',
        );
      }
      return (
        `<m:sSubSup>` +
        `<m:e>${base ? convertNode(base, options) : ''}</m:e>` +
        `<m:sub>${sub ? convertNode(sub, options) : ''}</m:sub>` +
        `<m:sup>${sup ? convertNode(sup, options) : ''}</m:sup>` +
        `</m:sSubSup>`
      );
    }

    case 'mmultiscripts': {
      // Find <mprescripts/> separator
      const preIdx = kids.findIndex((k) => k.localName === 'mprescripts');
      if (preIdx >= 0) {
        const base = kids[0] ? convertNode(kids[0], options) : '';
        const preSub = kids[preIdx + 1] && kids[preIdx + 1].localName !== 'none' ? convertNode(kids[preIdx + 1], options) : '';
        const preSup = kids[preIdx + 2] && kids[preIdx + 2].localName !== 'none' ? convertNode(kids[preIdx + 2], options) : '';
        let xml = `<m:sPre><m:sub>${preSub}</m:sub><m:sup>${preSup}</m:sup><m:e>${base}</m:e></m:sPre>`;
        // Also wrap post-scripts if present
        if (preIdx > 1) {
          const postSub = kids[1].localName !== 'none' ? convertNode(kids[1], options) : '';
          const postSup = kids[2] && kids[2].localName !== 'none' ? convertNode(kids[2], options) : '';
          if (postSub && postSup) {
            xml = `<m:sSubSup><m:e>${xml}</m:e><m:sub>${postSub}</m:sub><m:sup>${postSup}</m:sup></m:sSubSup>`;
          } else if (postSub) {
            xml = `<m:sSub><m:e>${xml}</m:e><m:sub>${postSub}</m:sub></m:sSub>`;
          } else if (postSup) {
            xml = `<m:sSup><m:e>${xml}</m:e><m:sup>${postSup}</m:sup></m:sSup>`;
          }
        }
        return xml;
      }
      return convertChildren(kids, options);
    }

    case 'mover': {
      const base = kids[0];
      const over = kids[1];
      const overOp = over ? unwrapSingleOp(over) : null;
      if (overOp) {
        if (BAR_CHARS.has(overOp)) {
          return `<m:bar><m:barPr><m:pos m:val="top"/></m:barPr><m:e>${base ? convertNode(base, options) : ''}</m:e></m:bar>`;
        }
        if (OVER_GROUP_CHARS.has(overOp)) {
          return `<m:groupChr><m:groupChrPr><m:chr m:val="${escapeXml(overOp)}"/><m:pos m:val="top"/><m:vertJc m:val="bot"/></m:groupChrPr><m:e>${base ? convertNode(base, options) : ''}</m:e></m:groupChr>`;
        }
        if (ACCENT_CHARS.has(overOp)) {
          const norm = normalizeAccentChar(overOp);
          return `<m:acc><m:accPr><m:chr m:val="${escapeXml(norm)}"/></m:accPr><m:e>${base ? convertNode(base, options) : ''}</m:e></m:acc>`;
        }
      }
      const baseOp = base ? unwrapSingleOp(base) : null;
      if (baseOp && NARY_OPS.has(baseOp)) {
        return makeNary(baseOp, '', over ? convertNode(over, options) : '', '', 'undOvr');
      }
      return `<m:limUpp><m:e>${base ? convertNode(base, options) : ''}</m:e><m:lim>${over ? convertNode(over, options) : ''}</m:lim></m:limUpp>`;
    }

    case 'munder': {
      const base = kids[0];
      const under = kids[1];
      const underOp = under ? unwrapSingleOp(under) : null;
      if (underOp) {
        if (BAR_CHARS.has(underOp)) {
          return `<m:bar><m:barPr><m:pos m:val="bot"/></m:barPr><m:e>${base ? convertNode(base, options) : ''}</m:e></m:bar>`;
        }
        if (UNDER_GROUP_CHARS.has(underOp)) {
          return `<m:groupChr><m:groupChrPr><m:chr m:val="${escapeXml(underOp)}"/><m:pos m:val="bot"/><m:vertJc m:val="top"/></m:groupChrPr><m:e>${base ? convertNode(base, options) : ''}</m:e></m:groupChr>`;
        }
      }
      const baseOp = base ? unwrapSingleOp(base) : null;
      if (baseOp && NARY_OPS.has(baseOp)) {
        return makeNary(baseOp, under ? convertNode(under, options) : '', '', '', 'undOvr');
      }
      return `<m:limLow><m:e>${base ? convertNode(base, options) : ''}</m:e><m:lim>${under ? convertNode(under, options) : ''}</m:lim></m:limLow>`;
    }

    case 'munderover': {
      const base = kids[0];
      const under = kids[1];
      const over = kids[2];
      const baseOp = base ? unwrapSingleOp(base) : null;
      if (baseOp && NARY_OPS.has(baseOp)) {
        return makeNary(
          baseOp,
          under ? convertNode(under, options) : '',
          over ? convertNode(over, options) : '',
          '',
          'undOvr',
        );
      }
      const inner = `<m:limLow><m:e>${base ? convertNode(base, options) : ''}</m:e><m:lim>${under ? convertNode(under, options) : ''}</m:lim></m:limLow>`;
      return `<m:limUpp><m:e>${inner}</m:e><m:lim>${over ? convertNode(over, options) : ''}</m:lim></m:limUpp>`;
    }

    case 'mfenced': {
      const beg = escapeXml(node.getAttribute('open') ?? '(');
      const end = escapeXml(node.getAttribute('close') ?? ')');
      const sep = node.getAttribute('separators') ?? ',';
      const sepXml = sep !== ',' ? `<m:sepChr m:val="${escapeXml(sep)}"/>` : '';
      const elements = kids.map((k) => `<m:e>${convertNode(k, options)}</m:e>`).join('');
      return `<m:d><m:dPr><m:begChr m:val="${beg}"/><m:endChr m:val="${end}"/>${sepXml}</m:dPr>${elements}</m:d>`;
    }

    case 'mtable': {
      const rows = kids.filter((k) => k.localName === 'mtr' || k.localName === 'mlabeledtr');
      const mrs = rows.map((row) => {
        const cells = elementChildren(row).filter((c) => c.localName === 'mtd');
        const es = cells.map((cell) => `<m:e>${convertChildren(elementChildren(cell), options)}</m:e>`).join('');
        return `<m:mr>${es}</m:mr>`;
      });
      const maxCols = Math.max(1, ...rows.map((r) => elementChildren(r).filter((c) => c.localName === 'mtd').length));
      const mcs = `<m:mcs><m:mc><m:mcPr><m:count m:val="${maxCols}"/><m:mcJc m:val="center"/></m:mcPr></m:mc></m:mcs>`;
      return `<m:m><m:mPr>${mcs}</m:mPr>${mrs.join('')}</m:m>`;
    }

    case 'none':
    case 'mprescripts':
    case 'malignmark':
    case 'maligngroup':
      return '';

    default:
      if (kids.length > 0) return convertChildren(kids, options);
      return makeRun(directText(node), options);
  }
}

function tryConvertMrowNary(kids: Element[], options: MathMlToOmmlOptions): string | null {
  if (kids.length < 2) return null;
  const first = kids[0];
  let chr: string | null = null;
  let subXml = '';
  let supXml = '';
  let limLoc: 'undOvr' | 'subSup' = 'undOvr';

  if (first.localName === 'munderover' || first.localName === 'msubsup') {
    const fc = elementChildren(first);
    const op = fc[0] ? unwrapSingleOp(fc[0]) : null;
    if (op && NARY_OPS.has(op)) {
      chr = op;
      subXml = fc[1] ? convertNode(fc[1], options) : '';
      supXml = fc[2] ? convertNode(fc[2], options) : '';
      limLoc = first.localName === 'msubsup' ? 'subSup' : 'undOvr';
    }
  } else if (first.localName === 'munder' || first.localName === 'msub') {
    const fc = elementChildren(first);
    const op = fc[0] ? unwrapSingleOp(fc[0]) : null;
    if (op && NARY_OPS.has(op)) {
      chr = op;
      subXml = fc[1] ? convertNode(fc[1], options) : '';
      limLoc = first.localName === 'msub' ? 'subSup' : 'undOvr';
    }
  } else if (first.localName === 'mover' || first.localName === 'msup') {
    const fc = elementChildren(first);
    const op = fc[0] ? unwrapSingleOp(fc[0]) : null;
    if (op && NARY_OPS.has(op)) {
      chr = op;
      supXml = fc[1] ? convertNode(fc[1], options) : '';
      limLoc = first.localName === 'msup' ? 'subSup' : 'undOvr';
    }
  }

  if (!chr) return null;
  const bodyXml = convertChildren(kids.slice(1), options);
  return makeNary(chr, subXml, supXml, bodyXml, limLoc);
}

/**
 * Convert Presentation MathML XML to Word OMML (<m:oMath> or <m:oMathPara>).
 */
export function mathMlToOmml(mathml: string, options: MathMlToOmmlOptions = {}): string {
  const doc = parseXml(mathml);
  const root = doc.documentElement;
  const inner = convertNode(root, options);
  const nsDecl =
    options.target === 'powerpoint'
      ? 'xmlns:m="http://schemas.openxmlformats.org/officeDocument/2006/math" xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"'
      : 'xmlns:m="http://schemas.openxmlformats.org/officeDocument/2006/math" xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"';
  const oMath = `<m:oMath ${nsDecl}>${inner}</m:oMath>`;
  if (options.display) {
    return `<m:oMathPara ${nsDecl}>${oMath}</m:oMathPara>`;
  }
  return oMath;
}
