<script setup lang="ts">
import type { AppWorkbenchViewModel } from './useAppWorkbench.js';

defineProps<{
  readonly workbench: AppWorkbenchViewModel;
}>();
</script>

<template>
  <a-modal
    v-model:open="workbench.isTextImportOpen"
    title="粘贴 GSch 符号库文本"
    wrap-class-name="gsch-text-modal"
    :width="720"
    @cancel="workbench.closeTextImportDialog"
  >
    <form class="gsch-text-form" @submit.prevent="workbench.submitTextImport">
      <label class="gsch-text-field">
        <span>来源文件名</span>
        <input
          v-model="workbench.textImportFilename"
          class="gsch-text-input"
          type="text"
          placeholder="例如 4xxx 或 74xGxx"
        >
      </label>
      <label class="gsch-text-field">
        <span>GSch 文本</span>
        <textarea
          v-model="workbench.textImportContent"
          class="gsch-text-textarea"
          placeholder="粘贴以 (gsch_symbol_lib ...) 开头的符号库文本"
        />
      </label>
    </form>
    <template #footer>
      <div class="gsch-text-actions">
        <a-button
          type="primary"
          :disabled="workbench.textImportContent.trim().length === 0"
          @click="workbench.submitTextImport"
        >
          导入文本
        </a-button>
        <a-button @click="workbench.closeTextImportDialog">关闭</a-button>
      </div>
    </template>
  </a-modal>
</template>
