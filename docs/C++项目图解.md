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

例如 VCC 的源 XML 用 `g3`、`g4` 表示线段，`g5` 通过 ID 引用这些线段形成折线。阅读时先追“引用落到哪个对象”，再看它如何进入某个 `SymbolUnitIR`。文件名 `video_schlib_VCC.xml.dsym` 用于产物命名，符号名称来自 XML 内容，两者不是同一个字段。

### 封装路线：从焊盘引用到层、尺寸和位置

1. [disa_footprint_xml.cpp](../cpp/src/disa_footprint_xml.cpp) 的 `parse_disa_footprint_package_xml()` 收集 `DisaFootprintRecordSet`，包含封装、焊盘、焊盘栈和几何记录。
2. 该函数调用 [footprint_ir.cpp](../cpp/src/footprint_ir.cpp) 的 `footprint_package_from_disa_records()`，解析 ID 引用及层和形状映射，得到 `package.ir`。`FootprintIR` 中的 `pads` 是焊盘实例，`pad_stacks` 是其层和形状定义，`lines` 是线图形，`attributes` 是带文字位置的属性，见 [footprint.hpp](../cpp/include/disa_converter/footprint.hpp)。
3. 调度器限制一个输入文件恰好得到一个封装，再调用 [footprint_exporter.cpp](../cpp/src/footprint_exporter.cpp) 的 `export_gftp()`；它检查焊盘可表达性、调用 [gftp_exporter.cpp](../cpp/src/gftp_exporter.cpp) 的 `serialize_gftp()`，并回读检查生成文本语法。

例如 BUSPCI 的焊盘位置、编号和焊盘栈引用分别落到 `FootprintPadIR.at`、`number`、`pad_stack`。坐标和层名的目标表达在映射/导出层处理；如 `gftp_y()` 在输出时翻转 Y 坐标，不应仅凭输出符号变化就修改 XML 解析器。

## 5. 用两个真实文件做一次内存阅读实验

下列实验用于在调试器里观察现有代码，不是新的交付接口。仅由示例读取仓库样本；转换结果留在内存，不写 GSYM/GFTP 文件。

| 输入 | 预期产物名 | 应观察到的结果 |
|---|---|---|
| [VCC](../video_schlib_VCC.xml.dsym) | `video_schlib_VCC.gsym` | `symbol_count = 1` |
| [BUSPCI](../BUSPCI.xml.dfoo) | `BUSPCI.gftp` | `footprint_count = 1`、`pad_count = 120`、`graphic_count = 10` |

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
    const auto symbol = observe(root / "video_schlib_VCC.xml.dsym", "disa-xml-dsym");
    const auto footprint = observe(root / "BUSPCI.xml.dfoo", "disa-xml-dfoo");
    check(symbol.metrics.symbol_count == 1, "VCC 符号数量异常");
    check(footprint.metrics.footprint_count == 1 && footprint.metrics.pad_count == 120 &&
              footprint.metrics.graphic_count == 10, "BUSPCI 统计异常");
    const auto failed = disa_converter::run_conversion(
        {.input_name = "broken.dsym", .input_format = "disa-xml-dsym"}, "<root>");
    check(!failed.ok && failed.exit_code != 0 && failed.artifacts.empty() &&
              !failed.diagnostics.empty(), "畸形 XML 应失败且不返回产物");
    std::cout << "VCC=1 symbol; BUSPCI=1 footprint,120 pads,10 graphics; 错误路径通过\n";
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
    F --> G["每文件一个 GFTP<br/>整批成功后返回"]
```

理解点：GSYM 表示库，允许合并多个符号；GFTP 表示单个封装，因此每个 DFOO 单独导出。批次中有阻断诊断时，两条路线都不返回可发布的部分产物。

目录枚举、过滤和格式确定在 [input_loader.cpp](../cpp/cli/input_loader.cpp)，合并策略在 [converter.cpp](../cpp/src/converter.cpp)。`run_conversion()` 不扫描目录；直接构造批处理请求时，调用者要填 `batch_files` 并明确 `input_format`，不能保留 `auto`。`output_format` 仍可为 `auto`。

DSYM 批次按传入顺序追加符号，不做跨文件去重；DFOO 同样按条目顺序处理，单文件解析出多个封装会报 `MULTIPLE_FOOTPRINTS_UNSUPPORTED`。文件名安全与目录读取限制属于 CLI 层，不能把直接调用 Core 等同于走完这些保护。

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
2. 跑通上述实验，在断点中找到 VCC 的符号和 BUSPCI 的焊盘集合。
3. 把源文本换成畸形 XML，观察失败诊断和空产物，解释为什么不应继续发布。
4. 给出一个拟修改需求，指出应该修改 parser、IR 映射、exporter 还是 CLI，并选对应测试。

能完成这四项，就具备继续讨论团队封装设计的共同基础。后续修改仍按 [项目规则](../AGENTS.md) 执行完整交付验证；这份图解不改变现有格式范围与生产合同。
