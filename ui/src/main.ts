import 'mathlive';
import { MathfieldElement } from 'mathlive';
import 'mathlive/fonts.css';
import './style.css';
import { PALETTE_TABS } from './palette';
import { detectDefaultLang, getStrings, type UiLang } from './i18n';
import {
  initHostBridge,
  isWebView2,
  postToHost,
  type BookmarkEntry,
  type HostOpenMessage,
} from './bridge';
import {
  buildCrossRefOoxml,
  buildPptxEquationPackage,
  latexToSvg,
  latexToWordOoxml,
  svgToPngBase64,
  type EquationInsertMode,
} from './math';

// Strictly offline: point MathLive fonts to locally bundled ./fonts and disable sounds
MathfieldElement.fontsDirectory = './fonts';
MathfieldElement.soundsDirectory = null;

interface AppState {
  lang: UiLang;
  host: 'word' | 'powerpoint';
  dialog: 'equation' | 'crossref' | 'format';
  pptDisplay: boolean;
  bookmarkId?: string;
  bookmarks: BookmarkEntry[];
  selectedBookmark?: BookmarkEntry;
  activeTab: string;
}

const state: AppState = {
  lang: detectDefaultLang(),
  host: 'word',
  dialog: 'equation',
  pptDisplay: true,
  bookmarks: [],
  activeTab: PALETTE_TABS[0].id,
};

const $ = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;

const hostBadge = $<HTMLSpanElement>('host-badge');
const modeIndicator = $<HTMLDivElement>('mode-indicator');
const langBtn = $<HTMLButtonElement>('btn-lang');
const viewEquation = $<HTMLElement>('view-equation');
const viewCrossRef = $<HTMLElement>('view-crossref');
const viewFormat = $<HTMLElement>('view-format');
const controlsWord = $<HTMLDivElement>('controls-word');
const controlsPpt = $<HTMLDivElement>('controls-ppt');
const paletteTabs = $<HTMLElement>('palette-tabs');
const paletteGrid = $<HTMLElement>('palette-grid');
const mathfieldHost = $<HTMLDivElement>('mathfield-host');
const latexInput = $<HTMLTextAreaElement>('latex-input');
const statusMsg = $<HTMLSpanElement>('status-msg');
const wordModeSel = $<HTMLSelectElement>('word-mode');
const wordChapterChk = $<HTMLInputElement>('word-chapter');
const wordFontSel = $<HTMLSelectElement>('word-font');
const wordSizeInput = $<HTMLInputElement>('word-size');
const pptFormatSel = $<HTMLSelectElement>('ppt-format');
const pptFontSel = $<HTMLSelectElement>('ppt-font');
const pptSizeInput = $<HTMLInputElement>('ppt-size');
const pptColorInput = $<HTMLInputElement>('ppt-color');
const standalonePreview = $<HTMLDetailsElement>('standalone-preview');
const svgPreview = $<HTMLDivElement>('svg-preview');
const ommlPreview = $<HTMLPreElement>('omml-preview');
const crossrefSearch = $<HTMLInputElement>('crossref-search');
const crossrefList = $<HTMLDivElement>('crossref-list');
const fmtFontSel = $<HTMLSelectElement>('fmt-font');
const fmtSizeInput = $<HTMLInputElement>('fmt-size');
const fmtColorRow = $<HTMLLabelElement>('fmt-color-row');
const fmtColorInput = $<HTMLInputElement>('fmt-color');
const fmtScopeSel = $<HTMLSelectElement>('fmt-scope');

const mf = new MathfieldElement();
mf.mathVirtualKeyboardPolicy = 'manual';
mf.smartMode = false;
mf.smartFence = true;
mf.smartSuperscript = true;
mathfieldHost.appendChild(mf);

let syncLock = false;

function updateModeIndicator(): void {
  const s = getStrings(state.lang);
  modeIndicator.textContent =
    state.dialog === 'crossref'
      ? s.subtitleCrossRef
      : state.dialog === 'format'
        ? s.subtitleFormat
        : s.subtitleEquation;
}

function refreshFormatScopes(): void {
  const s = getStrings(state.lang);
  const optA = $<HTMLOptionElement>('opt-scope-doc');
  const optB = $<HTMLOptionElement>('opt-scope-sel');
  if (state.host === 'powerpoint') {
    optA.value = 'presentation';
    optA.textContent = s.scopePresentation;
    optB.value = 'slide';
    optB.textContent = s.scopeSlide;
    fmtColorRow.classList.remove('hidden');
    $('hint-fmt').textContent = s.hintFormatPpt;
  } else {
    optA.value = 'document';
    optA.textContent = s.scopeDocument;
    optB.value = 'selection';
    optB.textContent = s.scopeSelection;
    fmtColorRow.classList.add('hidden');
    $('hint-fmt').textContent = s.hintFormat;
  }
}

