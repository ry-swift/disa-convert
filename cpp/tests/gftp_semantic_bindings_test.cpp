#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/string_utils.hpp"
#include "../src/gftp_semantic_bindings.hpp"

#include <algorithm>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

const SExprNode& resolve(const SExprNode& root, std::string_view path) {
  require(starts_with(path, '$'), "绑定路径必须相对于当前footprint根");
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
  FootprintIR footprint{};
  footprint.id = "root"; footprint.name = "bindings";
  footprint.lines = {{"segment-0", {}, {0, 0}, {1, 0}, "F.SilkS", 0, "curve", {}},
                     {"segment-1", {}, {1, 0}, {1, 1}, "F.SilkS", 0, "curve", {}}};
  FootprintPadShapeIR shared{};
  shared.size = {1, 1}; shared.shape = "circle"; shared.source_id = "shared";
  FootprintPadStackIR stack{};
  stack.id = "stack"; stack.name = "native-stack"; stack.type = "SMDPad"; stack.size = {1, 1};
  stack.shape = "circle"; stack.layers = {"F.Cu", "F.Mask"};
  FootprintPadStackLayerIR layer{};
  layer.layer = "F.Cu"; layer.size = {1, 1}; layer.shape = "circle";
  layer.thermal_pad = shared; layer.anti_pad = shared; layer.regular_source_id = "shared";
  stack.layer_shapes = {layer};
  footprint.pad_stacks.push_back(std::move(stack));
  FootprintKeepoutIR keepout{};
  keepout.id = "region"; keepout.layer = "TopLayer"; keepout.shape = "Circle"; keepout.radius = 2;
  footprint.keepouts.push_back(std::move(keepout));
  FootprintPadIR pad{};
  pad.id = "pad"; pad.number = "1"; pad.pad_stack = "native-stack"; pad.size = {1, 1};
  pad.shape = "circle"; pad.layers = {"F.Cu"};
  footprint.pads.push_back(std::move(pad));
  footprint.semantics.root_type = "Footprint"; footprint.semantics.root_id = "root";
  SemanticObject root_semantics{};
  root_semantics.source_type = "Footprint"; root_semantics.source_id = "root";
  root_semantics.tolerances = {{"DistanceTolerance", true, 1e-8}};
  SemanticObject line_semantics{};
  line_semantics.source_type = "FootprintLine"; line_semantics.source_id = "curve"; line_semantics.depth = 1;
  SemanticObject pad_semantics{};
  pad_semantics.source_type = "PadShape"; pad_semantics.source_id = "shared";
  pad_semantics.tolerances = {{"OffsetTolerance", false, -2}};
  footprint.semantics.objects = {root_semantics, line_semantics, pad_semantics};
  const auto parsed = parse_s_expr_document(serialize_gftp({{footprint}}));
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
  FootprintIR footprint{};
  footprint.id = "root"; footprint.name = "attributes";
  FootprintAttributeIR old_attribute{};
  old_attribute.id = "old"; old_attribute.key = "Designator"; old_attribute.value = "old";
  old_attribute.text.value = "old"; old_attribute.text.hidden = true; old_attribute.value_visible = false;
  FootprintAttributeIR current_attribute{};
  current_attribute.id = "current"; current_attribute.key = "Designator"; current_attribute.value = "new";
  current_attribute.text.value = "new";
  FootprintAttributeIR name_attribute{};
  name_attribute.id = "name"; name_attribute.key = "Name"; name_attribute.value = "value";
  name_attribute.text.value = "value";
  FootprintAttributeIR annotation{};
  annotation.id = "text"; annotation.text.value = "annotation"; annotation.source_type = "FootprintText";
  footprint.attributes = {old_attribute, current_attribute, name_attribute, annotation};
  footprint.properties.push_back({"Name", "value"});
  footprint.semantics.root_type = "Footprint"; footprint.semantics.root_id = "root";
  SemanticObject semantics{};
  semantics.source_type = "FootprintAttribute"; semantics.source_id = "old"; semantics.depth = 1;
  footprint.semantics.objects = {semantics};
  const auto target = parse_s_expr_document(serialize_gftp({{footprint}})).expressions.front();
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
  records.footprints.push_back({"first", "first", {}, {}});
  records.footprints.push_back({"second", "second", {}, {}});
  SemanticProperties semantics{};
  semantics.root_type = "Footprint"; semantics.root_id = "second";
  SemanticObject object{};
  object.source_type = "Footprint"; object.source_id = "second";
  object.tolerances = {{"AngleTolerance", false, 0.25}};
  semantics.objects = {object};
  records.semantic_properties["second"] = std::move(semantics);
  std::vector<FootprintDiagnostic> diagnostics;
  const auto package = footprint_package_from_disa_records(records, diagnostics);
  require(diagnostics.empty() && package.footprints.size() == 2 && package.footprints[0].semantics.objects.empty() &&
          package.footprints[1].semantics.root_id == "second" &&
          package.footprints[1].semantics.objects[0].tolerances[0].limit == 0.25,
          "多根记录投影必须按源root ID传递semantics，不得串入其他封装");
}

void key_labels_keep_hidden_values_and_distinct_uses() {
  DisaFootprintRecordSet records;
  records.footprints.push_back({"fp", "key-label", {}, {"a", "b", "b"}});
  records.texts.push_back({"text", {}, "RefDes", {2, 3, 0}, 1.2, "", false, false, {}});
  for (const auto* id : {"a", "b"})
    records.attributes.push_back({id, {}, "Designator", std::string("?") + id,
        "TopSilkscreenLayer", "text", false, "FootprintAttribute", true});
  std::vector<FootprintDiagnostic> diagnostics;
  const auto package = footprint_package_from_disa_records(records, diagnostics);
  require(diagnostics.empty(), "键单独显示必须可投影");
  const auto& footprint = package.footprints.front();
  const auto target = parse_s_expr_document(serialize_gftp(package)).expressions.front();
  const auto bindings = collect_gftp_semantic_bindings(target, footprint);
  require(paths(bindings, "FootprintAttribute", "a").size() == 1 &&
          paths(bindings, "FootprintAttribute", "b").size() == 3,
          "每次可见键标签和最终隐藏reference必须绑定实际来源");
  std::set<std::string> stamps;
  int labels = 0;
  for (const auto& node : target.items) {
    if (gftp_node_head(node) != "fp_text") continue;
    const bool hidden = std::any_of(node.items.begin(), node.items.end(), [](const auto& part) {
      return part.is_atom() && part.value == "hide";
    });
    if (node.items[1].value == "reference")
      require(node.items[2].value == "?b" && hidden, "真实位号必须保持原值并隐藏");
    if (node.items[1].value == "user") {
      ++labels;
      require(node.items[2].value == "RefDes" && !hidden, "键别名必须作为可见user文字保留");
    }
    require(stamps.emplace(gftp_child_value(node, "tstamp")).second, "复用文字和隐藏值不得重用tstamp");
  }
  require(labels == 3, "重复Shapes引用不能丢失某次键显示");
}
}  // namespace

int main() {
  try {
    one_to_many_and_roles_keep_source_identity();
    attribute_roles_and_overwritten_values_do_not_cross_bind();
    source_record_map_reaches_the_export_ir();
    key_labels_keep_hidden_values_and_distinct_uses();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
