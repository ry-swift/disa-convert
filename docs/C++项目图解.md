# 内部 C++ 团队：用六张图看懂 DISA Converter

这份文档供首次接手源码的 C++ 开发者阅读。读完应能回答：项目转换什么、数据经过哪些函数、错误在哪里拦截、改动该落在哪个模块。

**先记住一句话：CLI 负责拿到文本和保存结果，Core 负责把 DISA XML 转成目标格式的文本。** 下面沿一次转换展开；命令行参数与交付操作见 [PC 端使用指南](pc端使用指南.md)。

## 1. 项目解决什么问题？

```mermaid
flowchart LR
    A["DSYM XML<br/>符号、引脚、图形"] --> B["C++ 符号转换"]
    C["DFOO XML<br/>封装、焊盘、图形"] --> F["C++ 封装转换"]
    B --> D["GSYM<br/>符号库文本"]
    F --> E["GFTP<br/>单个封装文本"]
```

理解点：只有 **DSYM → GSYM** 和 **DFOO → GFTP** 两条路线，不能交叉转换。

| 名称 | 在项目中的含义 | 格式标识 |
|---|---|---|
| DSYM | XML 表达的电气符号，包含引脚、名称和绘制图形 | `disa-xml-dsym` |
| DFOO | XML 表达的物理封装，包含焊盘、层和几何形状 | `disa-xml-dfoo` |
| GSYM | 导出的符号库，可以容纳多个符号 | `gsch-symbol-lib` |
| GFTP | 导出的封装，一个产物对应一个封装 | `gftp-footprint` |

路线判断在 [formats.cpp](../cpp/src/formats.cpp) 的 `is_allowed_conversion_route()`；调度在 [converter.cpp](../cpp/src/converter.cpp) 的 `run_conversion()`。JSON 是 CLI 结果外壳，不是允许的转换输入；GSYM/GFTP 也不作为输入。本项目不承担整张设计文件的转换。

## 2. 源码分成哪些职责？

```mermaid
flowchart TD
    A["CLI：cpp/cli<br/>参数、读取、写盘"] --> B["调度：converter.cpp<br/>路线、批处理、结果"]
    B --> C["Parser：XML 解析与检查"]
    C --> D["IR：内存中的符号或封装"]
    D --> E["Exporter：生成目标文本"]
    E --> B
    B --> F["CliResult<br/>状态、诊断、内存产物"]
    F --> A
```

理解点：IR 是“转换过程中使用的内存数据结构”；解析器解决“源数据是什么意思”，导出器解决“目标文本怎么写”。

| 职责 | 先看哪里 | 重点 |
|---|---|---|
| 生产入口 | [cli/main.cpp](../cpp/cli/main.cpp) | `main()` 串起参数、输入、转换、写盘和结果输出 |
| 文件读取 | [input_loader.cpp](../cpp/cli/input_loader.cpp) | `load_input_bounded()` 处理文件、标准输入和目录 |
| 转换调度 | [converter.cpp](../cpp/src/converter.cpp) | `run_conversion()` 选择路线，聚合诊断与产物 |
| 请求类型 | [converter.hpp](../cpp/include/disa_converter/converter.hpp) | `ConversionRequest` 加上源文本视图 |
| 结果类型 | [core_contract.hpp](../cpp/include/disa_converter/core_contract.hpp) | `CliResult`、`Artifact`、`Diagnostic`、统计 |
| 构建关系 | [CMakeLists.txt](../cpp/CMakeLists.txt) | CLI 链接 `DisaConverter::Core`，核心默认构建为静态库 |

`cpp/include/disa_converter/` 是内部共用头文件。现有 CMake 目标便于理解和测试代码，**不代表已经提供稳定 SDK 或 ABI 承诺**。生产入口仍是 `disa-converter`。

## 3. 从哪里开始读？跟着一次调用走

```mermaid
sequenceDiagram
    participant M as main()
    participant L as load_input_bounded()
    participant C as run_conversion()
    participant W as write_artifacts()
    participant O as emit()
    M->>M: parse_args() 解析参数
    M->>L: 输入路径、格式和大小限制
    L-->>M: 文本或 batch_files、字节数
    M->>C: ConversionRequest + source
    C-->>M: CliResult，产物仍在内存中
    M->>W: 成功时按输出参数写文件
    W-->>M: 记录 output_files，清空已写产物内容
    M->>O: result_to_json() 到 stdout，摘要到 stderr
    O-->>M: exit_code 作为进程退出码
```

理解点：`run_conversion()` 返回时转换已经完成，但没有文件被它写出；写盘是外层下一步。输入或转换失败会在对应阶段返回，上图展示成功主线。

阅读顺序：先读 [main.cpp](../cpp/cli/main.cpp) 最后的 `main()`，再读 [converter.cpp](../cpp/src/converter.cpp) 最后的 `run_conversion()`；然后向上进入 `convert_symbol()` 或 `convert_footprint()`。最后按下一节深入解析和导出，避免一开始陷入 XML 字段细节。

### 3.1 调用前后，手上分别是什么数据？