function applyLanguage(lang: UiLang): void {
  state.lang = lang;
  const s = getStrings(lang);
  document.documentElement.lang = lang === 'zh' ? 'zh-CN' : 'en';
  document.title = s.pageTitle;
  langBtn.textContent = s.langToggleLabel;

  $('lbl-visual-editor').textContent = s.visualEditor;
  $('lbl-latex-source').textContent = s.latexSource;
  latexInput.placeholder = s.latexPlaceholder;

  $('lbl-word-mode').textContent = s.mode;
  $('opt-inline').textContent = s.modeInline;
  $('opt-display').textContent = s.modeDisplay;
  $('opt-right-num').textContent = s.modeRightNum;
  $('opt-left-num').textContent = s.modeLeftNum;
  $('lbl-word-chapter').textContent = s.chapterPrefix;
  $('lbl-word-font').textContent = s.font;
  $('lbl-word-size').textContent = s.sizePt;

  $('lbl-ppt-format').textContent = s.format;
  $('opt-omml').textContent = s.formatOmml;
  $('opt-svg').textContent = s.formatSvg;
  $('opt-png').textContent = s.formatPng;
  $('lbl-ppt-font').textContent = s.font;
  $('lbl-ppt-size').textContent = s.sizePt;
  $('lbl-ppt-color').textContent = s.color;
  $('sw-black').title = s.colorBlack;
  $('sw-white').title = s.colorWhite;
  $('sw-blue').title = s.colorBlue;
  $('sw-red').title = s.colorRed;
  pptColorInput.title = s.colorCustom;

  $('lbl-standalone-preview').textContent = s.standalonePreview;
  $('hint-eq').textContent = s.hintEquation;
  $('hint-ref').textContent = s.hintCrossRef;

  $('btn-cancel').textContent = s.cancel;
  $('btn-insert').textContent = s.insertEquation;
  $('btn-crossref-cancel').textContent = s.cancel;
  $('btn-crossref-insert').textContent = s.insertRef;
  $('btn-fmt-cancel').textContent = s.cancel;
  $('btn-fmt-apply').textContent = s.applyFormat;

  crossrefSearch.placeholder = s.searchPlaceholder;
  $('lbl-fmt-font').textContent = s.fontFamily;
  $('lbl-fmt-size').textContent = s.fontSizePt;
  $('lbl-fmt-color').textContent = s.color;
  $('lbl-fmt-scope').textContent = s.scope;
  refreshFormatScopes();

  updateModeIndicator();
  renderPalette();
  if (state.dialog === 'crossref') renderCrossRefList();
}

function updateStandalonePreview(latex: string): void {
  if (isWebView2()) return;
  try {
    const mode = wordModeSel.value as EquationInsertMode;
    const { omml } = latexToWordOoxml({ latex, mode });
    ommlPreview.textContent = omml;
    const { svg } = latexToSvg(latex, {
      color: pptColorInput.value || '#000000',
      fontSizePt: Number(pptSizeInput.value) || 24,
      display: mode !== 'inline',
    });
    svgPreview.innerHTML = svg;
    statusMsg.textContent = '';
  } catch (err) {
    statusMsg.textContent = err instanceof Error ? err.message : String(err);
  }
}

mf.addEventListener('input', () => {
  if (syncLock) return;
  syncLock = true;
  latexInput.value = mf.value;
  syncLock = false;
  statusMsg.textContent = '';
  updateStandalonePreview(mf.value);
});

latexInput.addEventListener('input', () => {
  if (syncLock) return;
  syncLock = true;
  try {
    mf.setValue(latexInput.value, { silenceNotifications: true });
    statusMsg.textContent = '';
  } catch {
    statusMsg.textContent = getStrings(state.lang).errInvalidLatex;
  }
  syncLock = false;
  updateStandalonePreview(latexInput.value);
});

function renderPalette(): void {
  const s = getStrings(state.lang);
  paletteTabs.innerHTML = '';
  for (const tab of PALETTE_TABS) {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = `palette-tab${tab.id === state.activeTab ? ' active' : ''}`;
    btn.textContent = s.paletteTabs[tab.id] ?? tab.label;
    btn.addEventListener('click', () => {
      state.activeTab = tab.id;
      renderPalette();
    });
    paletteTabs.appendChild(btn);
  }

  paletteGrid.innerHTML = '';
  const active = PALETTE_TABS.find((t) => t.id === state.activeTab) ?? PALETTE_TABS[0];
  for (const item of active.items) {
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'palette-btn';
    btn.textContent = item.label;
    const tip = state.lang === 'zh' ? item.titleZh : item.title;
    btn.title = `${tip}: ${item.latex}`;
    btn.addEventListener('click', () => {
      mf.focus();
      mf.insert(item.latex, { insertionMode: 'insertAfter', selectionMode: 'placeholder' });
      latexInput.value = mf.value;
      updateStandalonePreview(mf.value);
    });
    paletteGrid.appendChild(btn);
  }
}

