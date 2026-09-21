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

成功代表完成既有兼容转换，不承诺逐字段无损；默认处理、近似和未映射内容通过 warning 说明。未知对象、非法值、未支持且无历史兼容处理的语义、单个 DFOO 中多个 Footprint 或导出失败均返回 exit 1，且不创建或覆盖输出。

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

依据 DISA 4001.11、4001.22、4001.23—2025 建立字段和枚举基线。支持范围、逐字段清单及复现方法见 [标准覆盖清单](docs/C++项目图解.md#9-disa-2025-标准覆盖基线)。在标准检查中保留历史兼容处理；非法 XML、非有限数值、断链、重复 ID、未知对象和输出安全检查仍生效。

本次不改变 CLI 参数、stdout 2.0 和退出码。以 `da1110d` 为兼容基线，恢复 Depth、Purpose、公差、字体、颜色、历史焊盘类型、矩形孔、区域轮廓及零尺寸锡膏占位处理，并明确告警。铜焊盘和钻孔仍须正尺寸；组合焊盘、热焊/隔离和多孔等未支持语义仍失败。原始 14 个 DSYM、BUSPCI 及 video 递归目录作为成功回归样本，源文件不作清洗。

上面的成功示例使用仓库 `cpp/tests/fixtures/standard-symbol.dsym` 和 `standard-smd.dfoo`，请先复制到示例目录。生成文本已做自动验证；目标编辑器实际导入仍需验证。