| 数据 | 实际意义与注意点 |
|---|---|
| `request.input_name` | 用于格式推断和默认产物命名；**Core 不会据此打开文件** |
| `request.input_format` / `output_format` | 单文件默认可用 `auto`；批处理的输入格式必须显式指定 |
| `source` | 已读取的 XML 文本，参数类型是 `std::string_view`，调用者持有文本直到同步调用返回 |
| `request.batch_files` | 每项有 `file_name` 和拥有内容的 `std::string source`；非空时处理这些条目 |
| `request.input_directory_name` | DSYM 批处理产物的基础名，未给时使用 `symbols` |
| `request.source_bytes` | 统计用字节数，不是读取指令或限额；批处理时应传所有输入字节总数 |
| `result.ok` / `exit_code` | 成功为 `true` / `0`；失败后读诊断，不把统计数量当作成功依据 |
| `result.format_id` / `kind` | 顶层 `format_id` 表示输入格式；`kind` 是 `symbol-library` 或 `footprint` |
| `result.artifacts` | 每项含 `filename`、输出 `format_id`、`kind` 和拥有内容的 `std::string content` |
| `result.diagnostics` | `severity`、`code`、`message`、`category`；`blocking` 表示阻断转换 |
| `result.output_files` | Core 不填；CLI 写盘时填路径，并清空已经写出的 `artifact.content` |

`CliResult` 虽然带有 CLI 命名，内部转换也直接返回它。C++ 成员采用下划线命名；[core_contract.cpp](../cpp/src/core_contract.cpp) 的 `result_to_json()` 才把它们转换成 `schemaVersion`、`exitCode`、`outputFiles` 等 JSON 字段。机器格式见 [stdout schema](../cpp/contracts/pc-stdout.schema.json)。

## 4. 两条路线中，数据如何变化？

```mermaid
flowchart LR
    A["DSYM XML"] --> B["read_semantic_document<br/>全对象校验、独占原树"]
    B --> C["parse_disa_symbol_package_document<br/>验证并投影 SymbolLibraryIR"]
    C --> D["serialize_gsym<br/>GSYM 文本"]
    E["DFOO XML"] --> F["read_semantic_document<br/>原树移入封装业务入口"]
    F --> G["FootprintPackageIR<br/>footprints、pads、lines"]
    G --> H["export_gftp<br/>检查后 serialize_gftp"]
```

核心每份 XML 只解析一次。标准校验使用节点下标对应的规范名视图，保留原 QName 和路径；通过后把原树移入业务入口，业务命名空间规则仍独立执行。字符串解析、独立验证和 `to_symbol_library_ir()` 接口继续可用。

### 符号路线：从 ID 引用到有归属的引脚和图形

1. [disa_xml.cpp](../cpp/src/disa_xml.cpp) 的私有文档入口接管原树，检查活动对象与引用，收集 `DisaSymbolPackage`。原字符串入口仍先解析再调用它。
2. [disa_symbol_package.cpp](../cpp/src/disa_symbol_package.cpp) 的组合路径只建一次 ID 映射，按引用出现顺序校验并保存图形结果，再移动进 IR，避免再次采样；重复引用和隐藏图形仍各自校验。每个 `SymbolIR` 有名称、属性和 `units`；每个单元有 `pins` 与 `graphics`，见 [symbol.hpp](../cpp/include/disa_converter/symbol.hpp)。独立 `to_symbol_library_ir()` 每次从当前 package 投影，不使用陈旧缓存。
3. [gsym_exporter.cpp](../cpp/src/gsym_exporter.cpp) 的 `serialize_gsym()` 把属性、单元、引脚和图形写成 S 表达式文本。调度器随后调用 `validate_s_expr_document()`，复用 tokenizer 检查括号、编码、转义和资源限制，不构建完整 AST；全文移动进 `Artifact.content`。完整 parser 留给需要树的读取与测试。

历史 VCC（未映射字段通过 warning 披露）的源 XML 用 `g3`、`g4` 表示线段，`g5` 通过 ID 引用这些线段形成折线。阅读时先追“引用落到哪个对象”，再看它如何进入某个 `SymbolUnitIR`。文件名 `video_schlib_VCC.xml.dsym` 用于产物命名，符号名称来自 XML 内容，两者不是同一个字段。

### 封装路线：从焊盘引用到层、尺寸和位置

1. [disa_footprint_xml.cpp](../cpp/src/disa_footprint_xml.cpp) 的 `parse_disa_footprint_package_xml()` 收集 `DisaFootprintRecordSet`，包含封装、焊盘、焊盘栈和几何记录。
2. 该函数调用 [footprint_ir.cpp](../cpp/src/footprint_ir.cpp) 的 `footprint_package_from_disa_records()`，解析 ID 引用及层和形状映射，得到 `package.ir`。`FootprintIR` 中的 `pads` 是焊盘实例，`pad_stacks` 是其层和形状定义，`lines` 是线图形，`attributes` 是带文字位置的属性，见 [footprint.hpp](../cpp/include/disa_converter/footprint.hpp)。
3. 调度器用根 ID→IR 下标索引按源顺序移动各个封装；投影、校验和导出的焊盘栈查询也用局部索引，保留各调用方原有的名称/ID 优先级。`export_gftp()` 生成单封装目标节点并执行无 AST 语法自检，失败仍返回阻断诊断。

