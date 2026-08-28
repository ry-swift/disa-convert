#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace disa_converter_cli {

// artifact 文件名校验以 Windows 交付环境为准，而不是以当前开发机为准。即使在 macOS/Linux 上
// 运行测试，也不能产出 PC 端无法创建、会被解释成设备名，或能穿越输出目录边界的名称。
std::optional<std::string> artifact_filename_error(std::string_view value);
std::string safe_artifact_filename(std::string value);

}  // namespace disa_converter_cli