function renderCrossRefList(): void {
  const s = getStrings(state.lang);
  const q = crossrefSearch.value.trim().toLowerCase();
  const filtered = state.bookmarks.filter(
    (b) => b.name.toLowerCase().includes(q) || b.text.toLowerCase().includes(q),
  );
  crossrefList.innerHTML = '';
  if (filtered.length === 0) {
    const empty = document.createElement('div');
    empty.className = 'crossref-item';
    empty.textContent = s.noBookmarks;
    crossrefList.appendChild(empty);
    return;
  }
  for (const bm of filtered) {
    const row = document.createElement('div');
    row.className = `crossref-item${state.selectedBookmark?.name === bm.name ? ' selected' : ''}`;
    row.innerHTML = `<span>${bm.text || '(?)'}</span><span class="crossref-bm">${bm.name}</span>`;
    row.addEventListener('click', () => {
      state.selectedBookmark = bm;
      renderCrossRefList();
    });
    row.addEventListener('dblclick', () => {
      state.selectedBookmark = bm;
      void submitCrossRef();
    });
    crossrefList.appendChild(row);
  }
}

function showView(dialog: 'equation' | 'crossref' | 'format'): void {
  state.dialog = dialog;
  viewEquation.classList.toggle('hidden', dialog !== 'equation');
  viewCrossRef.classList.toggle('hidden', dialog !== 'crossref');
  viewFormat.classList.toggle('hidden', dialog !== 'format');
  updateModeIndicator();
}

function applyOpenMessage(msg: HostOpenMessage): void {
  if (msg.lang === 'zh' || msg.lang === 'en') {
    applyLanguage(msg.lang);
  }
  state.host = msg.host === 'powerpoint' ? 'powerpoint' : 'word';
  hostBadge.textContent = state.host === 'powerpoint' ? 'PowerPoint' : 'Word';
  controlsWord.classList.toggle('hidden', state.host !== 'word');
  controlsPpt.classList.toggle('hidden', state.host !== 'powerpoint');
  state.pptDisplay = msg.display !== undefined ? Boolean(msg.display) : true;
  state.bookmarkId = msg.bookmarkId;
  refreshFormatScopes();

  showView(msg.dialog);

  if (msg.dialog === 'equation') {
    const initialLatex = msg.latex ?? '';
    syncLock = true;
    latexInput.value = initialLatex;
    mf.setValue(initialLatex, { silenceNotifications: true });
    syncLock = false;
    statusMsg.textContent = '';
    if (msg.mode) wordModeSel.value = msg.mode;
    if (msg.chapterPrefix !== undefined) wordChapterChk.checked = msg.chapterPrefix;
    if (msg.fontFamily) {
      wordFontSel.value = msg.fontFamily;
      pptFontSel.value = msg.fontFamily;
    }
    if (msg.fontSizePt) wordSizeInput.value = String(msg.fontSizePt);
    if (msg.format) pptFormatSel.value = msg.format;
    if (msg.color) pptColorInput.value = msg.color;
    if (msg.fontSizePt && state.host === 'powerpoint') pptSizeInput.value = String(msg.fontSizePt);
    setTimeout(() => mf.focus(), 40);
  } else if (msg.dialog === 'crossref') {
    state.bookmarks = msg.bookmarks ?? [];
    state.selectedBookmark = state.bookmarks[0];
    crossrefSearch.value = '';
    renderCrossRefList();
    setTimeout(() => crossrefSearch.focus(), 40);
  } else if (msg.dialog === 'format') {
    if (msg.fontFamily) fmtFontSel.value = msg.fontFamily;
    if (msg.fontSizePt) fmtSizeInput.value = String(msg.fontSizePt);
    if (msg.color) fmtColorInput.value = msg.color;
    if (msg.scope) fmtScopeSel.value = msg.scope;
  }
}

