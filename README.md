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

成功表示：已生成目标格式的有效节点。输出不携带自定义完整语义块；已知默认处理和有界近似通过 warning 说明，不能表达的图形返回失败，禁止以空壳替代。非法 XML、非法值、断链、重复 ID、安全和资源限制仍阻断，失败不进入写盘。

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

同类型 DSYM 目录合并为一个 GSYM，源文件作用域隔离；DFOO 按封装输出，单文件多封装命名为 `<源名>__fp_<序号>.gftp`。每份 GFTP 只包含当前封装的目标节点。stdout 始终输出唯一 schemaVersion 2.0 JSON document；退出码为 `0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。

## 2026-09-21 标准覆盖与兼容变化

依据 DISA 4001.11、4001.22、4001.23—2025 建立字段和枚举基线。逐字段清单见 [标准覆盖清单](docs/C++项目图解.md#9-disa-2025-标准覆盖基线)，目标输出及验收边界见 [兼容输出合同](docs/C++项目图解.md#10-兼容输出合同与验收)。未知扩展无法保证等价表达时明确阻断。

本次不改变 CLI 参数、stdout 2.0 和退出码分类。GSYM/GFTP 不再追加 `disa_semantics`。关闭或全透明填充输出 `type none`，且不附带颜色；完全不可见的图形校验后省略。原始 14 个 DSYM、BUSPCI、tiny_tapeout 和 video 递归目录作为回归样本，源文件不作清洗。

2026-09-21 官方源样式导入实测：`LineVisible=false` 与非透明线色冲突时仍保留轮廓。按用户确认沿用此规则，并报告 `SYMBOL_LINE_VISIBILITY_CONFLICT`；线色全透明且无填充时仍省略图形。

上面的成功示例使用仓库 `cpp/tests/fixtures/standard-symbol.dsym` 和 `standard-smd.dfoo`，请先复制到示例目录。运行 `python scripts/verify_disa_semantics.py <输出文件> <源文件...>` 可独立核对目标语法、对象和端子数量；该检查不能替代嘉立创原始 DISA 导入与目标编辑器的视觉对照。
