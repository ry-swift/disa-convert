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
disa-converter convert --input standard-symbol.dsym --format auto \
  --output standard-symbol.gsym

disa-converter convert --input standard-smd.dfoo --format gftp-footprint \
  --output standard-smd.gftp
```

同类型 DSYM 目录合并为一个 GSYM；同类型 DFOO 目录为每个源文件生成一个 GFTP。stdout 始终输出唯一 schemaVersion 2.0 JSON document；退出码为 `0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。

## 2026-09-21 标准覆盖与兼容变化

依据 DISA 4001.11、4001.22、4001.23—2025 建立字段和枚举基线。支持范围、逐字段清单及复现方法见 [标准覆盖清单](docs/C++项目图解.md#9-disa-2025-标准覆盖基线)。识别字段不代表能够转换：未确认目标表达的内容明确阻断，不能通过删除源字段绕过检查。

本次不改变 CLI 参数、stdout 2.0 和退出码。此前会丢弃的 Depth、Purpose、容差、颜色等未映射内容，以及组合焊盘、热焊/隔离、多孔和 Fill/Keepout/Keepin，现在可能使整个输入失败。原始 14 个 DSYM 因 Depth/Purpose 等阻断；原始 BUSPCI 因 BlindBuriedVia 无已证实目标表达阻断，均保留为失败不写盘回归样本。不能将这次验收理解为这些文件转换成功。

上面的成功示例使用仓库 `cpp/tests/fixtures/standard-symbol.dsym` 和 `standard-smd.dfoo`，请先复制到示例目录。生成文本已做自动验证；目标编辑器实际导入仍需验证。
