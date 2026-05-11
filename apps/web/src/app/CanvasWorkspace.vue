<script setup lang="ts">
import { FileTextOutlined, ReloadOutlined, UploadOutlined } from '@ant-design/icons-vue';
import { defineAsyncComponent } from 'vue';
import type { AppWorkbenchViewModel } from './useAppWorkbench.js';

const SymbolCanvas = defineAsyncComponent(() => import('../pixi/SymbolCanvas.js').then((module) => module.SymbolCanvas));
const SchematicCanvas = defineAsyncComponent(() => import('../pixi/SchematicCanvas.js').then((module) => module.SchematicCanvas));

defineProps<{
  readonly workbench: AppWorkbenchViewModel;
}>();
</script>

<template>
  <div
    v-if="workbench.renderedWorkbenchMode === 'symbol' && !workbench.hasSymbolLibrary"
    :class="['canvas-state-panel', `canvas-state-panel--${workbench.symbolCanvasStateKind}`]"
    :aria-busy="workbench.symbolExampleStatus === 'loading'"
  >
    <div class="canvas-state-panel__content">
      <span class="canvas-state-panel__eyebrow">Symbol IR</span>
      <h2>{{ workbench.symbolCanvasStateTitle }}</h2>
      <p>{{ workbench.symbolCanvasStateMessage }}</p>
      <div
        v-if="workbench.symbolExampleStatus === 'loading'"
        class="canvas-state-panel__loading"
        role="status"
        aria-live="polite"
      >
        <span class="canvas-state-panel__spinner" aria-hidden="true" />
        <span>样例加载中</span>
      </div>
      <p v-if="workbench.symbolExampleStatus === 'failed' && workbench.symbolExampleError" class="canvas-state-panel__error">
        {{ workbench.symbolExampleError }}
      </p>
      <div v-if="workbench.symbolExampleStatus !== 'loading'" class="canvas-state-panel__actions">
        <a-button v-if="workbench.symbolExampleStatus === 'failed'" @click="workbench.retryLoadSymbolExample">
          <template #icon>
            <ReloadOutlined />
          </template>
          重试加载样例
        </a-button>
        <a-button @click="workbench.openSymbolImportDialog">
          <template #icon>
            <UploadOutlined />
          </template>
          导入
        </a-button>
        <a-button @click="workbench.openTextImportDialog">
          <template #icon>
            <FileTextOutlined />
          </template>
          导入文本
        </a-button>
      </div>
    </div>
  </div>

  <div
    v-if="workbench.canRenderSymbolSvg"
    class="svg-preview"
    aria-label="SVG KiCad symbol preview"
    v-html="workbench.svgPreviewMarkup"
  />

  <div
    v-if="workbench.renderedWorkbenchMode === 'schematic' && !workbench.hasSchematicDocument"
    :class="['canvas-state-panel', `canvas-state-panel--${workbench.schematicCanvasStateKind}`]"
    :aria-busy="workbench.schematicExampleStatus === 'loading'"
  >
    <div class="canvas-state-panel__content">
      <span class="canvas-state-panel__eyebrow">Schematic IR</span>
      <h2>{{ workbench.schematicCanvasStateTitle }}</h2>
      <p>{{ workbench.schematicCanvasStateMessage }}</p>
      <div
        v-if="workbench.schematicExampleStatus === 'loading'"
        class="canvas-state-panel__loading"
        role="status"
        aria-live="polite"
      >
        <span class="canvas-state-panel__spinner" aria-hidden="true" />
        <span>样例加载中</span>
      </div>
      <p v-if="workbench.schematicExampleStatus === 'failed' && workbench.schematicExampleError" class="canvas-state-panel__error">
        {{ workbench.schematicExampleError }}
      </p>
      <div v-if="workbench.schematicExampleStatus === 'failed'" class="canvas-state-panel__actions">
        <a-button @click="workbench.retryLoadSchematicExample">
          <template #icon>
            <ReloadOutlined />
          </template>
          重试加载样例
        </a-button>
      </div>
    </div>
  </div>

  <div
    v-if="workbench.canRenderSchematicSvg"
    class="schematic-svg-preview"
    aria-label="SVG KiCad schematic preview"
    v-html="workbench.schematicSvgPreviewMarkup"
  />

  <KeepAlive>
    <SymbolCanvas
      v-if="workbench.canRenderSymbolCanvas"
      key="symbol-pixi-workbench"
      :ir="workbench.editableIR"
      :mode="workbench.renderedCanvasMode"
      :selected-element-id="workbench.selectedElementId"
      @select-element="workbench.selectElement"
      @translate-element="workbench.translateElement"
    />

    <SchematicCanvas
      v-else-if="workbench.canRenderSchematicCanvas"
      key="schematic-pixi-workbench"
      :ir="workbench.schematicIR"
      mode="editor"
      :file-name="workbench.SCHEMATIC_FILE_NAME"
      :kicad-version="workbench.KICAD_WORKSHEET_VERSION"
      :selected-element-id="workbench.selectedSchematicElementId"
      @select-element="workbench.selectSchematicElement"
      @translate-element="workbench.translateSchematicElement"
    />
  </KeepAlive>
</template>
