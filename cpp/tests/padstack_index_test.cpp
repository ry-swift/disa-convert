#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {
using namespace disa_converter;

void require(bool value, const std::string& message) {
  if (!value) throw std::runtime_error(message);
}

FootprintPadStackIR stack(std::string id, std::string name, double offset = 0.0) {
  FootprintPadStackIR result{};
  result.id = std::move(id); result.name = std::move(name); result.type = "smd"; result.size = {1, 1};
  result.layers = {"F.Cu"};
  FootprintPadStackLayerIR layer{};
  layer.layer = "F.Cu"; layer.size = {1, 1}; layer.offset = {offset, offset};
  result.layer_shapes = {std::move(layer)};
  return result;
}

FootprintPadIR pad(std::string reference) {
  FootprintPadIR result{};
  result.id = "p"; result.number = "1"; result.pad_stack = std::move(reference);
  result.at = {10, 20, 0}; result.size = {1, 1}; result.layers = {"F.Cu"};
  return result;
}

FootprintPackageIR package(std::vector<FootprintPadStackIR> stacks, std::vector<FootprintPadIR> pads) {
  FootprintIR footprint{};
  footprint.name = "index-test"; footprint.pad_stacks = std::move(stacks); footprint.pads = std::move(pads);
  FootprintPackageIR result;
  result.footprints.push_back(std::move(footprint));
  return result;
}

const SExprNode& child(const SExprNode& node, std::string_view name) {
  for (const auto& item : node.items)
    if (item.is_list() && !item.items.empty() && item.items.front().value == name) return item;
  throw std::runtime_error("缺少目标节点: " + std::string(name));
}

std::size_t count(const std::string& text, const std::string& token) {
  std::size_t found = 0, offset = 0;
  while ((offset = text.find(token, offset)) != text.npos) {
    ++found;
    offset += token.size();
  }
  return found;
}

void expect_binding(const FootprintPackageIR& input, const std::string& name, double x, double y) {
  const auto document = parse_s_expr_document(serialize_gftp(input));
  const auto& exported_pad = child(document.expressions.front(), "pad");
  require(child(exported_pad, "padstack_name").items.at(1).value == name, "焊盘栈绑定优先级变化");
  const auto& at = child(exported_pad, "at");
  require(at.items.at(1).value == format_s_expr_decimal(x) &&
          at.items.at(2).value == format_s_expr_decimal(y), "焊盘中心偏移变化");
}

void serializer_names_precede_ids_and_duplicates_keep_first() {
  expect_binding(package({stack("wanted", "earlier", 1), stack("other", "wanted", 2)}, {pad("wanted")}),
                 "wanted", 12, -22);
  expect_binding(package({stack("wanted", "first", 1), stack("wanted", "later", 2)}, {pad("wanted")}),
                 "first", 11, -21);
  expect_binding(package({stack("one", "same", 1), stack("two", "same", 2)}, {pad("same")}),
                 "same", 11, -21);
  const auto duplicate = package({stack("one", "same", 1), stack("two", "same", 2)}, {pad("two")});
  expect_binding(duplicate, "two", 10, -20);
  require(count(serialize_gftp(duplicate), "(gpadstack") == 2, "被同名去重的 ID 应沿用合成栈行为");
  expect_binding(package({stack("", "", 1)}, {pad("padstack")}), "padstack", 11, -21);
  expect_binding(package({}, {pad("")}), "padstack-p", 10, -20);
  const auto empty = parse_s_expr_document(serialize_gftp({}));
  require(empty.expressions.front().items.at(1).value == "footprint",
          "空包序列化的默认名称变化");
}

