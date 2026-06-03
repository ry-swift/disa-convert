#pragma once

#include "kicad_interop/symbol.hpp"

#include <cstddef>
#include <exception>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop::detail {

// KiCad/GSch parser 共享的 CST 访问工具只处理语法层事实：list head、atom、数字和未知子 list。
// 领域含义仍留在各 parser 自己解释，避免一个格式的特殊规则污染另一个格式。
inline bool list_has_head(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().is_atom() &&
         node.items.front().value == head;
}

inline std::string list_head(const SExprNode& list) {
  return list.is_list() && !list.items.empty() && list.items.front().is_atom() ? list.items.front().value : "";
}

inline const SExprNode* atom_at(const SExprNode& list, std::size_t index) {
  if (!list.is_list() || index >= list.items.size() || !list.items[index].is_atom()) {
    return nullptr;
  }
  return &list.items[index];
}

inline std::optional<std::string> atom_value(const SExprNode& list, std::size_t index) {
  const auto* atom = atom_at(list, index);
  return atom ? std::optional<std::string>(atom->value) : std::nullopt;
}

inline std::optional<double> number_value(const SExprNode& list, std::size_t index) {
  const auto value = atom_value(list, index);
  if (!value) {
    return std::nullopt;
  }
  try {
    std::size_t parsed = 0;
    const double result = std::stod(*value, &parsed);
    return parsed == value->size() ? std::optional<double>(result) : std::nullopt;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

inline std::optional<bool> boolean_atom_value(const SExprNode& list, std::size_t index) {
  const auto value = atom_value(list, index);
  if (value && *value == "yes") {
    return true;
  }
  if (value && *value == "no") {
    return false;
  }
  return std::nullopt;
}

inline bool has_flag_atom(const SExprNode& list, std::string_view head) {
  if (!list.is_list()) {
    return false;
  }
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list.items[index].is_atom() && list.items[index].value == head) {
      return true;
    }
  }
  return false;
}

inline const SExprNode* first_child_list(const SExprNode& list, std::string_view head) {
  if (!list.is_list()) {
    return nullptr;
  }
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, head)) {
      return &child;
    }
  }
  return nullptr;
}

inline std::optional<bool> optional_boolean_child(const SExprNode& list, std::string_view head) {
  const auto* child = first_child_list(list, head);
  return child ? boolean_atom_value(*child, 1) : std::nullopt;
}

inline std::optional<bool> optional_boolean_or_flag_child(const SExprNode& list, std::string_view head) {
  const auto explicit_value = optional_boolean_child(list, head);
  if (explicit_value) {
    return explicit_value;
  }
  return has_flag_atom(list, head) ? std::optional<bool>(true) : std::nullopt;
}

inline bool is_known(std::string_view head, std::initializer_list<std::string_view> known) {
  for (const auto item : known) {
    if (item == head) {
      return true;
    }
  }
  return false;
}

inline std::vector<UnknownKiCadEntry> collect_unknown_entries(
    const SExprNode& list,
    std::initializer_list<std::string_view> known) {
  std::vector<UnknownKiCadEntry> entries;
  if (!list.is_list()) {
    return entries;
  }
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (child.is_list()) {
      const auto head = list_head(child);
      if (!head.empty() && !is_known(head, known)) {
        entries.push_back({head, child});
      }
    }
  }
  return entries;
}

}  // namespace kicad_interop::detail
