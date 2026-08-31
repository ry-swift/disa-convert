# DISA Converter C++ CLI

生产树默认执行 XML DSYM→GSYM 与 XML DFOO→GFTP，并在目标文件 property 中保存完整 XML AST。带有效载荷的 GSYM/GFTP 可通过同一 CLI 恢复 XML。

原生语义不完整的任意安全 XML 会输出 `PARTIAL_NATIVE_PROJECTION` 与 `nativeComplete=false`；制造或发布门禁必须使用 `--require-native`，partial 结果将以 exit 1 原子失败。历史 GSYM/GFTP 没有有效 payload 时不可反向恢复。

## Build

```bash
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

本地已安装 `nlohmann_json 3.12.0` 和 `pugixml 1.15` 时可省略 fetch 开关。严格 warning 门禁：

```bash
cmake -S . -B build-strict \
  -DDISA_CONVERTER_CPP_FETCH_DEPS=ON \
  -DDISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON
cmake --build build-strict
ctest --test-dir build-strict --output-on-failure
```

内部 core 只服务 CLI 和 CTest，不承诺稳定 SDK/ABI。发布前必须运行对应 Windows、UOS 或银河麒麟真实目标机 smoke。
