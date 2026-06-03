---
status: complete
completed_at: 2026-06-03
---

# Footprint Export 支持总结

## 已完成

- 新增独立 footprint 域，支持 `kicad-footprint`、`disa-json-dfoo`、`disa-xml-dfoo` 输入识别与命令分流。
- 新增 `footprint-ir-json`、KiCad `.kicad_mod`、DFOO JSON/XML 导出，symbol/schematic 到 footprint 的请求保持 blocking，不写输出文件。
- 新增 BUSPCI DFOO JSON/XML fixture 回归，覆盖 1 个 footprint、120 个 pad、7 条线、3 个属性、2 个 pad stack 的解析和互转。
- 更新 PC integration contract、PC 使用指南、release regression matrix、C++ release gate 和 Windows smoke 文档。

## 验证

- `cmake --preset cpp-default`（在 `cpp/` 目录）通过。
- `cmake --build build` 通过。
- `ctest --test-dir build --output-on-failure` 通过，48/48。
- KiCad CLI 10.0.1 oracle 通过：将生成的 `/private/tmp/kicad-footprint-oracle/BUSPCI.pretty/BUSPCI.kicad_mod` 用 `kicad-cli fp export svg --footprint BUSPCI` 导出为非空 SVG。

## 注意

- 第一版按 BUSPCI DFOO 子集实现，不支持 `.kicad_pcb` 提取 footprint，也不支持 `.pretty` 目录批量输入。
- 超出子集的已引用层、几何或缺失引用会返回 blocking diagnostics，避免静默降级。
