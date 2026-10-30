#include "disa_converter/array_view.hpp"
#include "disa_converter/string_utils.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {

using disa_converter::ArrayView;
using disa_converter::ends_with;
using disa_converter::starts_with;

#ifdef _MSVC_LANG
static_assert(_MSVC_LANG == 201703L, "兼容测试必须使用 C++17 编译");
#else
static_assert(__cplusplus == 201703L, "兼容测试必须使用 C++17 编译");
#endif

constexpr int constants[] = {1, 2};
constexpr ArrayView<int> constant_view(constants);
static_assert(constant_view.size() == 2 && constant_view[1] == 2, "数组视图支持常量求值");
static_assert(std::is_same_v<decltype(constant_view[0]), const int&>, "视图不得修改元素");
static_assert(starts_with("abc", "ab") && ends_with("abc", 'c'), "字符串判断支持常量求值");

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

void array_views_borrow_storage() {
  const ArrayView<int> empty;
  require(empty.empty() && empty.size() == 0 && empty.begin() == empty.end(), "默认视图必须为空");
  require(empty.data() == nullptr, "默认视图不分配存储");
  int raw[] = {3, 4, 5};
  const ArrayView<int> raw_view(raw);
  require(raw_view.data() == raw && raw_view.size() == 3, "C 数组构造必须借用原存储");
  raw[1] = 8;
  require(raw_view[1] == 8 && raw_view.front() == 3 && raw_view.back() == 5, "视图不得复制数组");
  const ArrayView<int> slice(raw + 1, 2);
  require(slice.front() == 8 && slice.back() == 5, "指针和长度必须保留切片边界");

  const std::array<int, 2> array{{6, 7}};
  const ArrayView<int> array_view(array);
  require(array_view.data() == array.data() && array_view.size() == array.size(), "std::array 构造不得复制");
  const std::array<int, 0> no_items{};
  const ArrayView<int> no_items_view(no_items);
  require(no_items_view.empty() && no_items_view.begin() == no_items_view.end(), "零长度数组视图必须为空");

  std::vector<int> values{10, 20};
  const ArrayView<int> vector_view(values);
  values[0] = 30;
  require(vector_view.data() == values.data() && vector_view.front() == 30, "vector 构造不得复制");
  const std::vector<int> copied(vector_view.begin(), vector_view.end());
  require(copied == values, "视图迭代器必须保持元素顺序");
  const std::vector<int> no_values;
  const ArrayView<int> no_values_view(no_values);
  require(no_values_view.empty() && no_values_view.begin() == no_values_view.end(), "空 vector 视图必须为空");
  const std::vector<int> copied_empty(empty.begin(), empty.end());
  require(copied_empty.empty(), "空视图范围必须可用于标准容器构造");
}

void string_boundaries_match() {
  require(starts_with("", "") && ends_with("", ""), "空字符串须匹配空前后缀");
  require(starts_with("abc", "") && ends_with("abc", ""), "空前后缀须匹配非空字符串");
  require(!starts_with("", "a") && !ends_with("", "a"), "空字符串不能匹配非空前后缀");
  require(!starts_with("ab", "abc") && !ends_with("ab", "abc"), "过长前后缀不能越界");
  require(starts_with("abc", "abc") && ends_with("abc", "abc"), "等长字符串须精确匹配");
  require(!starts_with("abc", "Ab") && !ends_with("abc", "bC"), "比较须区分大小写");
  require(!starts_with("", 'a') && !ends_with("", 'a'), "字符重载不能读取空串首尾");
  require(starts_with("abc", 'a') && ends_with("abc", 'c'), "字符重载须匹配首尾");
  const std::string embedded("a\0b", 3);
  require(starts_with(embedded, std::string_view("a\0", 2)) &&
              ends_with(embedded, std::string_view("\0b", 2)), "比较不得截断内嵌 NUL");
  require(starts_with(u8"中文路径", u8"中文") && ends_with(u8"中文路径", u8"路径"), "UTF-8 字节须原样比较");
}

}  // namespace

int main() {
  try {
    array_views_borrow_storage();
    string_boundaries_match();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
