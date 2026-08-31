---
quick_id: 260831-fls
slug: xml-ast-gsym-gftp-partial-strict
status: complete
completed: 2026-08-31
commits:
  - f1d4edf
  - 8305cbc
  - 39e86ed
  - fbc2e01
  - f4124c0
  - 10e846a
  - 26ad38a
  - 439f8b8
---

# XML AST 内嵌 GSYM/GFTP 转换总结

## 交付内容

- XML 以完整有序 AST 保存为 GSYM/GFTP 的分块 property；未知 XML 默认输出 partial，`--require-native` 原子阻断 partial。
- 支持带有效载荷的 GSYM/GFTP 恢复 XML；payload 缺失、损坏或伪造均安全失败。
- AST 支持 UTF-8/UTF-16 输入，恢复输出统一 UTF-8，保证 stdout JSON 不携带 NUL/control bytes。
- 多 Symbol 保留属性统一转义；单个 DFOO 含多个 Footprint 时转为 partial，strict 不再误放行有损 GFTP。

## 提交

| Plan | Commit | 内容 |
| --- | --- | --- |
| 01 | `f1d4edf` | 通用 XML AST 与 property payload codec |
| 02 | `8305cbc` | 原生/partial 投影与占位输出 |
| 03 | `39e86ed` | 四向路由、严格门禁与 XML 恢复 |
| 04 | `fbc2e01` | CLI flag 与 stdout schema |
| 05 | `f4124c0` | E2E smoke、发布脚本、文档和项目规则 |
| Review fixes | `10e846a` | 多 Symbol、多 Footprint、UTF-16 stdout 与 help 合同加固 |
| Recovery coverage | `26ad38a`、`439f8b8` | CLI 双向恢复、两族缺失/损坏 payload 拒绝 |

## 验证证据

- Fresh warnings-as-errors CMake build 成功。
- CTest：fresh warnings-as-errors 构建中 25/25 通过。
- `scripts/xml-ast-roundtrip-smoke.sh` 通过：known DSYM/DFOO strict 正反向、`sys.dsym` 1 Symbol/14 Pin/2 Circle、unknown partial/strict、不覆盖、JSON、损坏 payload、禁用词和 diff 检查。
- 代码审查发现的 3 个 HIGH 问题均已添加回归测试并修复。
- `sys.dsym` 保持未跟踪，未修改、暂存或提交。

## 未验证项

- 本机没有 `pwsh`，未执行 Windows PowerShell parser 检查。
- 未在真实 Windows、UOS、银河麒麟目标机运行发布 smoke。
- 目标 PC 软件对大体积自定义 property 的导入、保存和再次导出保留行为，需要客户环境验收。
