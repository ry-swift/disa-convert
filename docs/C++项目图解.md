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
    A["DSYM XML"] --> B["parse_disa_symbol_package_xml<br/>DisaSymbolPackage"]
    B --> C["to_symbol_library_ir<br/>SymbolLibraryIR"]
    C --> D["serialize_gsym<br/>GSYM 文本"]
    E["DFOO XML"] --> F["parse_disa_footprint_package_xml<br/>收集记录并建立 package.ir"]
    F --> G["FootprintPackageIR<br/>footprints、pads、lines"]
    G --> H["export_gftp<br/>检查后 serialize_gftp"]
```

理解点：符号路线显式执行“解析 → 转 IR”；封装路线的解析函数内部已经完成记录到 IR 的转换，两条路线不是完全对称的函数排列。

### 符号路线：从 ID 引用到有归属的引脚和图形

1. [disa_xml.cpp](../cpp/src/disa_xml.cpp) 的 `parse_disa_symbol_package_xml()` 检查 XML、对象与引用，收集 `DisaSymbolPackage`；通过后调用 `validate_disa_symbol_package()`。
2. [disa_symbol_package.cpp](../cpp/src/disa_symbol_package.cpp) 的 `to_symbol_library_ir()` 按 ID 关联记录，把源数据组成 `SymbolLibraryIR.symbols`。每个 `SymbolIR` 有名称、属性和 `units`；每个单元有 `pins` 与 `graphics`，见 [symbol.hpp](../cpp/include/disa_converter/symbol.hpp)。
3. [gsym_exporter.cpp](../cpp/src/gsym_exporter.cpp) 的 `serialize_gsym()` 把属性、单元、引脚和图形写成 S 表达式文本，即由括号嵌套表达结构的文本。调度器随后调用 `parse_s_expr_document()` 检查生成文本的语法，再装入 `Artifact.content`。

历史 VCC（未映射字段通过 warning 披露）的源 XML 用 `g3`、`g4` 表示线段，`g5` 通过 ID 引用这些线段形成折线。阅读时先追“引用落到哪个对象”，再看它如何进入某个 `SymbolUnitIR`。文件名 `video_schlib_VCC.xml.dsym` 用于产物命名，符号名称来自 XML 内容，两者不是同一个字段。

### 封装路线：从焊盘引用到层、尺寸和位置

1. [disa_footprint_xml.cpp](../cpp/src/disa_footprint_xml.cpp) 的 `parse_disa_footprint_package_xml()` 收集 `DisaFootprintRecordSet`，包含封装、焊盘、焊盘栈和几何记录。
2. 该函数调用 [footprint_ir.cpp](../cpp/src/footprint_ir.cpp) 的 `footprint_package_from_disa_records()`，解析 ID 引用及层和形状映射，得到 `package.ir`。`FootprintIR` 中的 `pads` 是焊盘实例，`pad_stacks` 是其层和形状定义，`lines` 是线图形，`attributes` 是带文字位置的属性，见 [footprint.hpp](../cpp/include/disa_converter/footprint.hpp)。
3. 调度器先保存完整文档，再按源顺序拆分各个封装；`export_gftp()` 只生成单封装兼容视图。每个 GFTP 都携带完整源对象图及当前封装 ID；旧投影失败时仍可输出完整模型与文件外壳。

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
    F --> G["每封装一个 GFTP<br/>含完整源模型<br/>整批成功后返回"]
```

