# DISA Converter

面向 PC 团队交付的 C++20 XML 与 GSYM/GFTP 可逆载荷转换 CLI。

## 支持范围

| 输入 | 输出 |
| --- | --- |
| XML DSYM (`.xml.dsym` / `.dsym`) | GSYM (`gsch-symbol-lib`) |
| XML DFOO (`.xml.dfoo` / `.dfoo`) | GFTP (`gftp-footprint`) |
| 带有效载荷的 GSYM | XML DSYM |
| 带有效载荷的 GFTP | XML DFOO |

XML 会先保存完整 AST，再投影为原生目标节点并内嵌在 `property` 中。未知内容默认产生 `PARTIAL_NATIVE_PROJECTION` warning 与 `nativeComplete=false`，但仍输出可恢复的文件；封装制造或发布必须加入 `--require-native`，此时 partial 会返回 exit 1 且不写输出。

`auto` 支持 XML DSYM→GSYM、XML DFOO→GFTP、带有效载荷的 GSYM→XML DSYM、带有效载荷的 GFTP→XML DFOO。普通 `.xml` 与 stdin 必须显式给出 XML 输入族；JSON 输入仍不支持。没有有效载荷的历史 GSYM/GFTP 不能恢复，返回 `LOSSLESS_SOURCE_AST_MISSING`。

## 构建

```bash
cd cpp
cmake --preset cpp-default -DDISA_CONVERTER_CPP_FETCH_DEPS=ON
cmake --build --preset cpp-default
ctest --preset cpp-default
```

生成的可执行文件为 `cpp/build/disa-converter`（Windows 为 `.exe`）。

## 调用

```bash
disa-converter convert \
  --input video_schlib_VCC.xml.dsym \
  --format auto \
  --require-native \
  --output video_schlib_VCC.gsym
```

恢复 XML：

```bash
disa-converter convert --input video_schlib_VCC.gsym --format auto --output restored.xml.dsym
```

stdout 始终输出唯一 JSON document；stderr 只输出人类可读摘要。退出码：`0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。
