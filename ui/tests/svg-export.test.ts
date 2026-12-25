import { describe, expect, it } from 'vitest';
import { latexToSvg } from '../src/math';

describe('latexToSvg', () => {
  it('renders standalone path-only SVG with explicit pt size and custom color', () => {
    const res = latexToSvg('\\int_{0}^{\\infty} e^{-x^2}\\,dx = \\frac{\\sqrt{\\pi}}{2}', {
      color: '#1e40af',
      fontSizePt: 28,
      display: true,
    });
    expect(res.svg).toContain('xmlns="http://www.w3.org/2000/svg"');
    expect(res.svg).toContain('<path');
    expect(res.svg).toContain('#1e40af');
    expect(res.svg).not.toContain('currentColor');
    expect(res.svg).not.toContain('<use');
    expect(res.svg).not.toMatch(/href="https?:/);
    expect(res.widthPt).toBeGreaterThan(20);
    expect(res.heightPt).toBeGreaterThan(10);
  });
});
