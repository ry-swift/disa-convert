---
phase: 33-java-client-jar-integration
plan: "01"
subsystem: java-client
tags: [java17, shaded-jar, process-adapter, windows-x64]

requires:
  - phase: 32-architecture-hardening-and-format-strategy-refactor
    provides: frozen CLI process and stdout JSON contract
provides:
  - Java 17 blocking client API over the C++ CLI
  - Self-contained shaded JAR with relocated Jackson
  - Windows SDK assembly and smoke script
affects: [pc-release, customer-java-integration]

tech-stack:
  added: [Java 17, Maven, Jackson 3.0.0, JUnit 6.0.1]
  patterns: [argument-array process launch, strict protocol validation, staged atomic publish]

key-files:
  created:
    - java/pom.xml
    - java/src/main/java/com/xpeedic/kicad/toolkit/KiCadToolkitClient.java
    - java/src/main/java/com/xpeedic/kicad/toolkit/ToolkitResult.java
    - scripts/windows-java-sdk-smoke.ps1
  modified:
    - README.md
    - docs/pc端使用指南.md
    - .planning/REQUIREMENTS.md

key-decisions:
  - "Java JAR is a process adapter; C++ CLI remains the only conversion engine."
  - "Output is staged beside the destination and atomically published only after protocol and path validation."
  - "Surefire 3.5.5 replaces requested 3.6.0 because 3.6.0 is not published in Maven Central."
  - "JAR-08 remains incomplete until a real Windows x64 JDK 17 smoke passes."

requirements-completed: [JAR-01, JAR-02, JAR-03, JAR-04, JAR-05, JAR-06, JAR-07]
requirements-addressed: [JAR-08]
completed: 2026-08-11T05:15:00Z
---

# Phase 33-01: Java Client JAR Integration Summary

**Java 17 客户端、shaded JAR 与 Windows SDK 自动化已交付；真实 Windows x64 smoke 仍待执行。**

## Accomplishments

- 固定 Maven 坐标和五个阻塞 API，公共 DTO 只使用 JDK 类型。
- 使用参数数组启动独立 CLI，分离 stdout/stderr，校验 schema、退出码与 `ok`。
- 实现超时/中断回收，以及单文件和目录的同级 staging、路径校验与原子发布。
- shaded JAR 重定位 Jackson，不包含 EXE；增加 NOTICE、依赖审计与客户使用文档。
- 增加 fake CLI、真实 C++ CLI 集成测试和 Windows SDK smoke/打包脚本。

## Verification

- `mvn -f java/pom.xml clean verify -Dtoolkit.exe=... -Dtoolkit.fixtures=...`：14/14 通过。
- `ctest --test-dir cpp/build --output-on-failure`：65/65 通过。
- `jar tf`：EXE 0、未重定位 Jackson 0、重定位 Jackson 1216、multi-release class 0。
- `jdeps --multi-release base --missing-deps`：无缺失依赖；摘要仅含 JDK 模块。
- `javap -public`：公共 API 无 Jackson 类型。

## Deviation

- 原计划 Surefire `3.6.0` 在 Maven Central 不存在，使用当前可解析稳定版 `3.5.5`，并记录于 POM、PRD、计划和依赖审计。

## Pending External Gate

- 当前主机不是 Windows x64，未生成正式 SDK ZIP，也未执行真实 Windows EXE smoke。需在 Windows x64 + JDK 17 + Maven 3.9+ 上运行 `scripts/windows-java-sdk-smoke.ps1` 后完成 JAR-08。
