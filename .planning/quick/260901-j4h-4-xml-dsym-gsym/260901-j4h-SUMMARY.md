---
quick_id: 260901-j4h
slug: 4-xml-dsym-gsym
status: complete
completed: 2026-09-01
---

# Quick Task 260901-j4h 总结：合并 4 个 XML DSYM 为单个 GSYM

## 完成结果

- 从当前源码 fresh 重建 `./cpp/build/disa-converter`，将输入目录第一层恰好 4 个 `.xml.dsym` 合并为单个 GSYM。
- 唯一输出为 `/Users/renyuxiao/Documents/KiCad/0831/敏感元器件和传感器（件）/敏感元器件和传感器（件）.gsym`，是大小为 13109 字节的非空普通文件，SHA-256 为 `d743b25f0cb59b037917bff9841d4155d36d71008e093d3303f7df963240bbc2`。
- 转换器退出码为 `0`；stdout JSON 报告 `formatId=disa-xml-dsym`、`kind=symbol-library`、`metrics.symbolCount=4`、`metrics.nativeComplete=true`、`diagnostics=[]`，且 `outputFiles` 精确指向上述目标。

## 验证结果

- 转换前后重新计算并逐项比较 4 个源 DSYM 的 SHA-256，结果一致；源文件数量仍为 4。
- 目标文件中未发现 `__disa_converter_ast_v1__`、`__disa_converter_status`、`__disa_converter_warning` 或 `partial_native_projection`。
- Fresh CTest 20/20 通过；重建后 CLI 的 XML forward smoke 通过，二进制本身也不再内嵌 AST marker。
- 已有错误产物替换前已备份到 `/tmp/disa-invalid-gsym-backup.sMNiT4/敏感元器件和传感器（件）.gsym`；4 个源 DSYM 前后 SHA-256 一致，`sys.dsym` 未修改。

## 执行说明

- 首次成功落盘时误用了 2026-08-31 构建的陈旧二进制，使产物带有 27 处已于提交 `5267da2` 删除的 AST payload 字段；这不是源 DSYM 自带属性。
- 根因通过旧二进制 RED smoke 和 fresh 二进制 GREEN smoke 对照确认；无需修改生产源码，仅重建 CLI 并替换错误产物。
