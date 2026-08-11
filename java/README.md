# KiCad Toolkit Java Client 1.0.0

该 JAR 是 Windows x64 C++ CLI 的 Java 17 进程适配层。格式解析和转换仍只在独立的
`kicad-symbol-toolkit-win-x64.exe` 中执行；JAR 不使用 JNI/JNA，也不包含 EXE。

## 部署

```text
app/
├── lib/kicad-toolkit-client-1.0.0.jar
└── bin/kicad-symbol-toolkit-win-x64.exe
```

Maven 坐标：

```xml
<dependency>
  <groupId>com.xpeedic.kicad.toolkit</groupId>
  <artifactId>kicad-toolkit-client</artifactId>
  <version>1.0.0</version>
</dependency>
```

交付 JAR 已包含并重定位 JSON 运行时，客户无需再添加 Jackson 或其他 Java 依赖。

## 使用

```java
import com.xpeedic.kicad.toolkit.*;
import java.nio.file.Path;
import java.util.List;

Path exe = Path.of("C:/Program Files/PcApp/bin/kicad-symbol-toolkit-win-x64.exe");
var client = new KiCadToolkitClient(ToolkitConfig.defaults(exe));

ToolkitResult version = client.version();
ToolkitResult inspected = client.inspect(
    Path.of("C:/work/tlp250.kicad_sym"), InputFormat.AUTO);
ToolkitResult validated = client.validate(
    Path.of("C:/work/tlp250.kicad_sym"), InputFormat.KICAD_SYMBOL_LIB);
ToolkitResult file = client.convertToFile(
    Path.of("C:/work/tlp250.kicad_sym"),
    InputFormat.KICAD_SYMBOL_LIB,
    OutputFormat.GSCH_SYMBOL_LIB,
    Path.of("C:/work/out/tlp250.gsym"));
ToolkitResult directory = client.convertToDirectory(
    Path.of("C:/work/tlp250.kicad_sym"),
    InputFormat.AUTO,
    List.of(OutputFormat.GSCH_SYMBOL_LIB, OutputFormat.SYMBOL_IR_JSON),
    Path.of("C:/work/out/tlp250-exports"));
```

这五个 API 都是阻塞调用。桌面端应从自己的后台线程调用，不要占用 UI 线程。

## 结果与错误

- CLI exit code `0/1/2/3` 均返回 `ToolkitResult`；调用方读取 `ok()`、`exitCode()`、
  `diagnostics()` 和 `stderr()`。
- `document()` 只使用 JDK 的 `Object`、`Map`、`List` 和基本值，不泄漏 JSON 库类型。
- 启动失败、超时、中断、协议不一致和输出发布失败抛出 `ToolkitException`，类别分别为
  `LAUNCH`、`TIMEOUT`、`INTERRUPTED`、`PROTOCOL`、`OUTPUT`。
- 默认超时为 30 秒，输入上限为 10 MiB；可通过 `ToolkitConfig` 显式调整。
- 单文件成功时可原子替换旧文件；目录输出要求最终目录尚不存在。失败、超时或中断不会覆盖最终文件。

JAR `1.0.0` 兼容 CLI `schemaVersion: "1.0"`。升级 EXE 前必须重跑 SDK smoke；若 stdout
schema 主版本变化，必须同步升级 Java 客户端。

## 构建与验证

```bash
mvn -f java/pom.xml clean verify -Dtoolkit.exe=/absolute/path/to/kicad-symbol-toolkit
jar tf java/target/kicad-toolkit-client-1.0.0.jar
jdeps --multi-release base --missing-deps java/target/kicad-toolkit-client-1.0.0.jar
```

Windows 正式 SDK 使用 `scripts/windows-java-sdk-smoke.ps1` 生成。脚本要求已安装 JDK 17、
Maven 3.9+，并要求调用方显式传入真实 Windows x64 EXE；脚本不会联网下载运行时或工具。