理解点：GSYM 表示库，允许合并多个源文档；GFTP 表示当前封装，通过 focus 选择完整源模型中的对象。批次中有输入阻断诊断时，两条路线都不返回可发布的部分产物。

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
| 写盘 | [write_artifacts()](../cpp/cli/main.cpp) 直接打开目标文件并写入，未做整批回滚和完整落盘校验 | 不能仅凭结果承诺所有 IO 故障下原子成功；需要发布保障时由外层暂存并验证产物 |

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
| 第22部分 §4.2.1 与 §6.1 Symbol | IsHomogeneous 在正文为可选、XSD 为必选；未强制补齐。权威模型保留字段是否存在及显式值 |
| 第23部分 §4.2.2.1 与第7章 PadShape | 正文 Shape 最小次数为0，XSD为1；不以整个 XSD 门禁取代语义检查，实际使用的空焊盘形状仍阻断 |
| 第22部分 §6.1、第23部分 §7.1及示例 | 发布年份为2025，命名空间 URI 仍含2024；按 URI 校验，权威模型保留原始前缀与声明 |
| 第11部分 §4.4、§4.6.2.4.5 | 长度使用毫米，角度使用弧度；符号矩形按标准左上角 Position 旋转。封装矩形保留历史中心/焊盘偏移约定，矩形孔保留历史半尺寸约定并告警 |
| 旧客户样本与正式枚举 | 标准枚举不改写；显式兼容空 Purpose 及 through-pin/smd 焊盘类型别名并告警。BlindBuriedVia 等已识别历史类型按孔和层几何推导，不声称类型语义等价；其它非法枚举仍阻断 |

### 9.2 语义处置与实现追踪

本节和9.3的 E/A/L/B **只描述旧兼容视图**：E＝旧节点映射；A＝有界绘图近似；L＝历史兼容并告警；B＝旧视图不可生成。权威模型不使用这些映射规则，所有字段、原始数值、属性、对象顺序、引用和未引用对象都由第10节协议完整保留。旧视图不可用时 `native_view absent`；输入非法与安全/资源错误仍为转换阻断。

