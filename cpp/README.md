# DISA Converter C++ CLI

生产树只执行 XML DSYM→GSYM 与 XML DFOO→GFTP。XML 格式只读，GSYM/GFTP 格式只写；`auto` 不接受 GSYM/GFTP 输入。

CLI 成功表示完成既有兼容转换，不承诺逐字段无损；默认处理、近似和未映射内容通过 warning 说明。未知对象、非法值、无历史兼容处理的未支持语义、多个 Footprint 或导出失败均以 exit 1 在写盘前失败且不创建或覆盖输出。stdout 使用 schemaVersion 2.0。

DSYM `Ellipse2D` 等半径时输出圆；非等半径时按 `AxisX` 方向输出闭合折线，最终轮廓误差不超过 0.001 mm（含坐标舍入），通过 `SYMBOL_ELLIPSE_APPROXIMATED` warning 标明近似。缺省方向为 `(1, 0)`，现有线型、线宽和填充映射沿用。非法半径、零方向、超出数值精度预算或需要超过 4096 段时阻止输出，不静默降低精度。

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
