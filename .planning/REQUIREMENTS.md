# Requirements

## Conversion

- [x] CONV-01 JSON DSYM 转 GSYM。
- [x] CONV-02 XML DSYM 转 GSYM。
- [x] CONV-03 JSON DFOO 转 GFTP。
- [x] CONV-04 XML DFOO 转 GFTP。
- [x] CONV-05 支持显式格式与 `auto`。
- [x] CONV-06 支持单文件、stdin 和同类型目录批量。

## Contract And Safety

- [x] SAFE-01 stdout 输出唯一 schemaVersion 1.0 JSON document。
- [x] SAFE-02 使用 0/1/2/3 退出码区分成功、转换、参数和 IO 错误。
- [x] SAFE-03 输入受单文件大小、目录文件数和总字节限制。
- [x] SAFE-04 XML 拒绝危险构造，JSON/XML 引用缺失产生 blocking diagnostic。
- [x] SAFE-05 转换失败不发布 artifact；输出文件名经过 Windows 路径边界检查。
- [x] SAFE-06 GFTP 对未验证的钻孔 plating、pad shape、type 和 layer 显式阻断。

## Delivery

- [x] REL-01 CMake target 与二进制统一为 `disa-converter`。
- [x] REL-02 客户指南、stdout schema、Java 8 示例和发布脚本同步新合同。
- [ ] REL-03 六个平台真实目标机 release smoke 全部通过。
