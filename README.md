# DISA Converter

面向 PC 团队交付的 C++20 单向格式转换 CLI。

## 支持范围

| 输入 | 输出 |
| --- | --- |
| XML DSYM (`.xml.dsym` / `.dsym`) | GSYM (`gsch-symbol-lib`) |
| XML DFOO (`.xml.dfoo` / `.dfoo`) | GFTP (`gftp-footprint`) |

支持单文件、stdin、同类型目录批量和 `--input-format auto`。其它格式、反向转换、图形界面、服务端和进程内 SDK 均不在活动交付范围。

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
  --output video_schlib_VCC.gsym
```

stdout 始终输出唯一 JSON document；stderr 只输出人类可读摘要。退出码：`0` 成功、`1` 解析或导出失败、`2` 参数错误、`3` IO/路径/大小限制错误。
