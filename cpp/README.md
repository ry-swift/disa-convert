# DISA Converter C++ CLI

生产树只执行 XML DSYM→GSYM 与 XML DFOO→GFTP。XML 格式只读，GSYM/GFTP 格式只写；`auto` 不接受 GSYM/GFTP 输入。

CLI 成功表示目标节点已生成；不携带自定义语义扩展，也不以空壳文件替代失败。未知扩展、无法表达的图形、非法输入、断链、重复 ID、安全及资源限制均明确阻断。已支持的默认处理和近似仍有 warning。stdout 使用 schemaVersion 2.0，详见 [项目图解第10节](../docs/C++项目图解.md#10-兼容输出合同与验收)。

DSYM `Ellipse2D` 等半径时输出圆，非等半径按 `AxisX` 方向输出闭合折线，轮廓误差不超过 0.001 mm（含舍入），并给出 `SYMBOL_ELLIPSE_APPROXIMATED`。非法半径、零方向、超出数值精度预算或 4096 段均阻断且不写盘。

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

测试环境需要 Python 3 标准库以运行独立回读测试 `disa_converter_native_readback`；同时启用 CLI 和测试时，缺少 Python 会使 CMake 配置失败，防止遗漏回读。Python 不进入生产依赖。单独执行：`python ../scripts/test-disa-semantics.py <CLI路径>`。

性能验收使用优化前后同条件的 Release 程序，在仓库根执行：

```bash
python scripts/benchmark_disa.py --baseline <旧CLI> --candidate <新CLI> --output-dir <空临时目录>
```

脚本固定使用真实 LOGO、TQFP、160 引脚语料和临时合成边界样本；默认每轮预热 3 次、实测 10 次，共 2 轮。逐字节比较产物、stdout、stderr、诊断与指标，独立回读在计时外执行；Windows 采集系统 `PeakWorkingSetSize`。报告写入临时目录，采集失败或源码/输入/二进制发生变化时不通过。容量仍为单 XML 5 MiB、默认目录累计 32 MiB、总输出 256 MiB；字节上限不保证恒定内存。
