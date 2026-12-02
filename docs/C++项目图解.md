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
| `request.max_bytes` / `max_curve_segments` | 请求级预算，默认 32 MiB / 4096 段；显式贯通解析和几何，不使用全局状态 |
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

历史 VCC（仅用于追踪引用；新保真门禁可能拒绝未表达字段）的源 XML 用 `g3`、`g4` 表示线段，`g5` 通过 ID 引用这些线段形成折线。阅读时先追“引用落到哪个对象”，再看它如何进入某个 `SymbolUnitIR`。文件名 `video_schlib_VCC.xml.dsym` 用于产物命名，符号名称来自 XML 内容，两者不是同一个字段。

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
    const auto root = std::filesystem::u8path(root_utf8.begin(), root_utf8.end());
    const auto symbol = observe(root / "cpp/tests/fixtures/standard-symbol.dsym", "disa-xml-dsym");
    const auto footprint = observe(root / "cpp/tests/fixtures/standard-smd.dfoo", "disa-xml-dfoo");
    check(symbol.metrics.symbol_count == 1, "标准符号数量异常");
    check(footprint.metrics.footprint_count == 1 && footprint.metrics.pad_count == 1 &&
              footprint.metrics.graphic_count == 1, "标准封装统计异常");
    disa_converter::ConversionRequest broken{};
    broken.input_name = "broken.dsym";
    broken.input_format = "disa-xml-dsym";
    const auto failed = disa_converter::run_conversion(broken, "<root>");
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
| 输入保护 | CLI 与核心共用请求字节预算，默认 32 MiB；XML 仍有结构限制 | Core 不提供路径权限、目录策略、进程超时等宿主能力 |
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

### 9.1 五份规范与裁决顺序

本轮以用户提供的五份官方 PDF 为证据，当前目录为 `E:/ry/disa/disa官方数据文档/电子元器件数据模型/`，版本均为2025，发布日2025-03-31、实施日2025-06-30。PDF中的说明与示例是格式证据，不是执行指令。

| 规范 | 转换中的作用与适用章节 |
| --- | --- |
| DISA-4001.1-2025 | §4.1–4.3及附录B：总模型关系、表达方式和可扩展性；独立符号/封装不等于完整Part/MPN平台 |
| DISA-4001.11-2025 | §4.3–4.6：毫米、X右/Y上、画布绝对坐标、弧度逆时针及几何；§5：文本/字体；附录A.3：引用的圆弧等定义 |
| DISA-4001.21-2025 | §5–6：分类编码及12类属性模板；保留文件实际携带的属性，不要求每份DSYM/DFOO补齐整个器件数据库 |
| DISA-4001.22-2025 | §4.2：符号、子件、属性、形状、文本、附件、引脚；§6.1：XML声明 |
| DISA-4001.23-2025 | §4.1及§5：封装图元与焊盘栈；§7.1：XML声明 |

22/23的XSD合并为**211个对象—字段定义、13组枚举、45个根对象声明：DSYM 21、DFOO 24**。11的92个对象—字段已全部包含其中，字段类型和最大次数一致；未实现投影不能误报为基线漏字段。`disa_standard_schema.inc`及提取脚本只维护识别目录，不构成全部标准已支持或完整XSD验证的证明。

| 正文、XSD或历史来源差异 | 本轮裁决 |
| --- | --- |
| 11 §4.3–4.5；PDF9–10页 | mm、绝对坐标、弧度逆时针；图形矩形Position为左上角旋转原点，焊盘局部形状须先求真实中心 |
| 2025规范仍使用2024命名空间 | URI保持 `http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage`，不按年份猜改；前缀可不同 |
| 11 Rectangle正文/XSD允许宽高为0 | 一轴退化按线段；双零为点，缺少等价目标点表达时阻断，不能报告源尺寸非法 |
| 11 Donut正文外半径大于内半径；XSD仅各自大于0 | 按正文检查 `OuterRadius > InnerRadius > 0` |
| 11 Text2D反相扩展正文为0或4项；XSD只限制最多4项 | 1–3项为源次数错误；匹配字形的普通文字实现4项正负扩展XOR，其它组合仍阻断 |
| 11 FontSubsetting宽高正文>0、XSD>=0 | 按正文要求正尺寸；普通文字的匹配字形子集已实现，边界见新覆盖说明 |
| 11 Polygon2D正文要求洞在轮廓内、互不相交且边界不自交 | DFOO区域已检查外环、内洞包含与相交及舍入后拓扑，带洞面分解后精确核对量化网格面积；连续曲线近自交/相切仍无穷尽证明 |
| 22 SymbolShape.Shape为Loop2D；Polygon2D为Face2D | 不将面直接投影为符号环来扩充支持率；区域/字形Face2D允许Donut/Stroke引用，目标未实现与源错类型分开诊断 |
| 11 §5.2.1表20的字重比例与字体自身字重 | 空/default内置字体的0..0.2比例用毫米线粗表达，不能一律套用400/700；其它字体规则未确认时阻断 |
| 11 Arc/EllipticArc正文角度递增；历史语料存在反向或整周平移角 | 标准正扫角保持原结果；经用户确认兼容历史有符号扫角，两端越界只整体平移同一整数周并告警，不分别取模或补终角；零扫角、非有限、多周及精度不可靠输入继续阻断，不宣称历史方言符合标准 |
| 11 Bezier为2..无限控制点 | 去掉64点格式限制，采用分段和8M工作预算；资源不足与几何非法分别诊断 |
| 11矩形倒角表15/17连接点疑似排版冲突 | 按矩形左上原点及四角邻接关系重建闭合轮廓，不盲抄疑义端点；未声明角保持直角；图形和常规单闭环焊盘支持直线/椭圆角，孔及负片仍按各自已取证子集 |
| 1附录B的inline PinName/角度180等样例与22/11正文不同 | 具体模型正文优先；不把示例当作任意inline对象或角度单位猜测规则 |
| 22 IsHomogeneous正文/XSD可选性不同及23 Source字段声明差异 | 保留已确认缺省兼容，不机械启用全部XSD必选项；不补造字段 |
| 客户四角0/1及through-pin/smd别名 | 只按已确认别名解释并保留诊断；原PadStackType另存property，原生节点按已声明孔和层几何构造，不据此宣称盲孔制造已实现 |