| 标准能力/条款 | 处置 | 解析 → 内部记录/IR → 输出 | 验证 |
|---|---|---|---|
| ID、引用、枚举、数值；22/23第7章 | E：命名空间、枚举、有限数值、最大次数、引用目标类型与断链检查；B：未知字段、引用循环、非法值 | `disa_standard.cpp`、`disa_xml_namespace.cpp`、`disa_reference_graph.cpp` → 两个 parser → 原诊断字段 | `standard_rules_test.cpp`、`disa_xml_document_test.cpp` |
| 22 §4.2.1/2 Symbol/SubPart | E：名称、引用归属、多个单元；L：Purpose、Depth、Tolerance、IsHomogeneous；B：Mode | `disa_xml.cpp` → `DisaSymbolPackage` → `disa_symbol_package.cpp` → `SymbolIR`/GSYM | 属性隔离、历史字段、单元名称及等价输入测试 |
| 22 §4.2.4 与11 §4.6 几何 | E：线、圆、圆弧、矩形（含旋转）、独立三次贝塞尔；A：非圆椭圆、其他阶贝塞尔、混合圆弧/贝塞尔轮廓；B：不连续/退化/超预算 | `disa_xml.cpp` → `disa_symbol_geometry.cpp`、`disa_geometry.cpp`、`disa_symbol_ellipse.cpp` → `SymbolGraphic`/GSYM | 旋转坐标、端点、曲线误差和资源上限 |
| 22 §4.2.4 图形风格 | E：Solid/Dash/Dot/DotDash、RGBA、None/Solid填充、FillVisible；L：Phantom、斜线/网格填充、LineVisible=false、非默认Mirror | 同上 → `StrokeStyle`/`FillStyle` → 原输出语法 | 字段/枚举矩阵、椭圆风格测试；隐藏线宽置零时告警读取端可能仍显示 |
| 22 §4.2.5/6 文本与属性 | E：文字、键值、位置、对齐、可见性、字体、常规/粗体；L：未映射颜色、非默认装饰/间距/宽度、其他字重 | `DisaSymbolTextRecord`/属性 → `TextEffects`/`PropertyIR` → GSYM | 显式引脚标签位置、TopRight对齐、跨符号属性隔离 |
| 22 §4.2.8 Pin | E：Input/Output/Bidirectional/ThreeState/Passive/OpenCollector/OpenEmitter/Power/Undefined及8种图形样式；L：PinColor、Depth；B：Ground/Terminator、附件等 | `DisaPinRecord` → `PinIR` → 原 `pin` 与显式标签 `text` | 8样式逐一输出检查；Undefined不根据名称猜成未连接 |
| 23 §4.2.2.1/2 PadShape/LayerPadShape | E：单一矩形或圆，逐层 RegularPad；L：矩形历史偏移、零尺寸锡膏占位省略；B：非正铜焊盘/孔、复合形状、热焊/隔离、层形状独立旋转、无铜层 | `DisaFootprintRecordSet`保留三类形状引用 → `footprint_ir.cpp` → 既有 `gpadstack` | 单形状尺寸/位置；零锡膏共享到铜层或钻孔仍拒绝；复合、AntiPad、旋转阻断 |
| 23 §4.2.2.3/4/5 Drill/PadStack | E：SMDPad无孔、ThroughPad单个居中圆孔（含镀孔标记）；L：历史类型及通孔层推导、居中直角矩形孔转槽孔；BlindBuriedVia单孔偏移仅在0.001 mm内归零；B：多孔、更大偏移、非零孔公差、钻孔符号、异ID栈重名 | 保留DrillArray/HoleTolerance/DrillFigure → `FootprintPadStackIR` → `padstack_name`/原单位 | 槽孔宽高与直角交换、偏移上限、多孔/容差阻断；标准ThroughPad不补铜层 |
| 23 §4.1.2.3 FootprintLine | E：线段；A：绘图层圆弧和圆；L：制造层曲线、历史中心矩形、不连续组合图形逐段保留 | `footprint_geometry.cpp`复用共用几何 → `FootprintLineIR` → 原 `fp_line` | 层映射和共享圆弧误差检查 |
| 23 §4.1.2.4/5 FootprintText/FootprintAttribute | E：键值、位置、原字体尺寸及原层；L：未映射字体、隐藏与其它历史外观字段 | 现有文本记录 → `FootprintAttributeIR` → 原属性/文本语法 | 原输出合同及历史字段告警检查 |
| 23 §4.1.2.6 FootprintRegion | L：Fill/Keepout/Keepin沿用历史轮廓投影，不保留填充、禁布、限布及ProhibitedOption语义 | 区域记录 → `footprint_geometry.cpp` → 原 `fp_line` | 三种区域成功并含 DFOO_REGION_OUTLINE_ONLY 告警 |
| 未实现根类型及附件 | B：DSYM Polygon2D、Donut、NGON、EllipticArc2D、Stroke、FontSubsetting、SymbolAttachment；DFOO另含BezierCurve2D、Ellipse2D、FootprintImage等 | 根对象登记/引用检查后阻断；封装Polygon2D仅支持历史区域轮廓投影 | 未支持字段检查和原转换合同测试 |

曲线 A 规则：每条组合轮廓最多4096段；贝塞尔最多64个控制点。新曲线按0.0009 mm几何预算细分，并为四位小数舍入与浮点留余量，总轮廓误差不超过0.001 mm。椭圆沿用原有独立误差检查。达到资源/精度上限必须失败。混合曲线遵守 Curve 的声明顺序；仅根对象排列、ID拼写、命名空间前缀变化应保持等价，不能随意重排轮廓段。

### 9.3 逐字段清单

下表完整列出211项，列中的映射/默认/未映射处置仅用于兼容视图，权威模型全部保留。ThermalPad 等合法能力不再使转换失败。抽象基础类型通过具体类型继承，不是额外根输入路线。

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
| `Rectangle` | `Height`、`ID`、`Position`、`Rotation`、`Width` | `ChamferX`、`ChamferY` | `ChamferLL`、`ChamferLR`、`ChamferUL`、`ChamferUR` |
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

