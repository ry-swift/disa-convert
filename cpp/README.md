# DISA Converter C++ CLI

生产树只执行 XML DSYM→GSYM 与 XML DFOO→GFTP。XML 格式只读，GSYM/GFTP 格式只写；`auto` 不接受 GSYM/GFTP 输入。

CLI 成功表示完整模型可按 `disa_semantics` v1 协议读取，所有源语义得到保留。完整对象图是权威数据，旧节点是兼容视图；未知扩展完整保存并报告，旧节点不能表达时输出外壳和 `native_view absent`。非法输入、断链、重复 ID、安全及资源限制仍阻断。stdout 使用 schemaVersion 2.0。协议详见 [项目图解第10节](../docs/C++项目图解.md#10-完整语义读取协议-v1)。

DSYM `Ellipse2D` 的原始参数完整保留；兼容视图等半径时输出圆，非等半径按 `AxisX` 方向输出闭合折线，轮廓误差不超过 0.001 mm（含舍入），并给出 `SYMBOL_ELLIPSE_APPROXIMATED`。非法半径、零方向阻断；超出旧数值精度预算或 4096 段时省略兼容视图，保留权威参数。

## Build

```bash
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

本地已安装 `nlohmann_json 3.12.0` 和 `pugixml 1.15` 时可省略 fetch 开关。严格 warning 门禁：

```bash
cmake --fresh -S . -B build-strict \
  -DDISA_CONVERTER_CPP_FETCH_DEPS=ON \
  -DDISA_CONVERTER_CPP_WARNINGS_AS_ERRORS=ON
cmake --build build-strict
ctest --test-dir build-strict --output-on-failure
```

内部 core 只服务 CLI 和 CTest，不承诺稳定 SDK/ABI。发布前必须运行对应 Windows、UOS 或银河麒麟真实目标机 smoke。

测试环境需要 Python 3 标准库以运行独立回读测试 `disa_converter_semantic_readback`；无 Python 时 CMake 不注册此项，完整交付验收不得跳过。Python 不进入生产依赖。单独执行：`python ../scripts/test-disa-semantics.py <CLI路径>`。