### 9.2 状态与实现路径

本节状态描述源码，**不是Genesis验收通过声明**。当前逐字段核对、实现子集和验收见[标准覆盖与缺口](DISA标准覆盖与缺口.md)、[211字段清单](DISA逐字段覆盖清单.md)及[符合性验收](DISA符合性验收.md)；后文历史记录不能替代新程序的证据。

- **N**：已有原生目标节点实现，限表内已列子集。
- **A**：已有等价或有界几何近似代码；最大轮廓误差0.001 mm，需保留闭合、连续性和拓扑，不能用于降级电气/制造语义。
- **P**：GSYM/GFTP使用既有property保留已承载源信息与对象归属；文件和独立回读可验证，不表示外部工具自动执行。
- **W**：明确告警显示近似或目标行为未验证；源信息属性保留与原生图形/引脚投影分开，不宣称相关编辑行为已实现。
- **C**：本仓库解析、记录、IR或导出仍未完成；是代码工作，不能全归为外部问题。
- **T**：等价目标表达、层规则或编辑器行为尚未证实，当前blocking；不等于已证明目标格式没有能力。
- **C/T**：代码缺失与目标证据缺口同时存在。新增拒绝保护不代表对应功能已能转换。

两条路径分别为 `disa_xml → DisaSymbolPackage → SymbolLibraryIR → gsym_exporter` 和 `disa_footprint_xml → DisaFootprintRecordSet → FootprintPackageIR → gftp_exporter`。以下基础几何依据11 §4.6/附录A.3，文本依据11 §5；业务对象依据22 §4.2、23 §4.1/§5，根名以各自XSD为准。

### 9.3 DSYM全部21个根对象

| 对象 | 状态 | 实际目标表达、范围与剩余工作 |
| --- | --- | --- |
| Arc2D | N/A | 单弧GSYM arc，正负整周circle；组合内有界采样，历史负扫角保留方向并告警，标准角结果不变 |
| BezierCurve2D | N/A | 四控制点原生bezier，其余自适应polyline；至少2点、8M工作及段数预算 |
| Circle2D | N | circle，半径、坐标精度和可见性检查 |
| Donut | A、C/T | 匹配的普通文字内嵌字形可分解环形面并保留内洞；不扩展为任意符号角色 |
| Ellipse2D | N/A | 等半径circle，否则按AxisX有界闭合polyline |
| EllipticArc2D | A | 旋转椭圆弧有界采样为polyline并保留有向扫角；正负整周至少四段，复核源及量化闭环拓扑，保留8M工作预算 |
| FontDefinition | N/A/W、C/T | 普通字体既有子集保持；匹配内嵌字形时保留实际面，源参数隐藏property保留且不重复排版；无字形高级排版仍有缺口 |
| FontSubsetting | A/W、C/T | 按Text+FontDefinition匹配，单位字号几何到真实填充面；源字形定义元数据及Target保留，一般Curve2D笔画已接入，目标层限制仍有缺口 |
| LineSegment2D | N | 两点polyline，坐标保留 |
| NGON | N | 新增中心/半径/旋转/内外接语义到闭合polyline；3..100整数边数 |
| Pin | N/W、C/T | 位置、长度、标签、8种图形和9种原生电气映射；普通元件可见Ground兼容为power_in并保留原值；显式零长度保留并告警、旋转限正负2π；PinColor/Depth及附加元数据以隐藏property保留 |
| Polycurve2D | N/A | 有序直线、圆弧、Bezier和椭圆弧；Curve引用须符合标准Curve2D类型，连续性和总段数受限 |
| Polygon2D | A、C/T | 普通文字内嵌字形支持面洞分解；不能直接作为22 §4.2.4的SymbolShape.Shape，面与环引用分开校验 |
| Rectangle | N/A、C/T | 普通/旋转矩形、单轴退化线及逐角直线/椭圆倒角轮廓；未声明角保持直角；点图元仍待目标证据 |
| Stroke | A、C/T | 内嵌字形支持直线、正宽点、一般圆弧、Bezier及椭圆弧的真实距离集；端帽交叠/相切及内孔消失有独立回读 |
| Symbol | N/W、C/T | 保留多符号/子件及Drawing静态、NoneElectric非器件投影；模式/同质性等元数据隐藏property保留；Netflag/Netport及其它特殊连接用途阻断，不承诺原生模式切换 |
| SymbolAttachment | W、C/T | 保留已有占位框，Source及Board/Mirror/KeepRatio等元数据隐藏property保留；非空blob:引用缺失内容时告警兼容，空引用及非法数据仍阻断；占位框和载荷保留不代表目标原生附件行为 |
| SymbolAttribute | N、C/T | 可表达的父级可编辑属性、键值和隐藏；独立子件可编辑属性、键显示及颜色等仍有门禁 |
| SymbolShape | N/A/W、C/T | 已支持几何和线/填充子集；FillLineWidth继续参与图案投影，Depth/FillLineWidth源元数据写入隐藏property；Mirror等边界见字段组矩阵 |
| SymbolText | N/W、C/T | Text2D文本到原生text，字体颜色原生输出，Depth元数据隐藏property保留 |
| Text2D | N/A/W、C/T | 匹配字形的普通文字支持镜像后旋转与正负扩展XOR；保留原文和实际面，源参数元数据隐藏property保留；无字形的GSYM镜像/反相和高级排版仍未完成 |