枚举完整取值见 `kStandardEnums`；历史别名见9.1。Layer 是字符串，权威模型保留自定义层。非法枚举/数值使用 `INVALID_DISA_ENUM`/`INVALID_DISA_NUMBER` 阻断。未知字段或属性使用 `DISA_EXTENSION_PRESERVED`；旧投影的 unsupported/target 诊断被包裹在 `DISA_NATIVE_VIEW_UNAVAILABLE` 中，并省略该源文档的整份兼容视图。禁止把旧投影的部分结果误当作完整视图，不写旁路文件。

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

**兼容回归要求：原14份 DSYM、BUSPCI、video 全部113份DSYM和943份DFOO成功转换，并保留兼容告警。** 递归验收保留相对路径、逐文件 stdout/产物哈希/诊断及目录批处理结果，比较历史符号名称、引脚、焊盘与焊盘栈关键几何；报告与产物仅写临时目录。smoke 继续检查非法输入不覆盖、不创建输出；脚本核对输入哈希、保护目录和sys.dsym状态不变，不清洗客户源文件。

独立验收使用 `scripts/verify_disa_semantics.py` 的 Expat 与独立 S-expression 读取器，与源 XML 按结构逐项比较；不依赖生产 XML 树或序列化函数。`scripts/test-disa-semantics.py` 覆盖211字段（含基类继承）、13组枚举的所有值及非法值、45根声明、5类篡改、命名空间/扩展/CDATA、孤立库对象、目录作用域、多封装及展开后的大小/深度边界。真实回归同时核对完整模型和既有关键几何。测试是有限样本，完整保留能力来自通用树编码，而非样本分支。

保留既有缺省值兼容，不强制全部 XSD minOccurs；标准正文和 XSD 不一致时不补造字段。安全、断链、重复 ID、已声明字段类型/最大次数仍校验；未知扩展只保证结构和数据保留，不推断其应用含义。整批转换通过后才进入写盘；不承诺所有 IO 故障下的事务回滚。实际编辑器适配另行进行。

## 10. 完整语义读取协议 v1

成功合同：**完整模型可按协议读取，所有源语义得到保留**。GSYM 根 `gsch_symbol_lib`、GFTP 根 `footprint`、后缀、CLI 和 stdout 2.0 不变，在根中增加唯一的 `disa_semantics`。示例（兼容节点省略）：

```lisp
(gsch_symbol_lib
  (version 20211014)
  (disa_semantics
    (version 1) (authority full)
    (units (length mm) (angle rad)) (coordinates disa-2025)
    (document (scope 1) (source "part.dsym") (kind dsym)
      (standard "T/DISA 4001.22-2025") (native_view absent) (focus "s")
      (model
        (element "root"
          (attributes ("xmlns" "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage"))
          (children
            (element "Symbol" (attributes) (children
              (element "ID" (attributes) (children (text "s")))
              (element "Name" (attributes) (children (text "R")))))))))))
```

### 10.1 结构与作用域

| 节点 | 必须遵守的规则 |
| --- | --- |
| `disa_semantics` | 每份文件恰好一个；仅支持 `version 1`、`authority full`；未知协议版本必须拒绝语义消费 |
| `document` | 每份源文件一个，按输入顺序排列；`scope` 从1连续编号，仅在当前输出文件内有效；`source` 是源文件名，不是定位外部数据的路径 |
| `kind` / `standard` | `dsym` / `T/DISA 4001.22-2025` 或 `dfoo` / `T/DISA 4001.23-2025`；这是解释基线，源内的版本字段仍原样保留 |
| `native_view` | `legacy` 表示旧兼容视图可用（可能近似）；`absent` 表示仅有完整模型和文件外壳；诊断说明原因 |
| `focus` | DSYM 列出本源文档所有 Symbol ID；GFTP 恰好一个当前 Footprint ID。其它封装、共享库对象仍留在 model，不能按 focus 裁剪 |
| `model` | 恰好一个源 XML 根 element。所有对象、未引用库对象及扩展都保留；源文件之间不合并 ID，不用名称代替 ID |
| `element` | `(element "限定名" (attributes ("限定属性名" "值") ...) (children ...))`；属性及子节点按原始顺序保存，重复字段不合并 |
| `text` | `(text "值")`；保留原始数值文本、空白及实体解码后的内容，不经过浮点数或舍入；CDATA 和相邻文本合并；注释、XML声明不属于模型语义 |

