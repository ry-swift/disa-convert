#include "disa_converter/converter.hpp"
#include "disa_converter/core_contract.hpp"

#include <nlohmann/json.hpp>

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>

namespace {

using Json = nlohmann::json;

void require(bool condition, std::string_view message) {
  if (!condition) throw std::runtime_error(std::string(message));
}

std::string fixture(std::string_view name) {
  std::ifstream input(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/" + std::string(name), std::ios::binary);
  if (!input) throw std::runtime_error("Unable to read fixture: " + std::string(name));
  std::ostringstream output;
  output << input.rdbuf();
  return output.str();
}

Json schema() {
  std::ifstream input(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/contracts/pc-stdout.schema.json");
  if (!input) throw std::runtime_error("Unable to read stdout schema.");
  return Json::parse(input);
}

bool matches_type(const Json& value, std::string_view type) {
  if (type == "object") return value.is_object();
  if (type == "array") return value.is_array();
  if (type == "string") return value.is_string();
  if (type == "boolean") return value.is_boolean();
  if (type == "integer") return value.is_number_integer() || value.is_number_unsigned();
  if (type == "null") return value.is_null();
  throw std::runtime_error("Unsupported schema type: " + std::string(type));
}

void require_known_keywords(const Json& node) {
  static const std::unordered_set<std::string> allowed{
      "$schema", "$id", "title", "type", "additionalProperties", "required", "properties", "items",
      "const", "enum", "minimum"};
  for (auto it = node.begin(); it != node.end(); ++it) {
    require(allowed.find(it.key()) != allowed.end(), "stdout schema uses an unsupported validation keyword");
  }
  if (node.contains("properties")) {
    for (auto it = node["properties"].begin(); it != node["properties"].end(); ++it) {
      require_known_keywords(it.value());
    }
  }
  if (node.contains("items")) require_known_keywords(node["items"]);
}

bool validates(const Json& value, const Json& rule) {
  if (rule.contains("type")) {
    bool valid_type = false;
    if (rule["type"].is_array()) {
      for (const auto& type : rule["type"]) valid_type = valid_type || matches_type(value, type.get<std::string>());
    } else {
      valid_type = matches_type(value, rule["type"].get<std::string>());
    }
    if (!valid_type) return false;
  }
  if (rule.contains("const") && value != rule["const"]) return false;
  if (rule.contains("enum")) {
    bool found = false;
    for (const auto& item : rule["enum"]) found = found || value == item;
    if (!found) return false;
  }
  if (rule.contains("minimum") && value.is_number() && value < rule["minimum"]) return false;
  if (value.is_object()) {
    if (rule.contains("required")) {
      for (const auto& key : rule["required"]) if (!value.contains(key.get<std::string>())) return false;
    }
    const auto properties = rule.value("properties", Json::object());
    if (rule.value("additionalProperties", true) == false) {
      for (auto it = value.begin(); it != value.end(); ++it) if (!properties.contains(it.key())) return false;
    }
    for (auto it = properties.begin(); it != properties.end(); ++it) {
      if (value.contains(it.key()) && !validates(value.at(it.key()), it.value())) return false;
    }
  }
  if (value.is_array() && rule.contains("items")) {
    for (const auto& item : value) if (!validates(item, rule["items"])) return false;
  }
  return true;
}

Json stdout_of(const disa_converter::CliResult& result) {
  return Json::parse(disa_converter::result_to_json(result));
}

void accepts_real_result_shapes(const Json& stdout_schema) {
  const auto xml = fixture("cpp/tests/fixtures/standard-symbol.dsym");
  disa_converter::ConversionRequest request{};
  request.input_name = "video_schlib_VCC.xml.dsym"; request.source_bytes = xml.size();
  const auto success = disa_converter::run_conversion(request, xml);
  request = {};
  request.input_name = "unknown.dsym"; request.input_format = "disa-xml-dsym";
  const auto incomplete = disa_converter::run_conversion(request, "<Future/>");
  const std::string ellipse_xml =
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Ellipse2D><ID>e</ID><RadiusX>1</RadiusX><RadiusY>2</RadiusY></Ellipse2D>"
      "<SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape><Symbol><ID>s</ID></Symbol></root>";
  request = {}; request.input_name = "ellipse.dsym";
  const auto approximated = disa_converter::run_conversion(request, ellipse_xml);
  require(approximated.ok && approximated.diagnostics.size() == 1U &&
          approximated.diagnostics.front().severity == "warning", "Ellipse must succeed with a warning.");
  const auto error = disa_converter::argument_error_result("bad");
  const auto help = disa_converter::help_result();
  const auto version = disa_converter::version_result();
  for (const auto* result : {&success, &incomplete, &approximated, &error, &help, &version}) {
    require(validates(stdout_of(*result), stdout_schema), "A real CLI result must satisfy the checked-in schema.");
    require(result->schema_version == "2.0", "Every CLI result must use schemaVersion 2.0.");
  }
}

void preserves_extension_diagnostic_contract(const Json& stdout_schema) {
  const std::string xml =
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Symbol custom=\"private-value\"><ID>s</ID><FutureFlag>true</FutureFlag></Symbol></root>";
  disa_converter::ConversionRequest request{};
  request.input_name = "extension.dsym";
  const auto result = stdout_of(disa_converter::run_conversion(request, xml));
  require(validates(result, stdout_schema) && result["schemaVersion"] == "2.0",
          "扩展诊断必须继续满足 stdout 2.0 schema");
  require(result["ok"] == false && result["exitCode"] == 1 && result["artifacts"].empty() &&
              result["outputFiles"].empty(), "扩展输入必须拒绝且不产生输出");
  std::size_t blocking = 0, summaries = 0;
  bool field = false, attribute = false;
  for (const auto& diagnostic : result["diagnostics"]) {
    require(diagnostic.size() == 4U && diagnostic.contains("severity") && diagnostic.contains("code") &&
                diagnostic.contains("message") && diagnostic.contains("category"),
            "诊断只能包含已有四个字段");
    require(diagnostic["category"] == "parser", "扩展诊断不能将路径写入 category");
    if (diagnostic["severity"] == "blocking") ++blocking;
    if (diagnostic["code"] == "DISA_EXTENSION_UNSUPPORTED") ++summaries;
    const auto message = diagnostic["message"].get<std::string>();
    require(message.find("private-value") == std::string::npos, "属性值不得泄露到诊断消息");
    if (diagnostic["code"] != "UNSUPPORTED_DISA_FIELD") continue;
    require(diagnostic["severity"] == "blocking", "扩展明细必须阻断转换");
    field = field || (message.find("FutureFlag") != std::string::npos &&
                      message.find("$.Symbol[0].FutureFlag[0]") != std::string::npos);
    attribute = attribute || (message.find("custom") != std::string::npos &&
                              message.find("$.Symbol[0]/@custom") != std::string::npos);
  }
  require(field && attribute && summaries == 1U, "字段、属性明细及唯一兼容汇总均须存在");
  require(result["metrics"]["diagnosticCount"] == result["diagnostics"].size() &&
              result["metrics"]["blockingDiagnosticCount"] == blocking,
          "诊断指标必须反映实际明细及汇总数量");
}

void rejects_contract_mutations(const Json& stdout_schema) {
  const auto xml = fixture("cpp/tests/fixtures/standard-symbol.dsym");
  disa_converter::ConversionRequest request{};
  request.input_name = "video_schlib_VCC.xml.dsym"; request.source_bytes = xml.size();
  auto result = stdout_of(disa_converter::run_conversion(request, xml));
  const auto retired_metric = std::string("native") + "Complete";
  require(!result["metrics"].contains(retired_metric), "Retired completeness metric must not be emitted.");
  result["metrics"][retired_metric] = true;
  require(!validates(result, stdout_schema), "Retired metric fields must be rejected.");
  result = stdout_of(disa_converter::version_result());
  result["unexpected"] = true;
  require(!validates(result, stdout_schema), "Top-level extra fields must be rejected.");
  result = stdout_of(disa_converter::version_result());
  result["metrics"]["unexpected"] = 1;
  require(!validates(result, stdout_schema), "Metric extra fields must be rejected.");
}

void advertises_current_conversion_options() {
  const auto help = stdout_of(disa_converter::help_result());
  const auto usage = help["artifacts"][0]["content"].get<std::string>();
  require(usage.find(std::string("--require-") + "native") == std::string::npos &&
              usage.find("disa-converter convert -i <path> -o <path>") != std::string::npos &&
              usage.find("Defaults: --input-format auto, --format auto") != std::string::npos &&
              usage.find("disa-xml-dsym") != std::string::npos &&
              usage.find("disa-xml-dfoo") != std::string::npos &&
              usage.find("gsch-symbol-lib") != std::string::npos &&
              usage.find("gftp-footprint") != std::string::npos &&
              usage.find("Input formats: disa-xml-dsym, disa-xml-dfoo") != std::string::npos &&
              usage.find("Output formats: gsch-symbol-lib, gftp-footprint") != std::string::npos,
          "Help output must advertise only the two forward routes.");
}

}  // namespace

int main() {
  try {
    const auto stdout_schema = schema();
    require_known_keywords(stdout_schema);
    accepts_real_result_shapes(stdout_schema);
    preserves_extension_diagnostic_contract(stdout_schema);
    rejects_contract_mutations(stdout_schema);
    advertises_current_conversion_options();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