async function submitEquation(): Promise<void> {
  const latex = (latexInput.value || mf.value).trim();
  if (!latex) {
    statusMsg.textContent = getStrings(state.lang).errEmptyLatex;
    return;
  }
  try {
    if (state.host === 'word') {
      const mode = wordModeSel.value as EquationInsertMode;
      const fontFamily = wordFontSel.value;
      const fontSizePt = Number(wordSizeInput.value) || 11;
      const chapterPrefix = wordChapterChk.checked;
      const { omml, ooxml } = latexToWordOoxml({
        latex,
        mode,
        chapterPrefix,
        bookmarkId: state.bookmarkId,
        fontFamily,
        fontSizePt,
      });
      postToHost({
        type: 'submit',
        dialog: 'equation',
        host: 'word',
        latex,
        mode,
        chapterPrefix,
        fontFamily,
        fontSizePt,
        omml,
        ooxml,
      });
    } else {
      const format =
        pptFormatSel.value === 'png'
          ? 'png'
          : pptFormatSel.value === 'svg'
            ? 'svg'
            : 'omml';
      const fontFamily = pptFontSel.value || 'Cambria Math';
      const color = pptColorInput.value || '#000000';
      const fontSizePt = Number(pptSizeInput.value) || 28;
      if (format === 'omml') {
        const pkg = buildPptxEquationPackage({
          latex,
          display: state.pptDisplay,
          fontFamily,
          fontSizePt,
          color,
        });
        postToHost({
          type: 'submit',
          dialog: 'equation',
          host: 'powerpoint',
          format: 'omml',
          display: state.pptDisplay,
          latex,
          fontFamily,
          fontSizePt,
          color,
          pptxBase64: pkg.pptxBase64,
        });
      } else {
        const { svg, widthPt, heightPt } = latexToSvg(latex, { color, fontSizePt, display: true });
        if (format === 'png') {
          const png = await svgToPngBase64(svg, widthPt, heightPt, 600);
          postToHost({
            type: 'submit',
            dialog: 'equation',
            host: 'powerpoint',
            format: 'png',
            latex,
            fontFamily,
            color,
            fontSizePt,
            pngBase64: png.pngBase64,
            widthPt,
            heightPt,
          });
        } else {
          postToHost({
            type: 'submit',
            dialog: 'equation',
            host: 'powerpoint',
            format: 'svg',
            latex,
            fontFamily,
            color,
            fontSizePt,
            svg,
            widthPt,
            heightPt,
          });
        }
      }
    }
    statusMsg.textContent = '';
  } catch (err) {
    statusMsg.textContent = err instanceof Error ? err.message : String(err);
  }
}

async function submitCrossRef(): Promise<void> {
  if (!state.selectedBookmark) return;
  const ooxml = buildCrossRefOoxml(state.selectedBookmark.name, state.selectedBookmark.text || '(1)');
  postToHost({
    type: 'submit',
    dialog: 'crossref',
    bookmarkName: state.selectedBookmark.name,
    displayText: state.selectedBookmark.text || '(1)',
    ooxml,
  });
}

function submitFormat(): void {
  postToHost({
    type: 'submit',
    dialog: 'format',
    fontFamily: fmtFontSel.value,
    fontSizePt: Number(fmtSizeInput.value) || 11,
    color: fmtColorInput.value || '#000000',
    scope: fmtScopeSel.value,
  });
}

function cancelDialog(): void {
  postToHost({ type: 'cancel', dialog: state.dialog });
}

// Wire buttons
langBtn.addEventListener('click', () => {
  applyLanguage(state.lang === 'zh' ? 'en' : 'zh');
});
$('btn-insert').addEventListener('click', () => void submitEquation());
$('btn-cancel').addEventListener('click', cancelDialog);
$('btn-crossref-insert').addEventListener('click', () => void submitCrossRef());
$('btn-crossref-cancel').addEventListener('click', cancelDialog);
$('btn-fmt-apply').addEventListener('click', submitFormat);
$('btn-fmt-cancel').addEventListener('click', cancelDialog);
crossrefSearch.addEventListener('input', renderCrossRefList);

document.querySelectorAll<HTMLButtonElement>('.swatch').forEach((btn) => {
  btn.addEventListener('click', () => {
    const color = btn.dataset.color ?? '#000000';
    pptColorInput.value = color;
    updateStandalonePreview(latexInput.value);
  });
});

document.addEventListener('keydown', (e) => {
  if (e.key === 'Escape') {
    e.preventDefault();
    cancelDialog();
  } else if (e.key === 'Enter' && (e.ctrlKey || e.metaKey)) {
    e.preventDefault();
    if (state.dialog === 'equation') void submitEquation();
    else if (state.dialog === 'crossref') void submitCrossRef();
    else if (state.dialog === 'format') submitFormat();
  }
});

applyLanguage(state.lang);
initHostBridge(applyOpenMessage);

if (!isWebView2()) {
  standalonePreview.classList.remove('hidden');
  const demo = 'E = \\int_{0}^{\\infty} e^{-x^2}\\,dx = \\frac{\\sqrt{\\pi}}{2}';
  latexInput.value = demo;
  mf.setValue(demo, { silenceNotifications: true });
  updateStandalonePreview(demo);
}
