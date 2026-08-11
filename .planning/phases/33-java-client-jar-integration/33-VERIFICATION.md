# Phase 33 Verification

Verified locally on 2026-08-11. Status: **PARTIAL — 7/8 requirements complete**.

## Passed

- JAR-01..JAR-07：Java API、坐标、进程安全、协议验证、超时/中断、原子发布、shading 和自动化测试均有实现与本地证据。
- Java fake/real CLI tests：14/14 passed。
- C++ regression：65/65 passed。
- JAR audit：不含 EXE 和原始 Jackson package，运行时 Jackson 已重定位。
- `jdeps`：无未解析的非 JDK 依赖。
- `javap`：公共 API 不暴露第三方 JSON 类型。

## Pending

- JAR-08：Windows SDK 组装脚本已实现，但真实 Windows x64 + JDK 17 smoke 尚未执行。本地 macOS 结果不得替代该发布证据。

## Required Final Gate

在 Windows x64 主机执行：

```powershell
.\scripts\windows-java-sdk-smoke.ps1 -ExePath <kicad-symbol-toolkit-win-x64.exe>
```

只有脚本成功生成 `kicad-toolkit-java-sdk-1.0.0.zip` 并通过客户单 JAR 示例后，才能把 JAR-08 标记为完成。