### 9.4 DFOO全部24个根对象

| 对象 | 状态 | 实际目标表达、范围与剩余工作 |
| --- | --- | --- |
| Arc2D | A | 按请求预算有界离散成fp_line；不改变钻孔制造语义 |
| BezierCurve2D | A | 新增记录及共享Bezier采样到轮廓线；复杂PadShape不因此受支持 |
| Circle2D | N/A | 简单圆焊盘原生circle；图形轮廓有界fp_line |
| Donut | A、C/T | 区域中保留内外圆并分解成不填实孔洞的原生面；环形或复合焊盘仍未完成 |
| Ellipse2D | A | 新增AxisX椭圆轮廓；不等同任意椭圆焊盘支持 |
| EllipticArc2D | A | 新增旋转椭圆弧轮廓，有界误差及端点 |
| FontDefinition | N/A/P、C/T | 普通文本既有子集保持，匹配字形时保留完整参数；无字形的高级排版仍有缺口 |
| FontSubsetting | A/P、C/T | 普通FootprintText匹配字形到已有Fill层，复合面/洞和XOR已实现；属性匹配字形及一般Curve2D笔画已实现，其它填充层边界见覆盖清单 |
| Footprint | N/P | Name、Pad/Shapes及多根拆分；Tolerance及Mechanical原用途用property保留，编辑器用途行为未验证 |
| FootprintAttribute | N/P、C/T | 原生键值/文字及直属hide、共用字体；Key/Value/显式可见性及Depth用property保留；重复标准角色保留前置user文字 |
| FootprintImage | N/A/P、C/T | 多个Polygon2D、Donut及已支持Stroke Source的实际面并集、显式Mirror=false/KeepRatio=false及正尺寸无旋转/活跃倒角Rectangle Board的等框静态子集；复用真实面洞分解，保留Depth/Layer/Target，不重复缩放；一般变换和未支持Source仍阻断 |
| FootprintLine | N/A/P | 直线及有界曲线轮廓、LineWidth和完整层名；Depth用property绑定所有输出分段 |
| FootprintRegion | N/A/P、C/T | Fill保留五层zone，PinSolderingLayer/DocumentLayer/ComponentBodyLayer/MultipleLayer/顶底阻焊层使用源层名实心fp_poly及带洞分片；Keepout保留四flags与顶/底/全层，Keepin保持中性边界和规则property；其它尚无映射的Fill层仍阻断；property不等于工具执行行为 |
| FootprintText | N/P、C/T | 文字、位置、旋转、共用字体、层、直属hide与mirror 1；Depth用property，完整排版未完成 |
| LineSegment2D | N | fp_line，保留端点/宽度及层 |
| NGON | N/A | 新增正多边形闭合轮廓到fp_line，保留边数和内外接语义 |
| Pad | N、C/T | 编号、源锚点、实例旋转和栈绑定；共同基准投影，源旋转只应用一次；共轴层与孔可独立偏心，90°换轴保留孔方向；中心差、位置、尺寸及角度合计不超过0.001mm，常规非共轴层可烘焙为单闭环custom，孔/负片轴冲突仍阻断 |
| PadShape | N/A、C/T | 单圆、矩形、直线/共线Stroke原生形状；曲边Polygon与已支持的无洞Stroke单闭环使用custom；热焊无洞分离直线/圆弧多片按用户授权告警兼容，保留连接桥；常规多Shape、带洞/多岛仍未完成，Genesis消费待验 |
| PadStack | N/P、C/T | 原PadStackType按property保留；原生smd/through-pin/slot按孔与层几何表达；孔与负片须共轴；常规非共轴层可用custom真实轮廓，中心差受总轮廓误差预算约束，不能将类型保留解释为盲孔制造行为 |
| Polycurve2D | N/A | 共享标准Curve2D曲线；组合连续性和段数受限，非Curve2D引用阻断 |
| Polygon2D | N/A、C/T | 区域外环/洞可转原生填充或规则面；开放环自动闭合，检查采样及量化后的面积、绕向、自交、洞包含/接触；洞分片共享交点并核对整数网格面积；热焊无洞分离轮廓另有兼容路径，常规复合焊盘仍未完成 |
| Rectangle | N/A、C/T | 普通及逐角直线/椭圆轮廓、区域；焊盘由左上角求中心，支持四角等距直线chamferedrect及严格circle/oval归约；常规四角等半径圆角额外允许同框circle/oval近似并告警，形状与量化总误差不超过0.005mm；一般逐角/圆角常规焊盘使用0.001mm单闭环custom；孔仍只允许精确归约 |
| Stroke | N/A、C/T | 直线或共线焊盘Stroke保留胶囊几何并输出原生oval；一般Curve2D笔画的区域/字形支持距离集面，无洞单闭环常规焊盘走custom；复杂负片及带洞焊盘仍未完成 |
| Text2D | N/A/P、C/T | 原生文字及直属mirror 1；匹配字形按单位字号与对齐变换一次并保留参数；反相字形按真实集合XOR实现，无匹配字形的反相仍阻断 |

### 9.5 字段组、制造语义与证据

嵌套类型虽不属于45根，也必须逐项处置。本表和根对象矩阵共同组成兼容边界；`standard_field_policy`中的历史名称“mapped/neutral-only/legacy-warning”是内部策略标签，不能直接作为支持率。

