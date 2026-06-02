#include "kicad_interop/c_api.h"

#include "kicad_interop/core_contract.hpp"

#include <algorithm>
#include <cstring>
#include <string>

namespace {

kicad_interop_cpp_string copy_to_c_string(const std::string& value) {
  char* data = new char[value.size() + 1];
  std::copy(value.begin(), value.end(), data);
  data[value.size()] = '\0';
  return {data, static_cast<unsigned long long>(value.size())};
}

}  // namespace

extern "C" kicad_interop_cpp_string kicad_interop_cpp_inspect_source(
  const char* source,
  const char* file_name) {
  const std::string result = kicad_interop::inspect_source_json(
    source == nullptr ? "" : source,
    file_name == nullptr ? "" : file_name);
  return copy_to_c_string(result);
}

extern "C" kicad_interop_cpp_string kicad_interop_cpp_process_json(const char* request_json) {
  const std::string result = kicad_interop::process_json_request(request_json == nullptr ? "" : request_json);
  return copy_to_c_string(result);
}

extern "C" void kicad_interop_cpp_free_string(kicad_interop_cpp_string value) {
  delete[] value.data;
}
