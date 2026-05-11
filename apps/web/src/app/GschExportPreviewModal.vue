<script setup lang="ts">
import { CopyOutlined, DownloadOutlined } from '@ant-design/icons-vue';
import type { AppWorkbenchViewModel } from './useAppWorkbench.js';

defineProps<{
  readonly workbench: AppWorkbenchViewModel;
}>();
</script>

<template>
  <a-modal
    v-model:open="workbench.isGschExportPreviewOpen"
    title="GSch 文本导出预览"
    wrap-class-name="gsch-text-modal"
    :width="720"
  >
    <div v-if="workbench.gschExportPreview" class="gsch-export-preview">
      <p class="gsch-preview-metadata">
        {{ workbench.gschExportPreview.filename }} · {{ workbench.gschExportPreview.mimeType }} · {{ workbench.gschExportPreview.sizeBytes }} bytes
      </p>
      <label class="gsch-text-field">
        <span>GSch 符号库导出文本</span>
        <textarea
          class="gsch-text-textarea"
          readonly
          :value="workbench.gschExportPreview?.content ?? ''"
        />
      </label>
    </div>
    <div v-else class="gsch-preview-empty">
      <h2>暂无 GSch 文本</h2>
      <p>请先生成 GSch 文本预览，或导入支持的符号库后再复制/下载。</p>
    </div>
    <template #footer>
      <div class="gsch-text-actions">
        <a-button type="primary" @click="workbench.copyGschExportText">
          <template #icon>
            <CopyOutlined />
          </template>
          复制文本
        </a-button>
        <a-button @click="workbench.downloadGschExportPreview">
          <template #icon>
            <DownloadOutlined />
          </template>
          下载 GSch
        </a-button>
        <a-button @click="workbench.isGschExportPreviewOpen = false">关闭</a-button>
      </div>
    </template>
  </a-modal>
</template>
