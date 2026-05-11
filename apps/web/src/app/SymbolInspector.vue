<script setup lang="ts">
import type { AppWorkbenchViewModel } from './useAppWorkbench.js';

defineProps<{
  readonly workbench: AppWorkbenchViewModel;
}>();
</script>

<template>
  <aside class="inspector">
    <div class="panel-title">符号数据</div>
    <dl class="metric-grid">
      <dt>单元</dt>
      <dd>{{ workbench.unitCount }}</dd>
      <dt>引脚</dt>
      <dd>{{ workbench.pinCount }}</dd>
      <dt>图元</dt>
      <dd>{{ workbench.graphicCount }}</dd>
      <dt>属性</dt>
      <dd>{{ workbench.symbol?.properties.length ?? 0 }}</dd>
    </dl>

    <div class="panel-title">可见属性</div>
    <ul class="property-list">
      <li v-for="property in workbench.visibleProperties" :key="property.id">
        <span>{{ workbench.displayPropertyKey(property.key) }}</span>
        <strong>{{ property.value }}</strong>
      </li>
    </ul>

    <div class="panel-title">当前选择</div>
    <p class="selected-element">{{ workbench.selectedElement?.id ?? '未选中元素' }}</p>

    <div class="panel-title">符号配置</div>
    <form v-if="workbench.selectedProperty" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>属性键</span>
        <input type="text" :value="workbench.displayPropertyKey(workbench.selectedProperty.key)" disabled>
      </label>
      <label class="editor-field">
        <span>属性值</span>
        <input type="text" :value="workbench.selectedProperty.value" @input="workbench.updateSelectedValue">
      </label>
    </form>

    <form v-else-if="workbench.selectedTextGraphic" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>文本</span>
        <input type="text" :value="workbench.selectedTextGraphic.ast.value" @input="workbench.updateSelectedValue">
      </label>
    </form>

    <form v-else-if="workbench.selectedGraphic" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>图元类型</span>
        <input type="text" :value="workbench.displayGraphicKind(workbench.selectedGraphic.kind)" disabled>
      </label>
      <label class="editor-field">
        <span>线宽 mm</span>
        <input
          type="number"
          min="0"
          step="0.01"
          :value="workbench.selectedGraphic.ast.stroke?.width ?? 0"
          @input="workbench.updateGraphicStrokeWidth"
        >
      </label>
    </form>

    <form v-else-if="workbench.selectedPin" class="element-editor" @submit.prevent>
      <label class="editor-field">
        <span>名称</span>
        <input type="text" :value="workbench.selectedPin.name ?? ''" @input="workbench.updatePinName">
      </label>
      <label class="editor-field">
        <span>编号</span>
        <input type="text" :value="workbench.selectedPin.number ?? ''" @input="workbench.updatePinNumber">
      </label>
      <label class="editor-field">
        <span>电气类型</span>
        <select :value="workbench.selectedPin.electricalType" @change="workbench.updatePinElectricalType">
          <option v-for="type in workbench.PIN_ELECTRICAL_TYPES" :key="type.value" :value="type.value">
            {{ type.label }}
          </option>
        </select>
      </label>
      <label class="editor-field">
        <span>图形样式</span>
        <select :value="workbench.selectedPin.graphicStyle" @change="workbench.updatePinGraphicStyle">
          <option v-for="style in workbench.PIN_GRAPHIC_STYLES" :key="style.value" :value="style.value">
            {{ style.label }}
          </option>
        </select>
      </label>
      <label class="editor-field">
        <span>长度 mm</span>
        <input type="number" min="0" step="0.01" :value="workbench.selectedPin.length ?? 0" @input="workbench.updatePinLength">
      </label>
      <label class="editor-check">
        <input type="checkbox" :checked="workbench.selectedPin.hidden === true" @change="workbench.updatePinHidden">
        <span>隐藏引脚</span>
      </label>
    </form>

    <p v-else class="editor-empty">未选择可编辑元素</p>

    <div class="panel-title">架构</div>
    <p class="note">
      Vue 3 管理工作台界面，PixiJS 只消费 Symbol IR 进行画布投影。解析、语义和导出仍以 TypeScript IR 为唯一真相。
    </p>
  </aside>
</template>