缺省字段是没有该 element；空字段是存在 element 且 children 为空；显式 `0`、`false`、空白等仍是 text，不互相替代。不承诺字节级 XML 复原。字符串使用 UTF-8，转义为 `\"`、`\\`、`\n`、`\r`、`\t`，其余 ASCII 控制字节使用 `\xHH`；合法 XML 字符限制仍适用。

名称保留 XML 前缀；读取器用当前及祖先 `xmlns`/`xmlns:prefix` 解析展开名称。默认命名空间只作用于元素，不作用于无前缀属性；`xml` 前缀按 XML 固定 URI 处理。ID 与 IDREF 根据字段类型识别，解析时按 XML 空白折叠规则取值，但模型 text 不改写；引用只能指向同一个 document 中的对象。未知扩展的引用含义由扩展定义，读取器不能猜测或默默丢弃。

### 10.2 单位、坐标与消费顺序

1. 先检查版本和 authority，按 document 建立 ID 索引，解析引用和 focus。重复 ID、断链、错误作用域或未知协议必须报告错误。
2. 标准长度为 mm、角度为 rad；`coordinates disa-2025` 表示 model 保留 DISA 原坐标、方向、旋转与镜像参数。模型中不执行 Y 翻转、不转整数制造单位、不展开曲线或重定位矩形。字段的局部坐标/变换顺序由对应 DISA 类型解释，不能套用旁边兼容节点的单位或位置。
3. 读取器识别完整模型后只从模型构造对象，禁止再用兼容节点创建第二份对象、覆盖模型值或填入旧投影缺省值。GSYM 目录中同名符号亦按 `(scope, ID)` 区分。
4. 保留未知 element/属性/text，列出未知语义路径并将相关应用能力标为未支持。转换 warning 为 `DISA_EXTENSION_PRESERVED`，独立读取器返回 `unknownSemantics`；结构核对成功不表示应用已理解扩展。旧编辑器不理解本协议时最多使用兼容视图，不能声称完整使用。
5. 附件 BLOB 按值保留；源内若仅保存外部 URI，则保留 URI，不自动访问或下载附件。读取器展示、执行或访问附件需要其自己的安全策略。

### 10.3 预算与验证

源 XML 沿用每份 5 MiB、128 层及节点/属性预算，目录读取沿用 CLI 总量限制。完整输出按结构展开后设置每文件及每次转换总量 256 MiB、S-expression 288 层；生产回读 token 和 atom 预算由受限输出字节数确定，不套用外部 S-expression 原来的5 MiB/128层默认限制。超限阻断，不能截断模型。多封装复制完整源图的字节数计入总量；这是显式资源边界。

`symbolCount` / `footprintCount` 统计当前导出对象；旧 `padCount` / `graphicCount` 仍统计已生成的兼容视图，视图缺失时为0，不可用这些指标判定模型中是否存在焊盘或图形。

```bash
python scripts/verify_disa_semantics.py part.gsym part.dsym
python scripts/verify_disa_semantics.py merged.gsym a.dsym b.dsym
python scripts/verify_disa_semantics.py multi__fp_2.gftp multi.dfoo
python scripts/test-disa-semantics.py <fresh-build-dir>/disa-converter
```

回读器比较元素、属性、全部文本、顺序和引用值，检查协议元数据及 focus；主动删字段、篡改数值/属性/引用或改变顺序均失败。它只做本地独立验收，不向 CLI 增加 GSYM/GFTP 输入、反向 XML 或旁路文件。
