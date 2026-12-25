import {
  buildCrossRefOoxml,
  buildPptxEquationPackage,
  extractLatexFromPptClipboardZip,
  latexToWordOoxml,
  latexToSvg,
  ommlToLatex,
  parseMtefToLatex,
  stripLatexDelimiters,
  svgToPngBase64,
  type EquationInsertMode,
} from './math';

export interface BookmarkEntry {
  name: string;
  text: string;
}

export interface HostOpenMessage {
  type: 'open';
  host: 'word' | 'powerpoint';
  dialog: 'equation' | 'crossref' | 'format';
  lang?: 'zh' | 'en';
  latex?: string;
  mode?: EquationInsertMode;
  chapterPrefix?: boolean;
  fontFamily?: string;
  fontSizePt?: number;
  color?: string;
  format?: 'omml' | 'svg' | 'png';
  display?: boolean;
  bookmarkId?: string;
  bookmarks?: BookmarkEntry[];
  scope?: 'selection' | 'document' | 'slide' | 'presentation';
}

export interface HostRpcMessage {
  type: 'rpc';
  id: string;
  method: string;
  params: Record<string, unknown>;
}

export type HostMessage = HostOpenMessage | HostRpcMessage;

declare global {
  interface Window {
    chrome?: {
      webview?: {
        postMessage(message: unknown): void;
        addEventListener(type: 'message', listener: (ev: { data: unknown }) => void): void;
      };
    };
  }
}

export function isWebView2(): boolean {
  return Boolean(window.chrome && window.chrome.webview);
}

export function postToHost(payload: Record<string, unknown>): void {
  if (isWebView2()) {
    window.chrome!.webview!.postMessage(payload);
  } else {
    console.info('[Equix standalone postToHost]', payload);
  }
}

async function handleRpcMethod(method: string, params: Record<string, unknown>): Promise<unknown> {
  switch (method) {
    case 'latexToOmml': {
      const raw = String(params.latex ?? '');
      const stripped = stripLatexDelimiters(raw);
      const mode = (params.mode as EquationInsertMode | undefined) ?? (stripped.display ? 'display' : 'inline');
      const { omml, ooxml } = latexToWordOoxml({
        latex: stripped.latex,
        mode,
        chapterPrefix: Boolean(params.chapterPrefix),
        bookmarkId: params.bookmarkId ? String(params.bookmarkId) : undefined,
        fontFamily: params.fontFamily ? String(params.fontFamily) : undefined,
        fontSizePt: params.fontSizePt ? Number(params.fontSizePt) : undefined,
      });
      return { omml, ooxml, latex: stripped.latex, display: mode !== 'inline' };
    }

    case 'ommlToLatex': {
      const xml = String(params.xml ?? '');
      return ommlToLatex(xml);
    }

    case 'parseMtef': {
      const b64 = String(params.base64 ?? '');
      const parsed = parseMtefToLatex(b64);
      const mode = (params.mode as EquationInsertMode | undefined) ?? 'inline';
      const fontFamily = params.fontFamily ? String(params.fontFamily) : undefined;
      const fontSizePt = params.fontSizePt ? Number(params.fontSizePt) : undefined;
      const { omml, ooxml } = latexToWordOoxml({
        latex: parsed.latex,
        mode,
        fontFamily,
        fontSizePt,
      });
      return { ...parsed, omml, ooxml };
    }

    case 'latexToPptAsset': {
      const latex = String(params.latex ?? '');
      const format = params.format === 'png' ? 'png' : 'svg';
      const color = params.color ? String(params.color) : '#000000';
      const fontSizePt = params.fontSizePt ? Number(params.fontSizePt) : 24;
      const { svg, widthPt, heightPt } = latexToSvg(latex, { color, fontSizePt, display: true });
      if (format === 'png') {
        const dpi = params.dpi ? Number(params.dpi) : 600;
        const png = await svgToPngBase64(svg, widthPt, heightPt, dpi);
        return { format: 'png', svg, ...png, widthPt, heightPt };
      }
      return { format: 'svg', svg, widthPt, heightPt };
    }

    case 'latexToPptOmml': {
      const raw = String(params.latex ?? '');
      const stripped = stripLatexDelimiters(raw);
      const display = params.display !== undefined ? Boolean(params.display) : stripped.display;
      const fontFamily = params.fontFamily ? String(params.fontFamily) : 'Cambria Math';
      const fontSizePt = params.fontSizePt ? Number(params.fontSizePt) : 28;
      const color = params.color ? String(params.color) : '#000000';
      const pkg = buildPptxEquationPackage({
        latex: stripped.latex,
        display,
        fontFamily,
        fontSizePt,
        color,
      });
      return {
        omml: pkg.omml,
        pptxBase64: pkg.pptxBase64,
        latex: stripped.latex,
        display,
      };
    }

    case 'pptZipToLatex': {
      const b64 = String(params.base64 ?? '');
      return await extractLatexFromPptClipboardZip(b64);
    }

    case 'buildCrossRef': {
      const bookmarkName = String(params.bookmarkName ?? '');
      const displayText = params.displayText ? String(params.displayText) : '(1)';
      return { ooxml: buildCrossRefOoxml(bookmarkName, displayText) };
    }

    default:
      throw new Error(`Unknown RPC method: ${method}`);
  }
}

export function initHostBridge(onOpen: (msg: HostOpenMessage) => void): void {
  if (!isWebView2()) return;

  window.chrome!.webview!.addEventListener('message', (ev) => {
    let data = ev.data;
    if (typeof data === 'string') {
      try {
        data = JSON.parse(data);
      } catch {
        return;
      }
    }
    const msg = data as HostMessage;
    if (!msg || typeof msg !== 'object') return;

    if (msg.type === 'open') {
      onOpen(msg);
      return;
    }

    if (msg.type === 'rpc') {
      void handleRpcMethod(msg.method, msg.params ?? {})
        .then((result) => {
          postToHost({ type: 'rpcResult', id: msg.id, ok: true, data: result });
        })
        .catch((err) => {
          postToHost({
            type: 'rpcResult',
            id: msg.id,
            ok: false,
            error: err instanceof Error ? err.message : String(err),
          });
        });
    }
  });

  postToHost({ type: 'ready' });
}
