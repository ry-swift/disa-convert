#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"
#include "../src/gftp_semantic_bindings.hpp"

#include <algorithm>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

const SExprNode& resolve(const SExprNode& root, std::string_view path) {
  require(path.starts_with('$'), "绑定路径必须相对于当前footprint根");
  const auto* node = &root;
  path.remove_prefix(1);
  while (!path.empty()) {
    require(path.front() == '/', "AST路径必须使用零基子项下标");
    path.remove_prefix(1);
    const auto end = path.find('/');
    const auto index = static_cast<std::size_t>(std::stoul(std::string(path.substr(0, end))));
    require(node->is_list() && index < node->items.size(), "绑定路径必须指向真实存在的AST节点");
    node = &node->items[index];
    if (end == path.npos) break;
    path.remove_prefix(end);
  }
  return *node;
}

std::vector<std::string> paths(const std::vector<SemanticBinding>& bindings, std::string_view type,
                               std::string_view id) {
  std::vector<std::string> result;
  for (const auto& item : bindings)
    if (item.source_type == type && item.source_id == id) result.push_back(item.target_path);
  return result;
}

std::string property(const SExprNode& root, std::string_view key) {
  for (const auto& node : root.items)
    if (gftp_node_head(node) == "property" && node.items.size() > 2 && node.items[1].value == key)
      return node.items[2].value;
  throw std::runtime_error("缺少已授权语义property");
}

void one_to_many_and_roles_keep_source_identity() {
  FootprintIR footprint{.id = "root", .name = "bindings"};
  footprint.lines = {{.id = "segment-0", .start = {0, 0}, .end = {1, 0}, .layer = "F.SilkS", .source_id = "curve"},
                     {.id = "segment-1", .start = {1, 0}, .end = {1, 1}, .layer = "F.SilkS", .source_id = "curve"}};
  FootprintPadShapeIR shared{.size = {1, 1}, .shape = "circle", .source_id = "shared"};
  footprint.pad_stacks.push_back({.id = "stack", .name = "native-stack", .type = "SMDPad", .size = {1, 1},
      .shape = "circle", .layers = {"F.Cu", "F.Mask"},
      .layer_shapes = {{.layer = "F.Cu", .size = {1, 1}, .shape = "circle", .thermal_pad = shared,
                        .anti_pad = shared, .regular_source_id = "shared"}}});
  footprint.keepouts.push_back({.id = "region", .layer = "TopLayer", .shape = "Circle", .radius = 2});
  footprint.pads.push_back({.id = "pad", .number = "1", .pad_stack = "native-stack", .size = {1, 1},
                           .shape = "circle", .layers = {"F.Cu"}});
  footprint.semantics = {.root_type = "Footprint", .root_id = "root", .objects = {
      {.source_type = "Footprint", .source_id = "root", .tolerances = {{"DistanceTolerance", true, 1e-8}}},
      {.source_type = "FootprintLine", .source_id = "curve", .depth = 1},
      {.source_type = "PadShape", .source_id = "shared", .tolerances = {{"OffsetTolerance", false, -2}}}}};
  const auto parsed = parse_s_expr_document(serialize_gftp({.footprints = {footprint}}));
  require(parsed.expressions.size() == 1, "生成GFTP必须能独立回读");
  const auto& target = parsed.expressions.front();
  std::vector<SemanticBinding> region_bindings;
  for (std::size_t index = 0; index < target.items.size(); ++index)
    if (gftp_node_head(target.items[index]) == "keepout")
      gftp_bind(region_bindings, "FootprintRegion", "region", "$/" + std::to_string(index));
  const auto bindings = collect_gftp_semantic_bindings(target, footprint, region_bindings);
  const auto line_paths = paths(bindings, "FootprintLine", "curve");
  require(line_paths.size() == 2 && line_paths[0] != line_paths[1], "每个输出分段必须保留同一源FootprintLine归属");
  for (const auto& path : line_paths) require(gftp_node_head(resolve(target, path)) == "fp_line", "曲线只能绑实际线节点");
  const auto shape_paths = paths(bindings, "PadShape", "shared");
  require(shape_paths.size() == 4, "同一PadShape必须绑定铜层三角色和补全的mask形状");
  std::set<std::string> roles;
  for (const auto& path : shape_paths) roles.emplace(gftp_node_head(resolve(target, path)));
  require(roles == std::set<std::string>{"regularpad", "theramlpad", "antipad", "circle"},
          "PadShape必须指向实际角色包装；mask无包装时指向实际几何");
  require(gftp_node_head(resolve(target, paths(bindings, "PadStack", "stack").at(0))) == "gpadstack" &&
          gftp_node_head(resolve(target, paths(bindings, "FootprintRegion", "region").at(0))) == "keepout" &&
          gftp_node_head(resolve(target, paths(bindings, "Pad", "pad").at(0))) == "pad", "其他对象不能错绑节点角色");
  require(property(target, "DISA.Semantics/Footprint/root/Target") == "$", "根容差必须绑定当前footprint根");
  std::istringstream source_paths(property(target, "DISA.Semantics/PadShape/shared/Target"));
  std::string path;
  std::set<std::string> serialized_paths;
  while (source_paths >> path) { (void)resolve(target, path); serialized_paths.insert(path); }
  require(serialized_paths == std::set<std::string>(shape_paths.begin(), shape_paths.end()),
          "追加metadata后路径必须仍指向全部原生节点且不漂移");
  require(property(target, "DISA.Semantics/PadShape/shared/Tolerance/0/Limit") == "-2", "层焊盘容差值不得归零");
}

