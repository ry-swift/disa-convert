import { getParserProvider } from './parser-provider.js';
import type {
  KicadExportRequestDto,
  KicadExportResultDto,
  KicadImportRequestDto,
  KicadImportResultDto,
  KicadValidateRequestDto,
  KicadValidateResultDto
} from '../kicad/index.js';

export type KicadWorkerTask =
  | {
      readonly kind: 'import';
      readonly request: KicadImportRequestDto;
    }
  | {
      readonly kind: 'export';
      readonly request: KicadExportRequestDto;
    }
  | {
      readonly kind: 'validate';
      readonly request: KicadValidateRequestDto;
    };

export type KicadWorkerResult =
  | KicadImportResultDto
  | KicadExportResultDto
  | KicadValidateResultDto;

export function runKicadWorkerTask(task: KicadWorkerTask): KicadWorkerResult {
  const provider = getParserProvider(task.request.providerId);
  switch (task.kind) {
    case 'import':
      return provider.parse(task.request);
    case 'export':
      return provider.serialize(task.request);
    case 'validate':
      return provider.validate(task.request);
  }
}