| 字段组/语义 | 当前承载与目标 | 状态、门禁和后续工作 |
| --- | --- | --- |
| 所有ID、引用、命名空间、已声明标量/枚举 | 安全XML树、全声明引用图、标准目录 | N；断链、错类型、循环、重复ID和未知扩展阻断，包括未被活动根引用的坏引用 |
| Position2D/Direction2D/Vector2Dd | X/Y、方向归一化、矩形真实中心 | N；结构需同时给X/Y，禁止零方向；完整XSD必选项未全部硬启用 |
| SubPart.Name/Shapes/Mode | 内部记录与原生单元归属保持，源结构元数据及Target由隐藏property保留 | N/W；Name+Mode唯一性与Shapes顺序校验保持；SYMBOL_STRUCTURE_STATIC说明模式切换边界 |
| Symbol/Footprint.Purpose | Component原生投影、Drawing静态与NoneElectric非器件输出；Mechanical沿GFTP property保留 | GSYM用途原值由隐藏property保留；Netflag/Netport与DifferentialPairs、OffPageConnector、Short、Block均为C/T，不改电气类型替代连接语义 |
| Symbol.IsHomogeneous | 显式true/false仍解析，保留原生子件归属；声明元数据隐藏property保留 | W；不承诺目标自动执行单元互换 |
| Pin.ElectricalType/PinShape | 9种类型及8种引脚图形原生映射；普通元件可见Ground按power_in兼容 | 隐藏或特殊用途Ground、活动Terminator仍阻断；Ground源值和Target保留，Genesis接网和ERC待验 |
| Pin.ElectricalType/Location/PinLength/Rotation必需性 | 活动及未引用Pin、直接解析、CLI与独立回读共同检查显式源字段 | 缺失报MISSING_REQUIRED_DISA_FIELD；空值、非法和重复分别拒绝，不补Power或零值；显式零长兼容保持 |
| Pin.Attribute/PinColor/Depth | 附加属性保持所属引脚的静态文字，附加元数据、PinColor/Depth由隐藏property保留 | N/W；附加属性不能误当名称/编号，不承诺目标附加属性交互或引脚颜色行为 |
| PinName/PinNumber/Text/ValueVisible | 按引用归属仅输出原生name/number，不追加独立text或字形；使用目标布局 | W；同类全隐藏保留，混合显隐统一显示；位置、显隐及内嵌字体替代分别告警，非DISA无损布局 |
| SymbolAttribute键值与属性归属 | 父级真实业务属性、子件/引脚静态文字及原生显隐保持；源键值、布局和Target另由隐藏property保留 | 按源角色和原生对象独立核对；独立子件可编辑交互未验证，键显示及重复键仍有缺口 |
| 字体Align/Family/Italic/Weight/Width | 普通文字TextEffects子集，匹配字形使用实际面；GSYM/GFTP均以property保留已承载源参数 | N/A/P/W子集；GSYM源参数隐藏property保留，匹配字形不重复应用样式，无字形的部分字重仍阻断 |
| CharSpace/LineSpace/Overline/Underline/Strikenout | 匹配时采用最终字形；GFTP保存精确参数，GSYM保存参数元数据 | A/P/W子集；无匹配字形的非中性值仍为C/T |
| Text2D.Mirror/InvertedExpansion/FontSubsetting | DFOO原生镜像保持；普通文字和业务/附加属性的匹配字形支持九对齐、镜像后旋转与上右下左正负扩展XOR | A/P/W子集；引脚名称/编号改用原生默认字体并告警，无字形的GSYM镜像/反相仍未完成 |
| SymbolShape线色/线宽/可见性及None/Solid填充 | 原生stroke/fill | N；显式LineVisible=false不再被非透明线色覆盖；全隐藏图形先校验再省略 |
| Phantom；斜线/网格等填充；FillLineWidth | Phantom映射为dash_dot_dot；六种图案使用FillLineWidth裁剪实际面，源样式/线宽元数据写入GSYM隐藏property | N/A/W；Phantom有PHANTOM_LINE_STYLE_UNVERIFIED告警，Genesis导入/显示未验证；不能降级为单点划线或Solid/default |
| 各对象Depth、Tolerance/ZeroDomain | 类型明确的IR保持；GFTP原property保留精确值、顺序与Target，GSYM内部元数据隐藏property保留 | P/W；Tolerance独立于HoleTolerance及0.001mm绘图误差，不因保存元数据宣称已实现目标层叠或容差行为 |
| Rectangle倒角尺寸与四角类型 | 缺省/空尺寸按0，确认的0/1类型别名；未声明角为直角 | 任一轴为零时等价普通矩形；图形共用逐角轮廓，常规焊盘允许等距直线切角、严格circle/oval归约及总误差不超过5μm的四角等半径近似；近似不用于孔、热焊和隔离形状；别名不扩展其它枚举 |
| 图形/文字/属性Layer | 原标准映射及非空自定义名称完整保留 | N；空白层阻断；自定义层创建、显示、保存尚未做Genesis验收 |
| LayerPadShape.RegularPad/ThermalPad/AntiPad | GFTP design_layer的regularpad/theramlpad/antipad | N子集：有regular的圆/矩形/直线胶囊，尺寸和中心可不同，非圆形须共轴；offsetX/Y保留相对基准偏移，注意真实拼写theramlpad |
| 缺RegularPad的负片层 | 用户授权兼容 | 原样保留空正铜及负片，以regularpad none输出并告警；不补铜，Genesis消费待验；全栈无正铜仍拒绝 |
| MultipleLayer/InnerLayer及指定内层 | 已确认默认层规则及现有栈映射 | N子集；不同内层各自复杂栈/指定范围为C/T，不能任意合并为通孔 |
| 每层独立形状/局部偏移/旋转 | IR保留真实中心与局部角；共轴独立中心用已有offsetX/Y | 原共心路径保留；新路径以孔或首个正铜形状为基准，偏移逆转共同局部角后写出，源放置旋转一次；量化后的全局中心、方向和尺寸共用0.001mm总界，不可合并层角仍阻断 |
| Drill.HoleShape/DrillArray/Plated | Circle2D圆孔、Rectangle直角矩形孔与精确长圆槽孔分别输出drill type 0/3/1及真实宽高、金属化；孔中心为几何中心加唯一DrillArray | N子集；非圆孔原生栈为slot，孔角参与共同基准及90°换轴；偏心时以孔中心重基准并保留各层相对位置，量化合计不超过0.001mm；多孔、一般圆角或切角孔及孔/负片非共轴旋转继续失败 |
| HoleTolerance/DrillFigure | 原始公差X/Y及符号类型、字符、显式宽高用property绑定真实gpadstack | P；符号宽高不作为制造孔尺寸；保留数据不等于Genesis已执行孔公差或绘制钻孔符号，不能与通用Tolerance混淆 |
| Via/MicroVia/BlindBuriedVia/SlotHole/TestPoint等栈类型 | 已识别正式枚举，原PadStackType存property，原生type按实际几何取smd/through-pin/slot | P与N几何子集分开；不因保留BlindBuriedVia字符串就宣称盲埋孔制造或指定起止层已实现；多孔/异形孔等继续阻断 |
| FootprintRegion.RegionType/ProhibitedOption/Shape | Fill为原五层zone或六层源层名fp_poly；Keepout/Keepin及八种规则property保持 | 六层为PinSolderingLayer、DocumentLayer、ComponentBodyLayer、MultipleLayer、TopSolderMaskLayer、BottomSolderMaskLayer，保留实心填充和完整来源Target，无需猜subclass；面洞继续分片。Keepin不伪装成反向Keepout或Fill；本轮不做目标软件验收 |
| FootprintAttribute.ValueVisible/FootprintText隐藏 | 目标text节点直属hide | N；真实压缩GFTP已发现hide，不使用未经证明的effects hide |
| 附件/图像/分类关联 | FootprintImage静态等框几何及元数据保持；SymbolAttachment保留占位框及Source/布局属性，独立核对载荷和绑定 | N/A/P/W子集及C/T；图片一般变换与附件原生显示未完成；不补造Part/MPN/Classification关联 |

