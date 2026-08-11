# Java 依赖审计

审计日期：2026-08-11。发布闭包以 `mvn -f java/pom.xml dependency:tree -Dscope=runtime` 为准。

## 发布运行时

| 依赖 | 版本 | 许可证 | 发布方式 |
| --- | --- | --- | --- |
| `tools.jackson.core:jackson-databind` | 3.0.0 | Apache-2.0 | shade 并重定位 |
| `tools.jackson.core:jackson-core` | 3.0.0 | Apache-2.0 | 传递依赖，shade 并重定位 |
| `com.fasterxml.jackson.core:jackson-annotations` | 2.20 | Apache-2.0 | 传递依赖，shade 并重定位 |

运行时 Jackson package 被统一重定位到 `com.xpeedic.kicad.toolkit.internal.jackson` 下；公共 API
不引用 Jackson 类型。JAR 不包含 C++ EXE、JNI/JNA 或其他 native library。

## 测试与构建

| 依赖/插件 | 版本 | 作用域 | 许可证 |
| --- | --- | --- | --- |
| JUnit Jupiter | 6.0.1 | test | EPL-2.0 |
| Maven Compiler Plugin | 3.14.1 | build | Apache-2.0 |
| Maven Surefire Plugin | 3.5.5 | build/test | Apache-2.0 |
| Maven JAR Plugin | 3.4.2 | build | Apache-2.0 |
| Maven Shade Plugin | 3.6.2 | build | Apache-2.0 |

原计划指定的 Maven Surefire Plugin `3.6.0` 截至 2026-08-11 未发布到 Maven Central；构建固定为
当时可解析的最新稳定版 `3.5.5`。JUnit 与 Maven 插件不进入客户运行时 JAR。

发布前门禁：

```text
mvn clean verify
mvn dependency:tree -Dscope=runtime
jar tf kicad-toolkit-client-1.0.0.jar
jdeps --multi-release base --missing-deps kicad-toolkit-client-1.0.0.jar
```