void validator_uses_first_name_or_id_match() {
  auto first = stack("wanted", "earlier");
  auto later = stack("other", "wanted");
  later.drill_size = Point2D{0.5, 0.5};
  auto through = pad("wanted");
  through.type = "thru_hole";
  const auto blocked = export_gftp(package({first, later}, {through}));
  require(!blocked.ok && blocked.diagnostics.front().code == "UNSUPPORTED_GFTP_PADSTACK",
          "校验应选择前面的 ID 匹配，保留缺孔阻断");
  require(export_gftp(package({later, first}, {through})).ok, "交换顺序后应选择前面的名称匹配");
  later.id = first.id;
  later.name = first.name;
  require(!export_gftp(package({first, later}, {through})).ok, "重复 ID 和名称的校验必须首项胜出");
  auto empty = stack("", "");
  empty.drill_size = Point2D{0.5, 0.5};
  through.pad_stack.clear();
  require(!export_gftp(package({empty}, {through})).ok, "空引用不应误绑定空名称或 ID");
}

DisaFootprintRecordSet records(std::size_t size, bool unique) {
  DisaFootprintRecordSet result;
  result.rectangles.push_back({"rectangle", {-0.5, 0.5}, 1, 1});
  result.pad_shapes.push_back({"shape", {"rectangle"}});
  DisaFootprintRecord footprint{"footprint", "projection-test", {}, {}};
  for (std::size_t index = 0; index < size; ++index) {
    const auto id = "s" + std::to_string(unique ? index : 0);
    if (unique || index == 0)
      result.pad_stacks.push_back({id, id, "SMDPad", {{"TopLayer", "shape", {}, {}}}, {}});
    const auto pad_id = "p" + std::to_string(index);
    result.pads.push_back({pad_id, {}, {}, std::to_string(index), id});
    footprint.pads.push_back(pad_id);
  }
  result.footprints.push_back(std::move(footprint));
  return result;
}

void projection_keeps_conflict_order_and_record_last_id() {
  auto source = records(4, true);
  source.pad_stacks[1].name = "s0";
  source.pads[2].pad_stack = "s0";
  source.pads[3].pad_stack = "s0";
  std::vector<FootprintDiagnostic> diagnostics;
  const auto projected = footprint_package_from_disa_records(source, diagnostics);
  require(projected.footprints.front().pad_stacks.size() == 1 &&
          projected.footprints.front().pads.size() == 3, "同名同 ID 重用，不同 ID 同名阻断");
  require(diagnostics.size() == 1 && diagnostics[0].code == "TARGET_SEMANTICS_UNCONFIRMED" &&
          diagnostics[0].path == "$.PadStack.s1.Name", "精确矩形投影不应再生成历史偏移告警");
  source = records(1, false);
  auto last = source.pad_stacks.front();
  last.name = "last-record";
  source.pad_stacks.push_back(std::move(last));
  diagnostics.clear();
  const auto duplicate_id = footprint_package_from_disa_records(source, diagnostics);
  require(duplicate_id.footprints.front().pad_stacks.front().name == "last-record",
          "DISA 记录 ID 索引的末项胜出行为变化");
}

void large_shared_and_unique_stacks_preserve_counts_and_order() {
  for (const std::size_t size : {500U, 2000U, 4000U}) {
    for (const bool unique : {false, true}) {
      std::vector<FootprintDiagnostic> diagnostics;
      const auto projected = footprint_package_from_disa_records(records(size, unique), diagnostics);
      const auto& footprint = projected.footprints.front();
      require(footprint.pads.size() == size && footprint.pad_stacks.size() == (unique ? size : 1),
              "大封装投影丢失焊盘或栈");
      require(diagnostics.empty(), "精确居中矩形不应产生有损兼容告警");
      require(footprint.pads.front().id == "p0" && footprint.pads.back().id == "p" + std::to_string(size - 1),
              "哈希索引改变源焊盘顺序");
      const auto exported = export_gftp(projected);
      require(exported.ok && count(exported.content, "(gpadstack") == (unique ? size : 1) &&
              count(exported.content, "(padstack_name") == size, "大封装导出丢失绑定");
      require(footprint.pad_stacks.front().name == "s0" &&
              (!unique || footprint.pad_stacks.back().name == "s" + std::to_string(size - 1)),
              "源栈顺序变化");
    }
  }
}
}  // namespace

int main() {
  try {
    serializer_names_precede_ids_and_duplicates_keep_first();
    validator_uses_first_name_or_id_match();
    projection_keeps_conflict_order_and_record_last_id();
    large_shared_and_unique_stacks_preserve_counts_and_order();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