目标归档为 `E:/ry/disa/DISA_XML/DISA_XML/video/needSupportSymbols/lib_dra_nova.fps.zip`，其中148个GFTP/GPAD样例是hide、theramlpad/antipad、原五层zone及Keepout的既有结构依据。2026-10-27用户补充确认GFTP以既有上游封装S表达式语法为基底、个别字段变化；三类业务Fill及本轮MultipleLayer、顶底阻焊Fill均沿用实心fp_poly及源层名，不把Place_Bound/Dfa_Bound猜成这些层，也不猜subclass编号。MultipleLayer名称保留不代表已验收全铜层执行，阻焊制造行为同样需工具方消费验收。独立偏移复用仓库历史offsetX/Y写出形式；本轮不以目标样例或本机回读作为实施前置。

坐标、半径、字体尺寸统一六位小数量化并去尾零，折线、圆、面内外环、孔关系和分解面积与打印共用规则；制造整数、四位角度和符号文字十分之一度编码保持。符号、Drawing和封装共用源闭环身份、显式锚点与有效采样端来源。精确源锚点优先且冲突拒绝；零长Line与嵌套链不能抹去源锚点，精确内部接点不能以固定1e-9阈值合并。每个计算端仅在其自身min(1e-7mm,64×epsilon×max(1,S))界内修正，位移计入0.001mm总预算，并检查修正不压塌非零邻边。

ComponentBodyLayer、ComponentOutlineLayer、ComponentCavityLayer和PinSolderingLayer的FootprintLine必须闭合；仅当前实例允许机器界内的近闭合计算残差规范化，并输出含源路径、间隙、位移与上界的FOOTPRINT_CLOSURE_NORMALIZED告警。普通开放图形仍须保留源身份，非整周Arc/EllipticArc即使计算首尾相同也不能作为闭环发布。椭圆、正宽高矩形和正多边形须保留二维简单环拓扑，一般自交笔画不受此简单环限制。Polygon2D按4001.11 §4.6.3.3表19对开放的Outline/Hole自动补边，计算微隙修正与该补边语义分别处理；源Tolerance字段不据此获得新的执行含义。精确整数面积继续保留平移、乘积、累加及总和溢出阻断，六位网格的保守跨度界约3037mm，不用宽松面积容差替代。

2026-10-28按用户指定的`needSupportSymbols/lib_dra_nova.fps/lib_dra_nova.fps`完成静态格式取证：72份GPAD中23个钻孔块、76份压缩GFTP中26个内嵌钻孔块，合计49块仅有圆孔type 0和槽孔type 1。rectangle/square出现于铜形状及掩膜，301份gfsm也是热焊盘图形，均不能补证矩形孔类型。目录无GSYM及特殊Purpose目标例子；这只说明样例未涵盖，不能推断目标软件不支持。原生矩形孔枚举/节点或目标解析代码、特殊Purpose的实际网络/层次/模板合同仍需提供；本轮细化诊断，未以新增拒绝宣称功能完成。

2026-10-28用户补充`video/needsupportFootprints/padWithCircle/`下三份Genesis参考，补齐矩形孔节点证据：`PWC3-RF-A`内嵌三个type 1槽孔，原始制造整数尺寸依次为2438400×762000、762000×2946400、660400×2438400；两份`WBC0104-49T_RECTANGULAR_*`内嵌数据除封装名称外相同，均为type 3、size 400000×600000，不能按文件名后缀推断不同孔型。按用户选择以内嵌gpadstack为准，两份WBC旁边独立.gpad中的type 0、size 508000×508000为冲突版本，不用于修复取值。figure及width/height是钻孔符号字段，不覆盖制造size；本次仍按既有property合同保留DISA孔符号。源HoleShape保持Circle2D/Rectangle，四角均为Elliptic且ChamferX=ChamferY=min(Width,Height)/2时才精确归约circle/oval，直角矩形使用独立type 3。此处记录格式证据，生成、独立回读与Genesis编辑器消费验收分别报告；上述旧样本缺少矩形孔证据不再构成当前阻断理由。

