#include "disa_symbol_common.hpp"

#include <cctype>

namespace disa_converter::detail {

DisaDiagnostic disa_blocking(std::string code, std::string message, std::string path) {
  return {"blocking", std::move(code), std::move(message), std::move(path)};
}

std::string lower_ascii(std::string value) {
  for (char& ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return value;
}

std::string disa_attribute_value(const std::unordered_map<std::string, DisaSymbolAttributeRecord>& attributes,
                                 const std::optional<std::string>& reference, DisaSymbolPackage& package,
                                 std::string path) {
  if (!reference || reference->empty()) {
    package.diagnostics.push_back(disa_blocking(
        "MISSING_OBJECT_REFERENCE", "DISA pin is missing a required attribute reference.", std::move(path)));
    return {};
  }
  const auto found = attributes.find(*reference);
  if (found == attributes.end()) {
    package.diagnostics.push_back(
        disa_blocking("MISSING_OBJECT_REFERENCE", "DISA pin references a missing SymbolAttribute: " + *reference,
                      std::move(path)));
    return {};
  }
  return found->second.value;
}

}  // namespace disa_converter::detail