例如标准最小封装的焊盘位置、编号和焊盘栈引用分别落到 `FootprintPadIR.at`、`number`、`pad_stack`。坐标和层名的目标表达在映射/导出层处理；如 `gftp_y()` 在输出时翻转 Y 坐标，不应仅凭输出符号变化就修改 XML 解析器。

## 5. 用两个标准最小输入做一次内存阅读实验

下列实验用于在调试器里观察现有代码，不是新的交付接口。仅由示例读取仓库样本；转换结果留在内存，不写 GSYM/GFTP 文件。

| 输入 | 预期产物名 | 应观察到的结果 |
|---|---|---|
| [标准符号](../cpp/tests/fixtures/standard-symbol.dsym) | `standard-symbol.gsym` | `symbol_count = 1` |
| [标准封装](../cpp/tests/fixtures/standard-smd.dfoo) | `standard-smd.gftp` | `footprint_count = 1`、`pad_count = 1`、`graphic_count = 1` |

`graphic_count` 当前在封装路线按 `lines.size() + attributes.size()` 统计；符号路线只填 `symbol_count`，其 `graphic_count = 0` 不表示符号没有图形。

把下面完整代码放到临时目录的 `main.cpp`：

```cpp
#include "disa_converter/converter.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

void check(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

disa_converter::CliResult observe(const std::filesystem::path& path,
                                 const std::string& format) {
  std::ifstream file(path, std::ios::binary);
  check(file.is_open(), "无法打开样本");
  const std::string source{std::istreambuf_iterator<char>(file), {}};
  check(!file.bad(), "读取样本失败");
  disa_converter::ConversionRequest request;
  request.input_name = path.filename().string();
  request.input_format = format;
  // source 拥有文本，保证 string_view 在同步调用期间有效。
  auto result = disa_converter::run_conversion(request, source);
  for (const auto& item : result.diagnostics)
    std::cerr << item.code << ": " << item.message << '\n';
  check(result.ok && result.exit_code == 0, "转换失败");
  check(result.artifacts.size() == 1, "应得到一个内存产物");
  check(!result.artifacts.front().content.empty(), "产物内容为空");
  check(result.output_files.empty(), "Core 不应记录写盘路径");
  return result;
}

int main(int argc, char** argv) {
  try {
    check(argc == 2, "用法：read_core <仓库根目录>");
    const std::string root_utf8 = argv[1];
    const std::filesystem::path root(std::u8string(root_utf8.begin(), root_utf8.end()));
    const auto symbol = observe(root / "cpp/tests/fixtures/standard-symbol.dsym", "disa-xml-dsym");
    const auto footprint = observe(root / "cpp/tests/fixtures/standard-smd.dfoo", "disa-xml-dfoo");
    check(symbol.metrics.symbol_count == 1, "标准符号数量异常");
    check(footprint.metrics.footprint_count == 1 && footprint.metrics.pad_count == 1 &&
              footprint.metrics.graphic_count == 1, "标准封装统计异常");
    const auto failed = disa_converter::run_conversion(
        {.input_name = "broken.dsym", .input_format = "disa-xml-dsym"}, "<root>");
    check(!failed.ok && failed.exit_code != 0 && failed.artifacts.empty() &&
              !failed.diagnostics.empty(), "畸形 XML 应失败且不返回产物");
    std::cout << "standard=1 symbol; standard=1 footprint,1 pad,1 graphic; 错误路径通过\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
```

在同一临时目录放置 `CMakeLists.txt`，让实验复用仓库已有目标和依赖配置：

```cmake
cmake_minimum_required(VERSION 3.24)
project(read_core LANGUAGES CXX)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(DISA_CONVERTER_CPP_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(DISA_CONVERTER_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${DISA_REPO}/cpp" disa-core)
add_executable(read_core main.cpp)
target_link_libraries(read_core PRIVATE DisaConverter::Core)
```