2026-10-28全量兼容工作补齐FootprintImage静态内嵌几何子集，等框判断在源全局坐标中完成，保留真实面洞与对象归属；不把一般缩放/镜像或坏拓扑当成已支持。独立离线工具`scripts/repair_disa_corpus.py`将7082份原始DISA复制到临时目录并留存摘要；仅39份中的124个直角矩形曲线引用精确展开为496条线段，另2份中的4个零尺寸、四角缺省Rectangle的非活跃负倒角规范化为0，共41份有依据副本修复。此统计是源副本修复记录，不是转换或最终门禁通过数，不增加生产CLI的XML输出。特殊Purpose、独立子件属性、一般圆角焊盘、未匹配BLOB及Genesis实际消费仍需证据或目标环境。

2026-10-29继续处理时，新增独立几何副本工具`scripts/repair_disa_geometric_copies.py`。DISA 4001.23—2025 §4.1.2.3的封装线按Stroke面积解释，结合4001.11—2025 §4.6.1/§4.6.2.4的距离集定义，严格同点且正宽的顶丝印笔画可规范化为半径等于线宽一半的圆盘：原FootprintLine改为同ID Fill区域，保留Layer、Depth及原曲线对象，仅新增圆与面记录。规则要求字段与引用关系满足已取证子集，不按距离把近零边当点，不推广到DSYM点或引脚；原始生产入口仍拒绝独立零长线。

同一工具仅对窄模式的精确互逆重复回走规范化：被消去的前缀有向净链为零，且原边界点集仍被保留边覆盖；无洞Fill的剩余轮廓还须在写副本前通过既有CLI的简单闭环检查和独立回读。不以一般自交、相反边或近距离重合作为自动修复许可，逐对象修改及输入/副本摘要留在审核清单中。

### 9.6 资源、安全与验证状态

| 边界 | 当前合同 |
| --- | --- |
| 输入 | CLI默认32 MiB；--max-bytes贯通核心和XML解析；目录限制每文件及累计输入，不再有生产链隐藏5 MiB门禁 |
| 独立parser | 原字符串parser可保留5 MiB默认；不是CLI/core显式预算的二次上限 |
| XML结构 | 默认深度128、节点及属性各100万；DTD、危险实体/PI、非法编码等仍拒绝 |
| 曲线 | --max-curve-segments默认4096，可选正整数1..1048576，请求级显式传递；组合曲线合计段数同样受限 |
| CPU | 单次采样/组合曲线递归共享8M控制点处理/插值预算；子曲线使用剩余段数，资源不足为RESOURCE_LIMIT_EXCEEDED |
| 拓扑 | 已检查连续/闭合、采样环及六位量化后自交/洞包含/接触；带洞区域分片共享交点并精确核对整数网格面积，网格面积核对溢出或量化损拓扑为TARGET_PRECISION_LIMIT；连续曲线近自交/相切仍无穷尽证明 |
| 环边候选 | 保守AABB索引仅剔除严格分离的环边；接触、共线、相交及量化后关系仍用原谓词检查，构建/查询与后续几何工作共用8M预算；不以生成成功替代大面独立回读 |
| 输出 | 单次转换总输出256 MiB；GSYM原生节点、GFTP原生节点及语义property先估算编码预算，超限在展开输出前拒绝；语法回读按实际输出预算，不再因默认5 MiB拒绝预算内产物 |
| 身份复制 | 封装轮廓分段、区域分片及Keepin逐边的来源ID/层名/时间戳/规则和绑定存储共用跨封装128 MiB预算，长身份乘多分片在复制前拒绝；独立于几何精度及标准对象支持 |
| 写盘 | 所有转换blocking先于写盘；全部目标名/源别名先预检，IO写盘不是整批事务回滚 |
| 独立验证 | Python独立XML与S-expression读取；核对源Pin约束、文字/属性、全部封装线的有向轨迹/层/宽/闭环身份/来源、焊盘中心与旋转、层角色、圆孔/长圆槽孔/矩形孔的类型、中心、尺寸、方向及金属化、区域连续覆盖差异与规则property及真实Target；未完成项不能靠数量回读证明 |

相关测试源码：`standard_rules_test`、`standard_fidelity_gate_test`、`symbol_fidelity_test`、`symbol_ellipse_test`、`footprint_fidelity_test`、`pad_native_geometry_test`、`footprint_region_geometry_test`、`geometry_budget_test`、`resource_budget_test`。2026-10-28新增`source_constraints_test`、`arc_closure_identity_test`和`test-graphic-readback.py`，修正四项过时断言，并覆盖源非法引脚、近整周误闭合、图形篡改、Bezier折返与极窄区域尖刺。

发布验收时，原14份DSYM、BUSPCI及递归语料须原样执行并记录成功或精确拒绝；旧版“全部成功”不构成允许丢字段的兼容约束。2026-10-28按用户要求恢复fresh构建、CTest、schema、smoke和全部1058份转换/回读。源样本、sys.dsym及保护目录不得清洗，输出只进临时目录；历史性能报告不能充当新版本的保真或速度证明。以下程序与结果为历史记录，不代表本次修复验收。

