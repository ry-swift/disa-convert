# DISA Converter

面向 PC 团队交付的 C++20 XML DISA 单向转换 CLI。

## 支持范围

| 输入 | 输出 |
| --- | --- |
| XML DSYM (`.xml.dsym` / `.dsym`) | GSYM (`gsch-symbol-lib`) |
| XML DFOO (`.xml.dfoo` / `.dfoo`) | GFTP (`gftp-footprint`) |

`auto` 只解析以上两条前向路线；GSYM/GFTP 不能作为输入。普通 `.xml` 与 stdin 必须显式指定 `disa-xml-dsym` 或 `disa-xml-dfoo`，JSON 仍不支持。

未知但安全、格式正确的 XML 默认生成带 `__disa_converter_status` / `__disa_converter_warning` 的 partial 目标，stdout 报告 `PARTIAL_NATIVE_PROJECTION` 与 `nativeComplete=false`。partial 不携带源 XML；制造或发布必须加入 `--require-native`，此时命令返回 exit 1 且不写或覆盖输出。

## 构建

```bash
cd cpp
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

生成的可执行文件为 `cpp/build/disa-converter`（Windows 为 `.exe`）。

## 调用

```bash
disa-converter convert --input video_schlib_VCC.xml.dsym --format auto \
  --require-native --output video_schlib_VCC.gsym

disa-converter convert --input BUSPCI.xml.dfoo --format gftp-footprint \
  --require-native --output BUSPCI.gftp
```

同类型 DSYM 目录合并为一个 GSYM；同类型 DFOO 目录为每个源文件生成一个 GFTP。stdout 始终输出唯一 schemaVersion 1.0 JSON document；退出码为 `0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。
