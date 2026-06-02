#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kicad_interop_cpp_string {
  char* data;
  unsigned long long size;
} kicad_interop_cpp_string;

// 所有跨语言调用只传 UTF-8 字符串；返回值必须由调用方显式释放。
kicad_interop_cpp_string kicad_interop_cpp_inspect_source(const char* source, const char* file_name);
kicad_interop_cpp_string kicad_interop_cpp_process_json(const char* request_json);
void kicad_interop_cpp_free_string(kicad_interop_cpp_string value);

#ifdef __cplusplus
}
#endif