void attribute_roles_and_overwritten_values_do_not_cross_bind() {
  FootprintIR footprint{.id = "root", .name = "attributes"};
  footprint.attributes = {
      {.id = "old", .key = "Designator", .value = "old", .text = {.value = "old", .hidden = true}, .value_visible = false},
      {.id = "current", .key = "Designator", .value = "new", .text = {.value = "new"}},
      {.id = "name", .key = "Name", .value = "value", .text = {.value = "value"}},
      {.id = "text", .text = {.value = "annotation"}, .source_type = "FootprintText"}};
  footprint.properties.push_back({.key = "Name", .value = "value"});
  footprint.semantics = {.root_type = "Footprint", .root_id = "root", .objects = {
      {.source_type = "FootprintAttribute", .source_id = "old", .depth = 1}}};
  const auto target = parse_s_expr_document(serialize_gftp({.footprints = {footprint}})).expressions.front();
  const auto bindings = collect_gftp_semantic_bindings(target, footprint);
  const auto old = paths(bindings, "FootprintAttribute", "old");
  require(old.size() == 1 && resolve(target, old[0]).items.at(1).value == "user" &&
          resolve(target, old[0]).items.at(2).value == "old" &&
          property(target, "DISA.Semantics/FootprintAttribute/old/Target") == old[0],
          "前置同角色属性必须保留自己的user文字，不能覆盖或假绑reference");
  const auto reference = paths(bindings, "FootprintAttribute", "current");
  require(reference.size() == 1 && resolve(target, reference[0]).items.at(2).value == "new", "仅实际贡献者绑定reference");
  const auto name = paths(bindings, "FootprintAttribute", "name");
  require(name.size() == 2, "源属性应同时绑定其原生fp_text和业务property");
  const auto text = paths(bindings, "FootprintText", "text");
  require(text.size() == 1 && resolve(target, text[0]).items.at(2).value == "annotation" &&
          paths(bindings, "FootprintAttribute", "text").empty(), "FootprintText来源类型不能被角色投影改成Attribute");
}

void source_record_map_reaches_the_export_ir() {
  DisaFootprintRecordSet records;
  records.footprints.push_back({.id = "first", .name = "first"});
  records.footprints.push_back({.id = "second", .name = "second"});
  records.semantic_properties["second"] = {.root_type = "Footprint", .root_id = "second", .objects = {
      {.source_type = "Footprint", .source_id = "second", .tolerances = {{"AngleTolerance", false, 0.25}}}}};
  std::vector<FootprintDiagnostic> diagnostics;
  const auto package = footprint_package_from_disa_records(records, diagnostics);
  require(diagnostics.empty() && package.footprints.size() == 2 && package.footprints[0].semantics.objects.empty() &&
          package.footprints[1].semantics.root_id == "second" &&
          package.footprints[1].semantics.objects[0].tolerances[0].limit == 0.25,
          "多根记录投影必须按源root ID传递semantics，不得串入其他封装");
}
}  // namespace

int main() {
  try {
    one_to_many_and_roles_keep_source_identity();
    attribute_roles_and_overwritten_values_do_not_cross_bind();
    source_record_map_reaches_the_export_ir();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
