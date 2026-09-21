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

成功表示：完整模型可按 `disa_semantics` v1 协议读取，所有源语义得到保留。完整对象图是权威数据，既有节点仅为兼容视图；近似、默认处理及视图缺失通过 warning 说明。非法 XML、非法值、断链、重复 ID、安全和资源限制仍阻断，失败不进入写盘。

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

同类型 DSYM 目录合并为一个 GSYM，源文件作用域隔离；DFOO 按封装输出，单文件多封装命名为 `<源名>__fp_<序号>.gftp`。每份 GFTP 含完整源对象图和当前封装 ID。stdout 始终输出唯一 schemaVersion 2.0 JSON document；退出码为 `0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。

## 2026-09-21 标准覆盖与兼容变化

依据 DISA 4001.11、4001.22、4001.23—2025 建立字段和枚举基线。逐字段清单见 [标准覆盖清单](docs/C++项目图解.md#9-disa-2025-标准覆盖基线)，完整模型结构及读取规则见 [读取协议](docs/C++项目图解.md#10-完整语义读取协议-v1)。扩展对象、字段、属性和命名空间全部保留并明确报告。

本次不改变 CLI 参数、stdout 2.0 和退出码。Ground、组合焊盘、热焊/隔离、多孔、公差、区域规则和附件均进入完整模型；不经过旧 IR 的浮点转换或四位小数舍入。兼容视图无法生成时输出文件外壳及完整模型，并标记 `native_view absent`。原始 14 个 DSYM、BUSPCI 及 video 递归目录作为回归样本，源文件不作清洗。

上面的成功示例使用仓库 `cpp/tests/fixtures/standard-symbol.dsym` 和 `standard-smd.dfoo`，请先复制到示例目录。运行 `python scripts/verify_disa_semantics.py <输出文件> <源文件...>` 可独立回读核对。目标编辑器须适配新协议才能使用全部语义；编辑器适配不属于本次交付。
