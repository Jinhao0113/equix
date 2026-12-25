export type UiLang = 'zh' | 'en';

export interface UiStrings {
  pageTitle: string;
  subtitleEquation: string;
  subtitleCrossRef: string;
  subtitleFormat: string;
  visualEditor: string;
  latexSource: string;
  latexPlaceholder: string;
  mode: string;
  modeInline: string;
  modeDisplay: string;
  modeRightNum: string;
  modeLeftNum: string;
  chapterPrefix: string;
  font: string;
  sizePt: string;
  format: string;
  formatOmml: string;
  formatSvg: string;
  formatPng: string;
  color: string;
  colorBlack: string;
  colorWhite: string;
  colorBlue: string;
  colorRed: string;
  colorCustom: string;
  standalonePreview: string;
  hintEquation: string;
  hintCrossRef: string;
  hintFormat: string;
  cancel: string;
  insertEquation: string;
  insertRef: string;
  applyFormat: string;
  searchPlaceholder: string;
  noBookmarks: string;
  fontFamily: string;
  fontSizePt: string;
  scope: string;
  scopeDocument: string;
  scopeSelection: string;
  scopeSlide: string;
  scopePresentation: string;
  hintFormatPpt: string;
  errEmptyLatex: string;
  errInvalidLatex: string;
  langToggleLabel: string;
  paletteTabs: Record<string, string>;
}

const ZH: UiStrings = {
  pageTitle: 'Equix 公式编辑器',
  subtitleEquation: '公式编辑器',
  subtitleCrossRef: '插入交叉引用',
  subtitleFormat: '批量设置公式格式',
  visualEditor: '可视化编辑 (WYSIWYG)',
  latexSource: 'LaTeX 源码',
  latexPlaceholder: '例如：\\int_{0}^{\\infty} e^{-x^2}\\,dx = \\frac{\\sqrt{\\pi}}{2}',
  mode: '排版',
  modeInline: '行内公式',
  modeDisplay: '居中公式',
  modeRightNum: '右编号 (1)',
  modeLeftNum: '左编号 (1)',
  chapterPrefix: '章节前缀',
  font: '字体',
  sizePt: '字号 (pt)',
  format: '格式',
  formatOmml: '原生公式 (OMML)',
  formatSvg: '矢量 SVG',
  formatPng: '透明 PNG (600 DPI)',
  color: '颜色',
  colorBlack: '黑色',
  colorWhite: '白色',
  colorBlue: '蓝色',
  colorRed: '红色',
  colorCustom: '自定义颜色',
  standalonePreview: '独立预览 (OMML / SVG)',
  hintEquation: 'Ctrl+Enter：插入 · Esc：取消',
  hintCrossRef: '插入可点击跳转的 Word REF 交叉引用域',
  hintFormat: '批量更新所选范围的 OMML 公式字体与字号',
  cancel: '取消',
  insertEquation: '插入公式',
  insertRef: '插入引用',
  applyFormat: '应用格式',
  searchPlaceholder: '搜索编号公式...',
  noBookmarks: '当前文档中未找到 Equix 编号公式。',
  fontFamily: '公式字体',
  fontSizePt: '字号 (pt)',
  scope: '应用范围',
  scopeDocument: '整个文档',
  scopeSelection: '当前选区',
  scopeSlide: '当前幻灯片',
  scopePresentation: '整个演示文稿',
  hintFormatPpt: '批量更新幻灯片内原生公式的字体、字号与颜色',
  errEmptyLatex: '请先输入公式内容。',
  errInvalidLatex: 'LaTeX 语法有误',
  langToggleLabel: 'EN',
  paletteTabs: {
    common: '常用模板',
    greek: '希腊字母',
    ops: '运算符与关系',
    arrows: '箭头',
    calculus: '微积分',
    matrices: '矩阵与分界符',
    accents: '修饰与字体',
  },
};

const EN: UiStrings = {
  pageTitle: 'Equix Equation Editor',
  subtitleEquation: 'Equation Editor',
  subtitleCrossRef: 'Insert Cross-Reference',
  subtitleFormat: 'Batch Format Equations',
  visualEditor: 'Visual Editor (WYSIWYG)',
  latexSource: 'LaTeX Source',
  latexPlaceholder: 'e.g. \\int_{0}^{\\infty} e^{-x^2}\\,dx = \\frac{\\sqrt{\\pi}}{2}',
  mode: 'Mode',
  modeInline: 'Inline',
  modeDisplay: 'Display (Centered)',
  modeRightNum: 'Right-Numbered (1)',
  modeLeftNum: 'Left-Numbered (1)',
  chapterPrefix: 'Chapter Prefix',
  font: 'Font',
  sizePt: 'Size (pt)',
  format: 'Format',
  formatOmml: 'Native Equation (OMML)',
  formatSvg: 'Vector SVG',
  formatPng: 'PNG (600 DPI)',
  color: 'Color',
  colorBlack: 'Black',
  colorWhite: 'White',
  colorBlue: 'Blue',
  colorRed: 'Red',
  colorCustom: 'Custom color',
  standalonePreview: 'Standalone Preview (OMML / SVG)',
  hintEquation: 'Ctrl+Enter: Insert · Esc: Cancel',
  hintCrossRef: 'Inserts a live Word REF hyperlink field',
  hintFormat: 'Updates OMML equation font and size',
  cancel: 'Cancel',
  insertEquation: 'Insert Equation',
  insertRef: 'Insert Reference',
  applyFormat: 'Apply Format',
  searchPlaceholder: 'Search equations...',
  noBookmarks: 'No Equix numbered equations found in this document.',
  fontFamily: 'Font Family',
  fontSizePt: 'Font Size (pt)',
  scope: 'Scope',
  scopeDocument: 'Whole Document',
  scopeSelection: 'Current Selection',
  scopeSlide: 'Current Slide',
  scopePresentation: 'Entire Presentation',
  hintFormatPpt: 'Updates font, size, and color for native PPT equations',
  errEmptyLatex: 'Please enter an equation first.',
  errInvalidLatex: 'Invalid LaTeX syntax',
  langToggleLabel: '中文',
  paletteTabs: {
    common: 'Common',
    greek: 'Greek',
    ops: 'Ops & Rel',
    arrows: 'Arrows',
    calculus: 'Calculus',
    matrices: 'Matrices',
    accents: 'Accents',
  },
};

export function getStrings(lang: UiLang): UiStrings {
  return lang === 'zh' ? ZH : EN;
}

export function detectDefaultLang(): UiLang {
  const nav = (typeof navigator !== 'undefined' ? navigator.language : '').toLowerCase();
  return nav.startsWith('zh') ? 'zh' : 'en';
}
