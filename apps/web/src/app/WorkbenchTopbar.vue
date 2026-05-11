<script setup lang="ts">
import {
  DownloadOutlined,
  DownOutlined,
  FileTextOutlined,
  UploadOutlined
} from '@ant-design/icons-vue';
import type { ComponentPublicInstance } from 'vue';
import type { AppWorkbenchViewModel } from './useAppWorkbench.js';

const { workbench } = defineProps<{
  readonly workbench: AppWorkbenchViewModel;
}>();

function setSymbolImportInput(el: Element | ComponentPublicInstance | null): void {
  workbench.symbolImportInput = el instanceof HTMLInputElement ? el : undefined;
}
</script>

<template>
  <header class="topbar">
    <div class="brand-block">
      <span class="eyebrow">KiCad Symbol Web Renderer</span>
      <h1>{{ workbench.workbenchMode === 'symbol' ? (workbench.symbol?.name ?? '未知符号') : workbench.SCHEMATIC_FILE_NAME }}</h1>
    </div>

    <div class="topbar-controls">
      <div class="command-bar" role="toolbar" aria-label="工作台操作">
        <div class="mode-cluster" aria-label="工作台与视图模式">
          <a-tooltip title="切换符号库与原理图工作台">
            <a-segmented
              v-model:value="workbench.activeWorkbenchMode"
              class="toolbar-segmented workbench-segmented"
              :options="workbench.workbenchModeOptions"
              size="small"
              @pointerdown.capture="workbench.handleWorkbenchSegmentPointerDown"
              @click.capture="workbench.handleWorkbenchSegmentClick"
            />
          </a-tooltip>

          <div class="view-mode-control" aria-label="当前工作台视图">
            <span class="view-mode-prefix">视图</span>
            <a-tooltip title="切换当前工作台的画布和 SVG 投影">
              <a-segmented
                v-if="workbench.workbenchMode === 'symbol'"
                v-model:value="workbench.activeSymbolCanvasMode"
                class="toolbar-segmented view-segmented"
                :options="workbench.symbolViewModeOptions"
                size="small"
                @pointerdown.capture="workbench.handleSymbolViewSegmentPointerDown"
                @click.capture="workbench.handleSymbolViewSegmentClick"
              />
              <a-segmented
                v-else
                v-model:value="workbench.activeSchematicRenderMode"
                class="toolbar-segmented view-segmented"
                :options="workbench.schematicViewModeOptions"
                size="small"
                @pointerdown.capture="workbench.handleSchematicViewSegmentPointerDown"
                @click.capture="workbench.handleSchematicViewSegmentClick"
              />
            </a-tooltip>
          </div>
        </div>

        <span class="toolbar-divider" aria-hidden="true" />

        <a-button
          v-if="workbench.workbenchMode === 'symbol'"
          class="import-button"
          size="small"
          @click="workbench.openSymbolImportDialog"
        >
          <template #icon>
            <UploadOutlined />
          </template>
          导入
        </a-button>
        <input
          :ref="setSymbolImportInput"
          type="file"
          :accept="workbench.SYMBOL_IMPORT_ACCEPT"
          style="display: none"
          @change="workbench.importSymbolFile"
        >
        <a-button
          v-if="workbench.workbenchMode === 'symbol'"
          class="import-button"
          size="small"
          @click="workbench.openTextImportDialog"
        >
          <template #icon>
            <FileTextOutlined />
          </template>
          导入文本
        </a-button>

        <div class="export-control" aria-label="导出当前工作台">
          <span class="export-format-label">格式</span>
          <a-select
            v-model:value="workbench.exportTarget"
            class="export-select"
            :options="workbench.exportTargetOptions"
            size="small"
            aria-label="导出格式"
          >
            <template #suffixIcon>
              <DownOutlined />
            </template>
          </a-select>
          <a-button
            type="primary"
            class="export-button"
            size="small"
            :disabled="!workbench.canExportCurrentWorkbench"
            @click="workbench.exportCurrentTarget"
          >
            <template #icon>
              <DownloadOutlined />
            </template>
            {{ workbench.exportButtonLabel }}
          </a-button>
        </div>

        <a-button
          v-if="workbench.workbenchMode === 'symbol' && workbench.exportTarget === 'symbol-gsch'"
          class="import-button"
          size="small"
          :disabled="!workbench.hasSymbolLibrary"
          @click="workbench.openGschExportPreview"
        >
          <template #icon>
            <FileTextOutlined />
          </template>
          预览 GSch 文本
        </a-button>

        <span v-if="workbench.commandStatus" class="export-status" aria-live="polite">
          <FileTextOutlined />
          {{ workbench.commandStatus }}
        </span>
      </div>
    </div>
  </header>
</template>
