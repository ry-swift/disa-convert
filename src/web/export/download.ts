export interface WebExportPayload {
  readonly filename: string;
  readonly content: string;
  readonly mimeType: string;
  readonly sizeBytes: number;
}

/**
 * 创建通用 Web 下载 payload，并统一计算 UTF-8 字节数。
 */
export function createWebExportPayload<TPayload extends WebExportPayload>(
  payload: Omit<TPayload, 'sizeBytes'>
): TPayload {
  return {
    ...payload,
    sizeBytes: byteLength(payload.content)
  } as TPayload;
}

/**
 * 清理下载基础名，防止路径片段、控制字符和非法文件名字符进入 download 属性。
 */
export function sanitizeExportBaseName(
  input: string,
  extensionsToStrip: readonly string[],
  fallback: string
): string {
  const lastPathSegment = input.trim().split(/[\\/]/).filter(Boolean).at(-1) ?? '';
  const withoutExtension = stripKnownExtension(lastPathSegment, extensionsToStrip);
  const cleaned = withoutExtension
    .normalize('NFKC')
    .replace(/[<>:"|?*\u0000-\u001f]/g, '-')
    .replace(/\s+/g, '_')
    .replace(/_+/g, '_')
    .replace(/-+/g, '-')
    .replace(/^[._-]+|[._-]+$/g, '');

  return cleaned || fallback;
}

/**
 * 使用临时 Blob URL 触发单个下载，并在 finally 中释放浏览器资源。
 */
export function downloadPayload<TPayload extends WebExportPayload>(payload: TPayload): TPayload {
  const blob = new Blob([payload.content], { type: payload.mimeType });
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = payload.filename;
  link.rel = 'noopener';
  link.style.display = 'none';

  try {
    const parent = document.body ?? document.documentElement;
    parent.appendChild(link);
    link.click();
  } finally {
    link.remove();
    URL.revokeObjectURL(url);
  }

  return payload;
}

/**
 * 连续触发多个下载；用于 DISA 每符号独立导出场景。
 */
export function downloadPayloads<TPayload extends WebExportPayload>(
  payloads: readonly TPayload[]
): readonly TPayload[] {
  for (const payload of payloads) {
    downloadPayload(payload);
  }
  return payloads;
}

export function byteLength(content: string): number {
  return new TextEncoder().encode(content).byteLength;
}

function stripKnownExtension(input: string, extensionsToStrip: readonly string[]): string {
  const matchedExtension = extensionsToStrip.find((extension) => input.toLowerCase().endsWith(extension));
  return matchedExtension ? input.slice(0, -matchedExtension.length) : input;
}