上一轮Arc程序使用`cpp/build-arc-20261027`离线fresh配置并串行构建，53/53 CTest、stdout schema及前向smoke通过，历史14 DSYM/BUSPCI成功15/15；video回读成功259/1058（91 DSYM、168 DFOO），余799份。相对当时231份基线新增28、退化0，原产物字节一致；报告为`C:/Users/86177/AppData/Local/Temp/disa-native-verified-5tlzmw69/`。这些验收只属于上一程序。

上轮Fill/偏移程序位于`cpp/build-fill-offset-20261027/disa-converter.exe`，SHA256为`88e16833d5158a5b3486f27f7ba095b720b3652ff25a11e20171586d2559f30c`。当时仅批量生成923/1058份（91 DSYM、832 DFOO），剩余135份；逐文件基线保存在`C:/Users/86177/AppData/Local/Temp/disa-generated-5f9_59n7/`。

本轮多层/阻焊Fill与六位精度程序位于`cpp/build-fill-precision-20261027/disa-converter.exe`，SHA256为`838f78142fd59f9bf29a9746a50c1f2036c8633118d1bbb79c54c14a4ae8cebd`。fresh离线Release只构建CLI后，对1058份原始文件批量生成949份（91/114 DSYM、858/944 DFOO），新增26、原923份全部保持成功、无回退，剩余109份；源集合及前后SHA256一致。CLI报告949份产物、858个封装和6608个焊盘，未独立核验这些数量或几何。按文件去重的主要剩余诊断为真矩形/异形孔52、Purpose22、六位吞边20、源自交/接触8、开放首尾误闭合7、真实退化6，类别重叠。完整产物、逐文件stdout/退出码、源manifest及`conversion-report.json`在`C:/Users/86177/AppData/Local/Temp/disa-generated-fill-precision-xnf1h7bn/`。本轮不运行CTest、schema验收、回读、smoke或工具软件验收；生成成功不能写成保真验证或制造行为验收通过。

2026-10-28继续处理109份：`cpp/build-native-gap-20261028/disa-converter.exe`的SHA256为`02afd6769376a76d51fe0f260c6e4f129c2a4b826e37b93ffa6ffd57dcd0cd8e`。只构建CLI并对全部1058份生成，963份成功（91 DSYM、872 DFOO）、新增14、原949份全部保持成功且无回退，剩95份；源集合及前后摘要不变。CLI报告963份产物、872个封装、6683个焊盘及55675个图形，未独立核验。主要阻断为真矩形孔52、Netflag17、Netport3、Drawing2、开放首尾误闭合10、点图形6等，类别重叠；旧吞边及近接触缺口解除后会暴露后续阻断，不能相加作总失败数。报告在`C:/Users/86177/AppData/Local/Temp/disa-generated-native-gap-z_m1i686/`。本程序没有测试、回读或软件验收证据。

## 10. 兼容输出合同与验收

GSYM根为gsch_symbol_lib，GFTP根为footprint；输出使用已有目标节点和property，不包含完整源XML或自定义容器。stdout结构仍为schemaVersion 2.0，退出码0/1/2/3及多封装命名不变；**GSYM元数据与特殊用途的成功合同已调整**，调用方不能只看JSON版本判断行为兼容。现有可选曲线预算参数保持。

- ok=true表示输入通过当前校验、已支持的原生节点生成且产物完成目标语法回读；GSYM已承载源信息按下节合同以隐藏property保存，不代表全DISA语义无损或45类对象任意组合均已实现。
- 明确分开源非法、目标表达未证实、本仓库代码未完成、资源不足、IO失败。任意blocking不发布部分artifact；IO失败仍可能留下已写文件，应使用调用方临时发布流程。
- 仅允许已说明误差界且不改变拓扑的绘图近似；关键电气连接用途、区域规则、焊盘和孔制造语义不得以告警代替保真。Netflag/Netport没有原生用途表达时阻断，Drawing仅承诺静态绘图。
- 完全隐藏图形先检查合法性再省略；None/关闭/全透明填充输出不带颜色的type none。LineVisible优先规则已经取代历史非透明线色覆盖规则。
- GSYM原生字段直接投影，源信息保存以GSYM_METADATA_PRESERVED说明行为边界；GSYM/GFTP语义property保留值与对象归属，不宣称外部工具已自动执行层叠、容差或引脚颜色。

本次仍有复杂制造与电气对象等代码缺口，不能宣布任意DISA均能转换。真实源转换、独立回读和目标编辑器验收必须分别报告；目标环境不可用时明确记录未验，不将文件生成或数据保留解释为目标运行行为已经验证。

## 11. 原生语义属性合同

2026-11-03按本次保真优先合同，GSYM恢复已承载源信息的隐藏语义property及真实Target绑定，GFTP保持原合同。四个内建字段、真实业务属性及现有原生图形/引脚继续投影；多子件属性仍按既有规则输出静态文字。内部前缀冲突隔离，不按前缀删除真实业务Key。每符号一条`GSYM_METADATA_PRESERVED`汇总类别与数量，明确源信息可回读不等于模式同步、原生附件或专用用途行为已实现。旧GSYM应从原XML重转，不增加兼容开关、sidecar或私有容器。

内部SemanticProperties服务解析、校验和源信息保存。GSYM/GFTP按当前源根的显式IDREF闭包保留Depth、ZeroDomain、原PadStackType、钻孔公差/符号及区域规则；共享对象可在各目标根内独立保存，不能混入其它根的容差。几何须落到真实原生对象，不用property中的几何描述代替成功转换。xs:ID/IDREF按标准token归一外围XML空白，重复引用逐项读取；业务Key/Value保持原字符串。两条路线都保留分配前的原生输出预算。

