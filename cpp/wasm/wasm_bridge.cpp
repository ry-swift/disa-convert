#include "kicad_interop/core_contract.hpp"

#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten/bind.h>

namespace {

std::string inspectSource(std::string source, std::string fileName) {
  return kicad_interop::inspect_source_json(source, fileName);
}

std::string processJson(std::string requestJson) {
  return kicad_interop::process_json_request(requestJson);
}

}  // namespace

EMSCRIPTEN_BINDINGS(kicad_interop_cpp) {
  emscripten::function("inspectSource", &inspectSource);
  emscripten::function("processJson", &processJson);
}
#endif