MSVC 设置用于匹配仓库 Core 当前使用的 `/MT`（Debug 为 `/MTd`）运行库，并非要求团队工程默认采用此设置；链接双方的运行库需保持一致。变量含义见 [CMake 官方说明](https://cmake.org/cmake/help/latest/variable/CMAKE_MSVC_RUNTIME_LIBRARY.html)。

在实验目录执行（把仓库绝对路径替换为实际值）：

```sh
cmake -S . -B build -DDISA_REPO="/绝对路径/MY-STM32" -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug
./build/read_core "/绝对路径/MY-STM32"
```

使用多配置生成器时，运行 `build/Debug/read_core`；Windows 对应 `build/Debug/read_core.exe`，参数路径按 UTF-8 传入。依赖沿用 [现有构建说明](../cpp/README.md)：本地须可发现 `nlohmann_json 3.12.0` 与 `pugixml 1.15`；缺少时可在配置命令加 `-DDISA_CONVERTER_CPP_FETCH_DEPS=ON` 获取项目锁定版本。

建议断点：`run_conversion()` → `to_symbol_library_ir()` / `footprint_package_from_disa_records()` → `serialize_gsym()` / `export_gftp()`。依次查看源字符串、IR 集合和 `result.artifacts[0].content`，即可把图和实际内存对应起来。

验证记录（2026-09-15）：上述源码块与 CMake 配置已在 macOS ARM64 编译运行，两个真实样本及畸形 XML 检查通过；Windows 等目标工具链仍需在对应环境验证。

## 6. 多文件为什么有两种结果？

```mermaid
flowchart LR
    A["CLI 目录读取<br/>确定同一种输入格式"] --> B["batch_files<br/>文件名 + 源文本"]
    B --> C["DSYM：逐文件解析"]
    C --> D["合并 symbols"]
    D --> E["一个 GSYM 产物"]
    B --> F["DFOO：逐文件转换"]
    F --> G["每封装一个 GFTP<br/>整批转换成功后返回"]
```

理解点：GSYM 表示库，允许合并多个源文档；GFTP 只包含当前封装的目标节点。批次中有输入阻断诊断时，两条路线都不返回可发布的部分产物。

目录枚举、过滤和格式确定在 [input_loader.cpp](../cpp/cli/input_loader.cpp)，合并策略在 [converter.cpp](../cpp/src/converter.cpp)。`run_conversion()` 不扫描目录；直接构造批处理请求时，调用者要填 `batch_files` 并明确 `input_format`，不能保留 `auto`。`output_format` 仍可为 `auto`。

DSYM 批次按传入顺序追加文档，ID 作用域隔离，不做跨文件去重；DFOO 按条目和封装源顺序处理，多封装命名为 `<源名>__fp_<从1开始序号>.gftp`。输出名称冲突在写盘前失败；文件名安全与目录读取限制属于 CLI 层。

## 7. 出错后，什么能信，什么不能发布？

```mermaid
flowchart TD
    A["开始转换"] --> B{"参数和路线有效？"}
    B -- 否 --> C["失败结果<br/>查看 diagnostics"]
    B -- 是 --> D{"解析、映射、导出通过？"}
    D -- 否 --> C
    D -- 是 --> E["成功结果<br/>artifacts 在内存中"]
    E --> F{"CLI 是否要求写盘？"}
    F -- 否 --> G["返回内容"]
    F -- 是 --> H["直接写目标文件<br/>IO 失败可能留下文件"]
```

理解点：转换失败不发布部分内存产物，与磁盘写入能否整体回滚是两件事；当前直接写盘不具备整批原子发布保证。

| 边界 | 实际行为 | 接手时检查什么 |
|---|---|---|
| 参数与路线 | 无效参数通常返回 `exit_code = 2` | 从 `diagnostics.code/category` 定位，不匹配错误文本 |
| 转换 | 解析、格式识别、映射或导出失败通常为 `1` | `ok` 必须为真且产物非空；失败统计可能已有部分累计 |
| IO | CLI 读取失败或捕获的 `std::exception` 转成 `CLI_IO_ERROR`，退出码 `3` | 不将 CLI 捕获到的所有异常都解释为解析错误 |
| 内存与生命周期 | 同步转换；返回结果拥有自己的字符串，源文本只需存活到返回 | `run_conversion()` 不是 `noexcept`，普通失败返回诊断并不等于任何异常都已消化 |
| 输入保护 | XML 解析层有每份文本 5 MiB 等限制；CLI 另有受限读取 | Core 不提供路径权限、目录策略、进程超时等宿主能力 |
| 写盘 | [write_artifacts()](../cpp/cli/main.cpp) 先预检全部名称与输入同文件，再检查 write、flush 和显式 close 状态 | 检查流状态不等于持久化或整批回滚；需要发布保障时由外层暂存并验证产物 |

底层 XML 防护看 [disa_xml_document.cpp](../cpp/src/disa_xml_document.cpp)，文件名防护看 [artifact_filename.cpp](../cpp/cli/artifact_filename.cpp)。CLI 的进程超时、崩溃或 stdout 截断需要调用进程的一方识别；JSON 协议不会替代这些宿主责任。

## 8. 接到修改需求，应该先找哪里？

| 问题 | 优先定位 | 最窄验证 |
|---|---|---|
| XML 字段、ID 引用或命名空间报错 | `disa_xml.cpp` / `disa_footprint_xml.cpp` / `disa_xml_document.cpp` | 对应 parser 诊断与畸形 XML 样例 |
| 符号名、引脚类型、属性或单元归属不对 | `disa_symbol_package.cpp`，默认属性看 `disa_symbol_defaults.cpp` | 查看 `SymbolLibraryIR`，再对照 GSYM |
| 焊盘尺寸、层映射、形状不对 | `footprint_ir.cpp` / `footprint_geometry.cpp` | 查看 `FootprintIR` 与 GFTP guard 测试 |
| IR 正确但目标文本不对 | `gsym_exporter.cpp` / `gftp_exporter.cpp` | 输出内容对照及 S 表达式回读 |
| 格式选择、批次结果或统计不对 | `formats.cpp` / `converter.cpp` | [转换合同测试](../cpp/tests/conversion_contract_test.cpp) |
| 输入路径、写盘或 JSON 字段不对 | `cpp/cli/` / `core_contract.cpp` | [边界测试](../cpp/tests/converter_edge_test.cpp)与 [stdout schema 测试](../cpp/tests/stdout_schema_test.cpp) |

### 交接时让对方现场完成四件事

1. 画出 DSYM 和 DFOO 的两条函数调用路线，说清每一步接收和返回的数据。
2. 跑通上述实验，在断点中找到标准输入的符号和焊盘集合。
3. 把源文本换成畸形 XML，观察失败诊断和空产物，解释为什么不应继续发布。
4. 给出一个拟修改需求，指出应该修改 parser、IR 映射、exporter 还是 CLI，并选对应测试。

能完成这四项，就具备继续讨论团队封装设计的共同基础。后续修改仍按 [项目规则](../AGENTS.md) 执行完整交付验证；这份图解不改变现有格式范围与生产合同。

## 9. DISA 2025 标准覆盖基线

### 9.1 来源与计数口径

依据 [DISA 已发布标准](https://ims.disa.org.cn/details_shed?id=621756731948548096) 中第11部分基础数据、第22部分符号数据模型、第23部分封装数据模型（2025版）。第22部分 §6.1、第23部分 §7.1 的完整 XSD 合并结果为 **211 个对象-字段定义、13 组枚举、45 个根类型声明（22部分21个、23部分24个）**；继承字段按所属类型展开，两个部分共有类型合并。第11部分用于几何和单位解释；输入范围仍仅 XML DSYM/DFOO。

[生成清单](../cpp/src/disa_standard_schema.inc) 保存字段类型、最大次数、枚举全部取值和根类型；[提取脚本](../scripts/extract-disa-standard-schema.py) 从已核验标准 PDF 的文本提取完整 schema，默认拒绝字段定义冲突。它仅用于维护时生成静态清单，无运行时规则文件、全量 XSD 校验或新依赖。

正文/XSD/示例的处理差异：

| 证据 | 差异与决策 |
|---|---|
| 第22部分 §4.2.1 与 §6.1 Symbol | IsHomogeneous 在正文为可选、XSD 为必选；未强制补齐。输入保留可选字段的缺省处理，并报告相应告警 |
| 第23部分 §4.2.2.1 与第7章 PadShape | 正文 Shape 最小次数为0，XSD为1；不以整个 XSD 门禁取代语义检查，实际使用的空焊盘形状仍阻断 |
| 第22部分 §6.1、第23部分 §7.1及示例 | 发布年份为2025，命名空间 URI 仍含2024；按 URI 校验，等价前缀不影响解析 |
| 第11部分 §4.4、§4.6.2.4.5 | 长度使用毫米，角度使用弧度；符号和封装图形矩形均按标准左上角 Position 旋转。焊盘矩形仍保留历史偏移约定，矩形孔保留历史半尺寸约定并告警 |
| 旧客户样本与正式枚举 | 标准枚举不改写；显式兼容空 Purpose 及 through-pin/smd 焊盘类型别名并告警。BlindBuriedVia 等已识别历史类型按孔和层几何推导，不声称类型语义等价；其它非法枚举仍阻断 |
| 客户 SOP_8 样本的 Rectangle 角类型 | 源 XML 注释约定四个角字段 `0` 为圆角、`1` 为直线切角；仅对 ChamferUL/UR/LL/LR 识别这些数字别名并告警，不修改正式枚举清单。只有 ChamferX、ChamferY 均显式为 0 时才等价输出普通矩形；非零或未明确为零时返回 TARGET_SEMANTICS_UNCONFIRMED，不忽略半径或猜测目标焊盘字段 |

### 9.2 语义处置与实现追踪

本节和9.3的 E/A/L/B 描述目标转换能力：E＝已映射；A＝有界绘图近似；L＝历史兼容并告警；B＝无法生成等价目标节点，转换阻断。字段清单是识别和校验基线，不代表全部格式能力已实现；没有自定义完整模型作为兜底。

| 标准能力/条款 | 处置 | 解析 → 内部记录/IR → 输出 | 验证 |
|---|---|---|---|
| ID、引用、枚举、数值；22/23第7章 | E：命名空间、枚举、有限数值、最大次数、引用目标类型与断链检查；B：未知字段、引用循环、非法值 | `disa_standard.cpp`、`disa_xml_namespace.cpp`、`disa_reference_graph.cpp` → 两个 parser → 原诊断字段 | `standard_rules_test.cpp`、`disa_xml_document_test.cpp` |
| 22 §4.2.1/2 Symbol/SubPart | E：名称、引用归属、多个单元；L：Purpose、Depth、Tolerance、IsHomogeneous；B：Mode | `disa_xml.cpp` → `DisaSymbolPackage` → `disa_symbol_package.cpp` → `SymbolIR`/GSYM | 属性隔离、历史字段、单元名称及等价输入测试 |
| 22 §4.2.4 与11 §4.6 几何 | E：线、圆、圆弧、矩形（含旋转）、独立三次贝塞尔；A：非圆椭圆、其他阶贝塞尔、混合圆弧/贝塞尔轮廓；B：不连续/退化/超预算 | `disa_xml.cpp` → `disa_symbol_geometry.cpp`、`disa_geometry.cpp`、`disa_symbol_ellipse.cpp` → `SymbolGraphic`/GSYM | 旋转坐标、端点、曲线误差和资源上限 |
| 22 §4.2.4 图形风格 | E：Solid/Dash/Dot/DotDash、RGBA、None/Solid填充、FillVisible；L：Phantom、斜线/网格填充、LineVisible=false、非默认Mirror | 同上 → `StrokeStyle`/`FillStyle` → 原输出语法 | 字段/枚举矩阵、椭圆风格测试；非透明线色冲突保留轮廓并告警，完全不可见图形省略 |
| 22 §4.2.5/6 文本与属性 | E：文字、键值、位置、对齐、可见性、字体、常规/粗体；L：未映射颜色、非默认装饰/间距/宽度、其他字重 | `DisaSymbolTextRecord`/属性 → `TextEffects`/`PropertyIR` → GSYM | 显式引脚标签位置、TopRight对齐、跨符号属性隔离 |
| 22 §4.2.8 Pin | E：Input/Output/Bidirectional/ThreeState/Passive/OpenCollector/OpenEmitter/Power/Undefined及8种图形样式；L：PinColor、Depth；B：Ground/Terminator、附件等 | `DisaPinRecord` → `PinIR` → 原 `pin` 与显式标签 `text` | 8样式逐一输出检查；Undefined不根据名称猜成未连接 |
| 23 §4.2.2.1/2 PadShape/LayerPadShape | E：单一矩形或圆，逐层 RegularPad；L：矩形历史偏移、零尺寸锡膏占位省略；B：非正铜焊盘/孔、复合形状、热焊/隔离、层形状独立旋转、无铜层 | `DisaFootprintRecordSet`保留三类形状引用 → `footprint_ir.cpp` → 既有 `gpadstack` | 单形状尺寸/位置；零锡膏共享到铜层或钻孔仍拒绝；复合、AntiPad、旋转阻断 |
| 23 §4.2.2.3/4/5 Drill/PadStack | E：SMDPad无孔、ThroughPad单个居中圆孔（含镀孔标记）；L：历史类型及通孔层推导、居中直角矩形孔转槽孔；BlindBuriedVia单孔偏移仅在0.001 mm内归零；B：多孔、更大偏移、非零孔公差、钻孔符号、异ID栈重名 | 保留DrillArray/HoleTolerance/DrillFigure → `FootprintPadStackIR` → `padstack_name`/原单位 | 槽孔宽高与直角交换、偏移上限、多孔/容差阻断；标准ThroughPad不补铜层 |
| 23 §4.1.2.3 FootprintLine | E：线段、按左上角 Position 旋转的矩形；A：绘图层圆弧和圆；L：制造层曲线、不连续组合图形逐段保留 | `footprint_geometry.cpp`复用共用几何 → `FootprintLineIR` → 原 `fp_line` | 直接引用/组合曲线矩形坐标、层映射和共享圆弧误差检查 |
| 23 §4.1.2.4/5 FootprintText/FootprintAttribute | E：键值、位置、原字体尺寸及原层；L：未映射字体、隐藏与其它历史外观字段 | 现有文本记录 → `FootprintAttributeIR` → 原属性/文本语法 | 原输出合同及历史字段告警检查 |
| 23 §4.1.2.6 FootprintRegion | L：Fill/Keepout/Keepin沿用历史轮廓投影，不保留填充、禁布、限布及ProhibitedOption语义 | 区域记录 → `footprint_geometry.cpp` → 原 `fp_line` | 三种区域成功并含 DFOO_REGION_OUTLINE_ONLY 告警 |
| 封装图形与文字自定义层 | E：既有标准层映射外的非空名称保留完整原名，包括大小写、空格、中文及 `/`；B：空/纯空白层、未知焊盘制造层 | 线、区域、文字和属性共用 `map_graphic_layer()` → 既有字符串转义 → GFTP `layer`/`subclass_des`；内部兼容别名仍按原规则映射 | `dfoo_custom_layer_test.cpp` 检查回读、转义与焊盘不变；目标编辑器创建、显示和保存待验 |
| 未实现根类型及附件 | B：DSYM Polygon2D、Donut、NGON、EllipticArc2D、Stroke、FontSubsetting、SymbolAttachment；DFOO另含BezierCurve2D、Ellipse2D、FootprintImage等 | 根对象登记/引用检查后阻断；封装Polygon2D仅支持历史区域轮廓投影 | 未支持字段检查和原转换合同测试 |

曲线 A 规则：每条组合轮廓最多4096段；贝塞尔最多64个控制点。新曲线按0.0009 mm几何预算细分，并为四位小数舍入与浮点留余量，总轮廓误差不超过0.001 mm。椭圆沿用原有独立误差检查。达到资源/精度上限必须失败。混合曲线遵守 Curve 的声明顺序；仅根对象排列、ID拼写、命名空间前缀变化应保持等价，不能随意重排轮廓段。

### 9.3 逐字段清单

下表列出211项及映射、默认、未映射处置。ThermalPad 等尚无等价表达的能力仍会使转换失败。抽象基础类型通过具体类型继承，不是额外根输入路线。

| 类型 | 进入映射检查的字段 | 默认兼容（非默认告警） | 未直接映射（处置见上文） |
|---|---|---|---|
| `Arc2D` | `CenterPoint`、`EndAngle`、`ID`、`Radius`、`StartAngle` | — | — |
| `BezierCurve2D` | `ControlPoint`、`ID` | — | — |
| `Circle2D` | `CenterPoint`、`ID`、`Radius` | — | — |
| `Curve2D` | `ID` | — | — |
| `Direction2D` | `X`、`Y` | — | — |
| `Donut` | `ID` | — | `CenterPoint`、`InnerRadius`、`OuterRadius` |
| `Drill` | `DrillArray`、`DrillFigure`、`HoleShape`、`HoleTolerance`、`Plated` | — | — |
| `DrillFigure` | `Characters`、`DrillFigureType`、`Height`、`Width` | — | — |
| `Ellipse2D` | `AxisX`、`CenterPoint`、`ID`、`RadiusX`、`RadiusY` | — | — |
| `EllipticArc2D` | `ID` | — | `AxisX`、`CenterPoint`、`EndAngle`、`RadiusX`、`RadiusY`、`StartAngle` |
| `EntRoot` | `ID` | — | — |
| `Face2D` | `ID` | — | — |
| `FontDefinition` | `Align`、`FontFamily`、`ID`、`Italic`、`Weight` | `CharSpace`、`LineSpace`、`Overline`、`Strikenout`、`Underline`、`Width` | — |
| `FontSubsetting` | `ID` | — | `FontDefinition`、`FontShape`、`Height`、`Text`、`Width` |
| `Footprint` | `ID`、`Name`、`Pad`、`Shapes` | — | `Purpose`、`Tolerance` |
| `FootprintAttribute` | `ID`、`Key`、`Layer`、`Text`、`Value`、`ValueVisible` | `KeyVisible` | `Depth` |
| `FootprintBase` | `ID` | — | `Depth`、`Layer` |
| `FootprintImage` | `ID` | — | `Board`、`Depth`、`KeepRatio`、`Layer`、`Mirror`、`Source` |
| `FootprintLine` | `ID`、`Layer`、`LineWidth`、`Shape` | — | `Depth` |
| `FootprintRegion` | `ID`、`Layer`、`ProhibitedOption`、`RegionType`、`Shape` | — | `Depth` |
| `FootprintText` | `ID`、`Layer`、`Text` | — | `Depth` |
| `LayerPadShape` | `AntiPad`、`Layer`、`RegularPad`、`ThermalPad` | — | — |
| `LineSegment2D` | `EndPoint`、`ID`、`StartPoint` | — | — |
| `Loop2D` | `ID` | — | — |
| `NGON` | `ID` | — | `CenterPoint`、`IsCircumscribed`、`Radius`、`Rotation`、`Sides` |
| `Pad` | `ID`、`Location`、`PadNumber`、`PadStack`、`Rotation` | — | — |
| `PadShape` | `ID`、`Shape` | — | `Tolerance` |
| `PadStack` | `Drill`、`ID`、`LayerPadShape`、`Name`、`PadStackType` | — | `Tolerance` |
| `Pin` | `ElectricalType`、`ID`、`Location`、`PinLength`、`PinName`、`PinNumber`、`PinShape`、`PinVisible`、`Rotation` | — | `Attribute`、`Depth`、`PinColor` |
| `Polycurve2D` | `Curve`、`ID` | — | — |
| `Polygon2D` | `Hole`、`ID`、`Outline` | — | — |
| `Position2D` | `X`、`Y` | — | — |
| `Rectangle` | `Height`、`ID`、`Position`、`Rotation`、`Width` | `ChamferX`、`ChamferY` | `ChamferLL`、`ChamferLR`、`ChamferUL`、`ChamferUR`：双零倒角尺寸时等价矩形，其余阻断 |
| `Stroke` | `ID` | — | `Curve`、`Width` |
| `SubPart` | `Name`、`Shapes` | — | `Mode` |
| `Symbol` | `ID`、`Name`、`SubPart` | — | `IsHomogeneous`、`Purpose`、`Tolerance` |
| `SymbolAttachment` | `ID` | — | `Board`、`Depth`、`KeepRatio`、`Mirror`、`Source` |
| `SymbolAttribute` | `ID`、`Key`、`Text`、`Value`、`ValueVisible` | `KeyVisible` | `Depth`、`FillColor` |
| `SymbolBase` | `ID` | — | `Depth` |
| `SymbolShape` | `FillColor`、`FillStyle`、`FillVisible`、`ID`、`LineColor`、`LineStyle`、`LineVisible`、`LineWidth`、`Shape` | `Mirror` | `Depth`、`FillLineWidth` |
| `SymbolText` | `ID`、`Text` | — | `Depth`、`FillColor` |
| `Text2D` | `FontDefinition`、`FontSize`、`ID`、`OriginPoint`、`Rotation`、`Text` | `Mirror` | `InvertedExpansion` |
| `Vector2Dd` | `X`、`Y` | — | — |
| `ZeroDomain` | — | — | `IsZero`、`LimitsValue`、`ToleranceType` |

枚举完整取值见 `kStandardEnums`；历史别名见9.1。非法枚举/数值使用 `INVALID_DISA_ENUM`/`INVALID_DISA_NUMBER` 阻断。未知字段或属性使用 `DISA_EXTENSION_UNSUPPORTED`，目标映射的 unsupported/target 诊断保留原始错误码并阻止写盘。不写旁路文件，也不输出空壳兜底。

### 9.4 可重复验收与已知边界

```bash
python scripts/extract-disa-standard-schema.py <正式标准文本目录> <临时目录>/disa_standard_schema.inc
# 将生成结果与 cpp/src/disa_standard_schema.inc 比较；变化必须审查规则和测试。
ctest --test-dir <fresh-build-dir> --output-on-failure
bash scripts/xml-forward-conversion-smoke.sh <fresh-build-dir>/disa-converter
python scripts/verify-forward-corpus.py --cli <fresh-build-dir>/disa-converter --repo <repo> --dsym-root <14份原始DSYM目录> --protected-gsym-root <保护输出目录> --dfoo <原始BUSPCI路径>
# 可追加 --corpus-root <video目录> --baseline-root <da1110d历史输出目录>，递归检查全部输入和各子目录批处理。
```

`standard_rules_test.cpp` 覆盖基线数量、全部枚举合法/非法值、字段阻断、几何坐标和轮廓、引脚样式/文本/属性归属、等价XML、孔/层/区域；它不是每一种标准组合的穷举证明。旧有 stdout、安全边界与输出合同测试继续执行。两份最小成功输入在 `cpp/tests/fixtures/`。

`rectangle_chamfer_test.cpp` 另外覆盖两路数字角类型兼容、双零尺寸与普通矩形的逐字节等价、独立 parser 与 CLI 核心一致性，以及非零/缺失尺寸、非法枚举、重复字段和嵌套标量的阻断。

**兼容回归要求：原14份 DSYM、BUSPCI、video 全部113份DSYM和943份DFOO成功转换，并保留兼容告警。** 递归验收保留相对路径、逐文件 stdout/产物哈希/诊断及目录批处理结果，比较历史符号名称、引脚、焊盘与焊盘栈关键几何；报告与产物仅写临时目录。smoke 继续检查非法输入不覆盖、不创建输出；脚本核对输入哈希、保护目录和sys.dsym状态不变，不清洗客户源文件。

独立验收使用 `scripts/verify_disa_semantics.py` 的标准库 XML 和 S-expression 读取器，核对目标语法、无扩展、填充编码、对象及端子数量。C++ 标准规则测试继续检查211字段处置、13组枚举及45根声明的识别基线；CLI 回归验证4类篡改、多封装、目录作用域、失败不写盘及文件名冲突。回读不能证明编辑器显示一致。

保留既有缺省值兼容，不强制全部 XSD minOccurs；标准正文和 XSD 不一致时不补造字段。安全、断链、重复 ID、已声明字段类型/最大次数仍校验；未知扩展不能保证目标表达时阻断，不推断其应用含义。整批转换通过后才进入写盘；不承诺所有 IO 故障下的事务回滚。实际编辑器解析和显示另行验收。

## 10. 兼容输出合同与验收

GSYM 根为 `gsch_symbol_lib`，GFTP 根为 `footprint`。输出不再包含 `disa_semantics`，不新增模式、文件格式或旁路文件；CLI 参数、stdout 2.0、退出码分类和多封装命名不变。

- 成功代表有效目标节点已生成；默认处理或近似见 warning。无法生成图形时返回失败，禁止“只剩外壳仍成功”。
- XML 的单位、对象引用及输入安全校验保留。全部源文档先校验再生成产物，存在阻断时不进入写盘；不承诺所有 IO 故障下的整批事务回滚。
- 关闭填充、None 样式或零透明度均输出 `(fill (type none))`，不附加颜色。线条与填充均不可见的图形在校验后不导出；正常实心填充保留。
- `LineVisible=false` 与非透明线色冲突时，按2026-09-21官方电阻源样式导入实测及用户确认保留轮廓，输出 `SYMBOL_LINE_VISIBILITY_CONFLICT`；全透明轮廓不适用此规则。
- 每份输入仍受 5 MiB 和 XML 深度/节点上限约束；目标总量受 256 MiB 上限约束，目标语法回读保留深度及单字段限制。

独立核对命令：

```bash
python scripts/verify_disa_semantics.py part.gsym part.dsym
python scripts/verify_disa_semantics.py merged.gsym a.dsym b.dsym
python scripts/verify_disa_semantics.py multi__fp_2.gftp multi.dfoo
```

该工具不再比对源 XML 的完整模型，不提供反向转换。它验证语法、扩展缺失、填充编码、对象名称以及引脚/焊盘数量和编号。验收报告明确 `visualVerified=false`。

视觉基准必须在嘉立创官方网站直接导入原始 DSYM/DFOO，选择“提取库文件”和“使用源文件样式”，逐项记录实际结果。GSYM/GFTP 需在目标编辑器中打开并对照；本地转换成功、S-expression 合法和官网菜单可用均不能替代这项验收。源文件、历史产物和 `sys.dsym` 不得修改，批量证据与输出写入独立临时目录。