语义property键以`DISA.Semantics`开头。如果当前根可达业务属性的Key与该前缀相等或以“前缀/”起始，就连续追加下划线选取无冲突前缀，不改动业务Key。存在语义字段才生成`前缀/Version="1"`。每个对象以`前缀/源类型/源ID/字段`保存；源ID按JSON Pointer规则把`~`转为`~0`、`/`转为`~1`。这些键值property不生成额外画布文字；GSYM属性额外带唯一id与隐藏effects；以下表列出共同字段及格式专用字段。

Drawing沿用2026-10-29确认的静态绘图范围。4001.22 §4.2.1表2将其定义为绘图模板信息容器，未定义动态页码或纸张配置行为。图形、文字和已支持的显式属性保持原投影；`in_bom=no`、`on_board=no`排除器件统计，仅合成的Reference/Value隐藏，显式源属性可见性保持。`DRAWING_STATIC_EXPORT`说明原生模板行为未验证，用途原值由隐藏property保留。NoneElectric保留非器件标记并报告`SYMBOL_NON_ELECTRIC_STATIC`；模式/同质性以`SYMBOL_STRUCTURE_STATIC`说明静态子件边界。SymbolAttachment保留占位框以及Source/布局属性，能核对载荷但不能把占位框当作目标原生附件渲染或另存能力。

Netflag/Netport的旧属性保留成功合同已停止。4001.22 §4.2.1表2规定网络标识和层次端口用途；当前缺少已证实的原生目标表达，仅保存用途元数据不足以实现连接，仍必须以`TARGET_SEMANTICS_UNCONFIRMED`拒绝且不发布产物。不从`Ground-GND_6`截出`GND`、不将`Pin1`猜作网络名、不将Input强改Power；BOM/上板标记不能替代电气连接语义。

| 字段后缀 | property值 | 语义与约束 |
| --- | --- | --- |
| Depth | 可无损回读的有限double字符串 | 不四位量化元数据；保留原数值，不能擅自变为制造尺寸 |
| Purpose（Symbol/Footprint） | 已接受的原用途值；Footprint保留Mechanical | 绑定当前目标根；特殊符号连接用途仍须原生表达证据，不能以property代替 |
| IsHomogeneous、SubPart/序号/Name、Mode、Shapes/序号 | 原声明及源引用顺序 | 保留各子件信息和Target，不代表模式切换或同步编辑已实现 |
| Source、Board及Board/字段（SymbolAttachment） | 源附件引用/载荷与布局 | 可独立回读Source与布局；blob:引用不包含缺失内容，不能宣称原生附件行为 |
| EmbeddedFont/字段、TextLayout/字段 | 已匹配字形定义或普通文本/字体参数 | 保留源显示依据，不改变现有原生标签布局，也不代表目标字体重排一致 |
| Tolerance/序号/Type | 规范五种ToleranceType之一 | 保留原声明顺序和重复类型；不是HoleTolerance |
| Tolerance/序号/IsZero | true或false | 不推断true使LimitsValue失效 |
| Tolerance/序号/Limit | 有限double字符串 | 保留正负和数值精度，不当作固定0.001mm导出误差预算 |
| Key、Value（SymbolAttribute/FootprintAttribute） | 原始字符串 | 重复标准角色与前置文字均保留，各自绑定真实目标对象；不靠最终reference猜回源值 |
| KeyVisible、ValueVisible（SymbolAttribute/FootprintAttribute） | 显式声明时的true或false | 保留原声明，布尔外围XML空白归一；不改Key/Value空白；ValueVisible同时落到原生hide |
| PadStackType | 原声明字符串 | 绑定真实gpadstack；与由孔/层几何决定的原生smd/through-pin/slot分开，不代表盲孔制造或层范围已实现 |
| Drill/HoleTolerance/X、Y | 显式声明的有限double字符串 | 保留孔制造公差，不四位量化，不套用通用Tolerance或绘图误差 |
| Drill/Figure/Type、Characters、Width、Height | 原符号类型/字符及显式尺寸 | 字符原样保留，显式尺寸保留精确数值；绑定所属真实gpadstack，实际符号绘制由集成方应用 |
| RegionType、Layer、ProhibitedOption/序号 | 原区域类型、层与按源顺序保存的全部禁止选项 | 保留八种禁止对象与重复声明；Fill/Keepout有真实面，Keepin绑定全部中性边界；不宣称property已触发编辑器规则执行 |
| Target | 空格分隔的原生节点路径 | `$`是当前目标symbol或footprint；`$/数字/...`逐层选择S-expression列表的零基items；`-`表示独立核对后确无原生节点，GSYM也包括被合并Value及非首源Reference等已有显示降级，不称为等价省略 |

Target在全部原生对象构建后绑定，语义property追加在末尾，因此追加不会改变已绑定路径。同一源曲线可绑定多条输出线，PadShape可绑定多个层/常规/热焊/隔离角色，带洞区域绑定全部原生zone/keepout分片，Keepin绑定外环与全部孔洞的中性边界线。绑定必须指向真实节点，不能用整根或其它同类对象冒充。集成方应在读取转换产物时解析并挂接这些语义；编辑、重新排序和保存后如继续保存此合同，应重新生成Target路径。本转换器不承诺路径在外部任意编辑后仍有效。

普通符号文字/属性颜色直接使用`effects/font/color`。显式透明黑在输出时等价规范化为`(color 0 0 1 0)`，避开全零代表主题色的哨兵；IR保留原RGBA，不改变ValueVisible/hide。字体共用九种对齐、字号、字宽/字号比例、字体名、斜体及已支持字重的投影。GSYM回读按源子件/属性角色及实际原生对象分组核对图形、引脚、字形、填充与显隐，不再依赖Target；GFTP继续核对精确字段、根归属和真实Target。两者均保留适用的删除、篡改、错单元和显隐测试，不能以去掉内部属性为由跳过实际投影验证。
