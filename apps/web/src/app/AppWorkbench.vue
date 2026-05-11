<script setup lang="ts">
import { reactive } from 'vue';
import CanvasWorkspace from './CanvasWorkspace.vue';
import GschExportPreviewModal from './GschExportPreviewModal.vue';
import SchematicInspector from './SchematicInspector.vue';
import SymbolInspector from './SymbolInspector.vue';
import TextImportModal from './TextImportModal.vue';
import WorkbenchTopbar from './WorkbenchTopbar.vue';
import { useAppWorkbench, type AppWorkbenchViewModel } from './useAppWorkbench.js';

const workbench = reactive(useAppWorkbench()) as AppWorkbenchViewModel;
</script>

<template>
  <main class="app-shell">
    <section class="workspace">
      <WorkbenchTopbar :workbench="workbench" />
      <CanvasWorkspace :workbench="workbench" />
    </section>

    <SymbolInspector
      v-if="workbench.renderedWorkbenchMode === 'symbol'"
      :workbench="workbench"
    />
    <SchematicInspector
      v-else
      :workbench="workbench"
    />
  </main>

  <TextImportModal :workbench="workbench" />
  <GschExportPreviewModal :workbench="workbench" />
</template>
