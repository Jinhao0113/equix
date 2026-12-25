import { mathjax } from 'mathjax-full/js/mathjax.js';
import { TeX } from 'mathjax-full/js/input/tex.js';
import { AllPackages } from 'mathjax-full/js/input/tex/AllPackages.js';
import { SVG } from 'mathjax-full/js/output/svg.js';
import { sharedLiteAdaptor } from './latex-to-mathml';

const svgOutput = new SVG({
  fontCache: 'none',
});

const texInput = new TeX({
  packages: AllPackages,
  formatError: (_jax: unknown, err: unknown) => {
    throw err;
  },
});

const svgDoc = mathjax.document('', {
  InputJax: texInput,
  OutputJax: svgOutput,
});

export interface LatexToSvgOptions {
  color?: string;
  fontSizePt?: number;
  display?: boolean;
}

export interface LatexToSvgResult {
  svg: string;
  widthPt: number;
  heightPt: number;
}

function parseExAttr(svg: string, attr: 'width' | 'height', fontSizePt: number): number {
  const re = new RegExp(`${attr}="([0-9.]+)(ex|em|px|pt)?"`);
  const m = svg.match(re);
  if (!m) return fontSizePt * 2;
  const val = parseFloat(m[1]);
  const unit = m[2] ?? 'ex';
  switch (unit) {
    case 'pt': return val;
    case 'px': return val * 0.75;
    case 'em': return val * fontSizePt;
    case 'ex':
    default: return val * fontSizePt * 0.45;
  }
}

/**
 * Render LaTeX to a standalone path-only SVG suitable for PowerPoint insertion.
 * Uses MathJax fontCache: 'none' so zero external font files are needed.
 */
export function latexToSvg(latex: string, options: LatexToSvgOptions = {}): LatexToSvgResult {
  const color = (options.color ?? '#000000').trim() || '#000000';
  const fontSizePt = options.fontSizePt && options.fontSizePt > 0 ? options.fontSizePt : 24;
  const display = options.display !== false;
  const cleaned = latex.trim() || ' ';

  const container = svgDoc.convert(cleaned, { display });
  let svg = sharedLiteAdaptor.innerHTML(container);

  const rawW = parseExAttr(svg, 'width', fontSizePt);
  const rawH = parseExAttr(svg, 'height', fontSizePt);
  const widthPt = Math.max(4, Math.round(rawW * 100) / 100);
  const heightPt = Math.max(4, Math.round(rawH * 100) / 100);

  // Strip wrapper attributes that can confuse PowerPoint SVG importer
  svg = svg
    .replace(/\srole="img"/g, '')
    .replace(/\sfocusable="false"/g, '')
    .replace(/\sstyle="[^"]*"/g, '');

  // Ensure explicit xmlns, pt dimensions, and direct fill/stroke color
  svg = svg.replace(/<svg\b[^>]*>/, (openTag) => {
    const vbMatch = openTag.match(/viewBox="([^"]+)"/);
    const vbAttr = vbMatch ? ` viewBox="${vbMatch[1]}"` : '';
    return `<svg xmlns="http://www.w3.org/2000/svg" width="${widthPt}pt" height="${heightPt}pt"${vbAttr} color="${color}" fill="${color}">`;
  });

  // Replace currentColor directly so PowerPoint preserves chosen color
  svg = svg.replace(/currentColor/g, color);

  return { svg, widthPt, heightPt };
}

/**
 * Rasterize a standalone SVG to a transparent high-DPI PNG (base64 without data: prefix).
 * Runs inside Browser / WebView2 using HTMLCanvasElement.
 */
export async function svgToPngBase64(
  svg: string,
  widthPt: number,
  heightPt: number,
  dpi = 600,
): Promise<{ pngBase64: string; widthPx: number; heightPx: number }> {
  const scale = dpi / 72;
  const widthPx = Math.max(16, Math.ceil(widthPt * scale));
  const heightPx = Math.max(16, Math.ceil(heightPt * scale));

  const svgBlob = new Blob([svg], { type: 'image/svg+xml;charset=utf-8' });
  const url = URL.createObjectURL(svgBlob);

  try {
    const img = await new Promise<HTMLImageElement>((resolve, reject) => {
      const el = new Image();
      el.onload = () => resolve(el);
      el.onerror = () => reject(new Error('Failed to load SVG into Image for PNG export'));
      el.src = url;
    });

    const canvas = document.createElement('canvas');
    canvas.width = widthPx;
    canvas.height = heightPx;
    const ctx = canvas.getContext('2d');
    if (!ctx) {
      throw new Error('2D canvas context unavailable');
    }
    ctx.clearRect(0, 0, widthPx, heightPx);
    ctx.drawImage(img, 0, 0, widthPx, heightPx);

    const dataUrl = canvas.toDataURL('image/png');
    const commaIdx = dataUrl.indexOf(',');
    if (commaIdx < 0) {
      throw new Error('Invalid PNG data URL');
    }
    return {
      pngBase64: dataUrl.slice(commaIdx + 1),
      widthPx,
      heightPx,
    };
  } finally {
    URL.revokeObjectURL(url);
  }
}
