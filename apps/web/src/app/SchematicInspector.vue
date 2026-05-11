<script setup lang="ts">
import type { AppWorkbenchViewModel } from './useAppWorkbench.js';

defineProps<{
  readonly workbench: AppWorkbenchViewModel;
}>();
</script>

<template>
  <aside class="inspector">
    <div class="panel-title">原理图数据</div>
    <dl class="metric-grid">
      <dt>器件</dt>
      <dd>{{ workbench.schematicSymbolCount }}</dd>
      <dt>导线</dt>
      <dd>{{ workbench.schematicWireCount }}</dd>
      <dt>结点</dt>
      <dd>{{ workbench.schematicJunctionCount }}</dd>
      <dt>库符号</dt>
      <dd>{{ workbench.schematicIR.libSymbols.length }}</dd>
    </dl>

    <div class="panel-title">当前选择</div>
    <p class="selected-element">{{ workbench.selectedSchematicElement?.id ?? '未选中元素' }}</p>
    <p v-if="workbench.schematicEditDiagnostics" class="diagnostic-panel">{{ workbench.schematicEditDiagnostics }}</p>
    <p v-else-if="workbench.unsupportedSchematicSelection" class="diagnostic-panel">{{ workbench.unsupportedSchematicSelection }}</p>
    <dl v-if="workbench.selectedSchematicElement" class="selection-grid">
      <dt>类型</dt>
      <dd>{{ workbench.selectedSchematicElement.kind }}</dd>
      <dt>投影</dt>
      <dd>{{ workbench.renderProjectionLabel }}</dd>
    </dl>

    <div class="panel-title">原理图编辑</div>
    <form v-if="workbench.selectedSchematicSymbol" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>库符号</span>
        <input type="text" :value="workbench.selectedSchematicSymbol.libId" disabled>
      </label>
      <div class="endpoint-grid">
        <label class="editor-field">
          <span>X mm</span>
          <input
            type="number"
            step="0.01"
            :value="workbench.selectedSchematicSymbol.at?.x ?? 0"
            @input="workbench.updateSchematicSymbolCoordinate('x', $event)"
          >
        </label>
        <label class="editor-field">
          <span>Y mm</span>
          <input
            type="number"
            step="0.01"
            :value="workbench.selectedSchematicSymbol.at?.y ?? 0"
            @input="workbench.updateSchematicSymbolCoordinate('y', $event)"
          >
        </label>
      </div>
      <label
        v-for="property in workbench.selectedSchematicProperties"
        :key="property.id"
        class="editor-field"
      >
        <span>{{ workbench.displayPropertyKey(property.key) }}{{ property.hidden ? '（隐藏）' : '' }}</span>
        <input
          type="text"
          :value="property.value"
          @input="workbench.updateSchematicPropertyValue(property.id, $event)"
        >
      </label>
    </form>

    <form v-else-if="workbench.selectedSchematicPolyline" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>线段类型</span>
        <input type="text" :value="workbench.selectedSchematicPolyline.kind" disabled>
      </label>
      <div
        v-for="endpoint in workbench.selectedSchematicPolylineEndpoints"
        :key="endpoint.index"
        class="endpoint-editor"
      >
        <span class="endpoint-title">{{ endpoint.label }} #{{ endpoint.index }}</span>
        <div class="endpoint-grid">
          <label class="editor-field">
            <span>X mm</span>
            <input
              type="number"
              step="0.01"
              :value="endpoint.point.x"
              @input="workbench.updateSchematicPolylinePoint(workbench.selectedSchematicPolyline.kind, workbench.selectedSchematicPolyline.item.id, endpoint.index, endpoint.point, 'x', $event)"
            >
          </label>
          <label class="editor-field">
            <span>Y mm</span>
            <input
              type="number"
              step="0.01"
              :value="endpoint.point.y"
              @input="workbench.updateSchematicPolylinePoint(workbench.selectedSchematicPolyline.kind, workbench.selectedSchematicPolyline.item.id, endpoint.index, endpoint.point, 'y', $event)"
            >
          </label>
        </div>
      </div>
    </form>

    <form v-else-if="workbench.selectedSchematicLabel" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>标签文本</span>
        <input type="text" :value="workbench.selectedSchematicLabel.item.text" @input="workbench.updateSelectedSchematicLabelValue">
      </label>
      <div class="endpoint-grid">
        <label class="editor-field">
          <span>X mm</span>
          <input
            type="number"
            step="0.01"
            :value="workbench.selectedSchematicLabel.item.at?.x ?? 0"
            @input="workbench.updateSelectedSchematicLabelCoordinate('x', $event)"
          >
        </label>
        <label class="editor-field">
          <span>Y mm</span>
          <input
            type="number"
            step="0.01"
            :value="workbench.selectedSchematicLabel.item.at?.y ?? 0"
            @input="workbench.updateSelectedSchematicLabelCoordinate('y', $event)"
          >
        </label>
      </div>
    </form>

    <form v-else-if="workbench.selectedSchematicPointNode" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>节点类型</span>
        <input type="text" :value="workbench.selectedSchematicPointNode.kind" disabled>
      </label>
      <div class="endpoint-grid">
        <label class="editor-field">
          <span>X mm</span>
          <input
            type="number"
            step="0.01"
            :value="workbench.selectedSchematicPointNode.item.at?.x ?? 0"
            @input="workbench.updateSelectedSchematicPointNodeCoordinate('x', $event)"
          >
        </label>
        <label class="editor-field">
          <span>Y mm</span>
          <input
            type="number"
            step="0.01"
            :value="workbench.selectedSchematicPointNode.item.at?.y ?? 0"
            @input="workbench.updateSelectedSchematicPointNodeCoordinate('y', $event)"
          >
        </label>
      </div>
    </form>

    <p v-else class="editor-empty">选择符号实例、wire、bus、label、junction 或 no_connect 后可编辑。</p>

    <div class="panel-title">渲染范围</div>
    <dl class="selection-grid">
      <dt>总线</dt>
      <dd>{{ workbench.schematicIR.buses.length }}</dd>
      <dt>网络标签</dt>
      <dd>{{ workbench.schematicIR.labels.length + workbench.schematicIR.globalLabels.length + workbench.schematicIR.hierarchicalLabels.length }}</dd>
      <dt>层级图纸</dt>
      <dd>{{ workbench.schematicIR.sheets.length }}</dd>
      <dt>未连接标记</dt>
      <dd>{{ workbench.schematicIR.noConnects.length }}</dd>
    </dl>

    <div class="panel-title">架构</div>
    <p class="note">
      原理图预览只消费 Schematic IR。PixiJS 和 SVG 共用布局坐标，选择态仅记录稳定元素 id，不反向修改 KiCad 数据。
    </p>
  </aside>
</template>
