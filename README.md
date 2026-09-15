# DISA Converter

面向 PC 团队交付的 C++20 XML DISA 单向转换 CLI。

## 内部 C++ 团队从这里开始

**先读 [C++ 项目图解](docs/C++项目图解.md)**：用六张图理解项目范围、模块职责、函数调用、数据转换、批处理与错误边界，再跟随真实样例阅读源码。

需要构建和运行 CLI 时，参阅 [PC 端使用指南](docs/pc端使用指南.md)。

## 支持范围

| 输入 | 输出 |
| --- | --- |
| XML DSYM (`.xml.dsym` / `.dsym`) | GSYM (`gsch-symbol-lib`) |
| XML DFOO (`.xml.dfoo` / `.dfoo`) | GFTP (`gftp-footprint`) |

`auto` 只解析以上两条前向路线；GSYM/GFTP 不能作为输入。普通 `.xml` 与 stdin 必须显式指定 `disa-xml-dsym` 或 `disa-xml-dfoo`，JSON 仍不支持。

成功退出即保证目标完整可用。未知、非法、无法安全表达的语义、单个 DFOO 中多个 Footprint 或导出失败均返回 exit 1，且不创建或覆盖输出。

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
  --output video_schlib_VCC.gsym

disa-converter convert --input BUSPCI.xml.dfoo --format gftp-footprint \
  --output BUSPCI.gftp
```

同类型 DSYM 目录合并为一个 GSYM；同类型 DFOO 目录为每个源文件生成一个 GFTP。stdout 始终输出唯一 schemaVersion 2.0 JSON document；退出码为 `0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。
