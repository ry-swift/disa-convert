#include "disa_semantic_properties.hpp"

#include "disa_geometry.hpp"
#include "disa_standard.hpp"
#include "disa_tolerance.hpp"
#include "disa_structure_semantics.hpp"
#include "disa_font_geometry.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <deque>
#include <limits>
#include <set>
#include <unordered_set>

namespace disa_converter::detail {
namespace {
std::string escaped(std::string_view value) {
  std::string result;
  for (const auto ch : value) result += ch == '~' ? "~0" : ch == '/' ? "~1" : std::string(1, ch);
  return result;
}
std::string precise(double value) {
  if (!std::isfinite(value)) throw std::runtime_error("语义数值必须有限");
  if (value == 0) return std::signbit(value) ? "-0" : "0";
  char buffer[64];
  const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value,
      std::chars_format::general, std::numeric_limits<double>::max_digits10);
  if (converted.ec != std::errc{}) throw std::runtime_error("语义数值无法无损编码");
  return {buffer, converted.ptr};
}
SExprNode atom(std::string value, bool quoted = false) {
  SExprNode node;
  node.atom_type = quoted ? SExprAtomType::String : SExprAtomType::Symbol;
  node.value = std::move(value);
  return node;
}
SExprNode list(std::vector<SExprNode> items) {
  SExprNode node;
  node.kind = SExprNodeKind::List;
  node.items = std::move(items);
  return node;
}
std::string text(const DisaXmlDocument& doc, std::size_t node) {
  std::string result;
  for (const auto child : doc.nodes[node].children)
    if (doc.nodes[child].type == DisaXmlNodeType::Text || doc.nodes[child].type == DisaXmlNodeType::CData)
      result += doc.nodes[child].text;
  const auto first = result.find_first_not_of(" \r\n\t");
  return first == result.npos ? "" : result.substr(first, result.find_last_not_of(" \r\n\t") - first + 1);
}
bool has_values(const SemanticObject& object) {
  return object.depth || object.fill_line_width || object.fill_style || object.pin_color || !object.tolerances.empty() ||
      object.attribute_key || object.attribute_value || object.key_visible || object.value_visible ||
      object.pad_stack_type || object.drill || object.region || object.image_layer || object.purpose || object.attachment ||
      object.symbol_structure || !object.pin_attributes.empty() || !object.text_definition.empty();
}
void validate_path(const SExprNode& root, const std::string& path) {
  const auto* node = &root;
  if (path.empty() || path.front() != '$') throw std::runtime_error("语义绑定缺少目标根路径");
  std::size_t offset = 1;
  while (offset < path.size()) {
    if (path[offset++] != '/') throw std::runtime_error("语义目标路径分隔符非法");
    const auto end = path.find('/', offset);
    const auto limit = end == std::string::npos ? path.size() : end;
    std::size_t index = 0;
    const auto parsed = std::from_chars(path.data() + offset, path.data() + limit, index);
    if (parsed.ec != std::errc{} || parsed.ptr != path.data() + limit || !node->is_list() || index >= node->items.size())
      throw std::runtime_error("语义目标路径不存在");
    node = &node->items[index];
    offset = limit;
  }
  if (!node->is_list()) throw std::runtime_error("语义目标必须是原生对象节点");
}
std::size_t quoted_bytes(std::string_view text) {
  std::size_t bytes = 2;
  for (const unsigned char ch : text)
    bytes += ch == '\\' || ch == '"' || ch == '\n' || ch == '\r' || ch == '\t' ? 2 :
        ch < 0x20 || ch == 0x7f ? 4 : 1;
  return bytes;
}
void consume(std::size_t& budget, std::size_t amount) {
  if (amount > budget) throw GeometryResourceLimit("目标原生对象及语义属性超过256MiB编码预算");
  budget -= amount;
}
void count_native(const SExprNode& root, std::size_t& budget) {
  std::vector<std::pair<const SExprNode*, std::size_t>> pending{{&root, 0}};
  while (!pending.empty()) {
    const auto [node, depth] = pending.back();
    pending.pop_back();
    // 覆盖括号、换行和最坏缩进，不先分配完整输出再检查上限。
    consume(budget, 8 + 2 * depth);
    if (node->is_atom()) consume(budget, node->atom_type == SExprAtomType::String ?
        quoted_bytes(node->value) : node->raw.empty() ? node->value.size() : node->raw.size());
    else for (const auto& item : node->items) pending.emplace_back(&item, depth + 1);
  }
}
std::vector<std::string> references(const DisaXmlDocument& doc, std::size_t object, std::size_t& work) {
  std::vector<std::string> refs;
  std::vector<std::pair<std::size_t, std::string>> pending{{object, doc.nodes[object].name}};
  while (!pending.empty()) {
    const auto [node, type] = std::move(pending.back());
    pending.pop_back();
    for (const auto child : doc.nodes[node].children) {
      if (work == 0) throw GeometryResourceLimit("语义属性引用遍历超过8M工作预算");
      --work;
      if (doc.nodes[child].type != DisaXmlNodeType::Element) continue;
      const auto fields = standard_fields();
      const auto field = std::find_if(fields.begin(), fields.end(), [&](const auto& f) {
        return f.owner == type && f.name == doc.nodes[child].name;
      });
      if (field == fields.end()) continue;
      if (field->type == "xs:IDREF") refs.push_back(text(doc, child));
      else if (std::any_of(fields.begin(), fields.end(), [&](const auto& f) { return f.owner == field->type; }))
        pending.emplace_back(child, field->type);
    }
  }
  return refs;
}
}  // namespace

std::unordered_map<std::string, SemanticProperties> collect_semantic_properties(
    const DisaXmlDocument& doc, bool footprint) {
  std::unordered_map<std::string, SemanticProperties> result;
  if (!doc.root_index) return result;
  const DisaEmbeddedFonts embedded_fonts(doc);
  std::unordered_map<std::string, std::size_t> ids;
  std::vector<std::size_t> objects;
  for (const auto node : doc.nodes[*doc.root_index].children) {
    if (doc.nodes[node].type != DisaXmlNodeType::Element) continue;
    objects.push_back(node);
    if (const auto id = disa_xml_text(doc, node, "ID")) ids.emplace(*id, node);
  }
  std::size_t work = kGeometryMaxWork;
  // 同一附件可被多个根复用；在复制载荷前限制累计体积，避免小输入放大内存。
  std::size_t attachment_source_budget = 256U * 1024U * 1024U;
  const std::string root_type = footprint ? "Footprint" : "Symbol";
  for (const auto root : objects) {
    if (doc.nodes[root].name != root_type) continue;
    const auto root_id = disa_xml_text(doc, root, "ID").value_or("");
    if (root_id.empty()) continue;
    SemanticProperties properties{.root_type = root_type, .root_id = root_id};
    std::vector<SemanticObject> graphic_owners;
    std::deque<std::size_t> pending{root};
    std::unordered_set<std::size_t> visited;
    if (!footprint && disa_xml_children(doc, root, "SubPart").empty())
      for (const auto node : objects)
        if (doc.nodes[node].name != "Symbol" && doc.nodes[node].name != "Footprint") pending.push_back(node);
    std::set<std::string> business_keys;
    while (!pending.empty()) {
      const auto node = pending.front();
      pending.pop_front();
      if (!visited.insert(node).second) continue;
      const auto id = disa_xml_text(doc, node, "ID");
      if (!id) continue;
      SemanticObject object{.source_type = doc.nodes[node].name, .source_id = *id,
          .depth = disa_xml_number(doc, node, "Depth"),
          .fill_line_width = disa_xml_number(doc, node, "FillLineWidth"),
          .pin_color = disa_xml_text(doc, node, "PinColor"),
          .tolerances = read_disa_tolerances(doc, node)};
      if (object.source_type == "SymbolShape") {
        const auto style = disa_xml_text(doc, node, "FillStyle");
        if (style && *style != "None" && *style != "Solid") object.fill_style = style;
      }
      if (object.source_type == "Symbol") {
        const auto purpose = disa_xml_text(doc, node, "Purpose");
        if (purpose == "Drawing" || purpose == "Netflag" || purpose == "Netport") object.purpose = purpose;
      }
      if (object.source_type == "SymbolAttachment") {
        auto source = disa_xml_text(doc, node, "Source").value_or("");
        const auto board = disa_xml_text(doc, node, "Board").value_or("");
        const auto found = ids.find(board);
        if (found == ids.end() || doc.nodes[found->second].name != "Rectangle")
          throw std::runtime_error("附件Board矩形不存在");
        if (source.size() > attachment_source_budget || board.size() > attachment_source_budget - source.size())
          throw GeometryResourceLimit("附件跨根载荷保留超过256MiB累计预算");
        attachment_source_budget -= source.size() + board.size();
        const auto at = found->second;
        SemanticAttachmentMetadata attachment{
          .source = std::move(source), .board = board,
          .mirror = disa_xml_bool(doc, node, "Mirror").value_or(false),
          .keep_ratio = disa_xml_bool(doc, node, "KeepRatio").value_or(false),
          .width = disa_xml_number(doc, at, "Width").value_or(0),
          .height = disa_xml_number(doc, at, "Height").value_or(0),
          .rotation = disa_xml_number(doc, at, "Rotation").value_or(0),
          .chamfer_x = disa_xml_number(doc, at, "ChamferX").value_or(0),
          .chamfer_y = disa_xml_number(doc, at, "ChamferY").value_or(0)};
        const auto position = disa_xml_children(doc, at, "Position");
        if (!position.empty()) {
          attachment.x = disa_xml_number(doc, position.front(), "X").value_or(0);
          attachment.y = disa_xml_number(doc, position.front(), "Y").value_or(0);
        }
        constexpr std::string_view corners[]{"ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL"};
        for (std::size_t index = 0; index < attachment.corners.size(); ++index)
          attachment.corners[index] = disa_xml_text(doc, at, corners[index]).value_or("");
        object.attachment = std::move(attachment);
      }
      if (object.source_type == "FootprintAttribute") {
        object.attribute_key = disa_xml_text(doc, node, "Key").value_or("");
        object.attribute_value = disa_xml_text(doc, node, "Value").value_or("");
        object.key_visible = disa_xml_bool(doc, node, "KeyVisible");
        object.value_visible = disa_xml_bool(doc, node, "ValueVisible");
      }
      if (object.source_type == "PadStack") {
        object.pad_stack_type = disa_xml_text(doc, node, "PadStackType");
        const auto drills = disa_xml_children(doc, node, "Drill");
        if (!drills.empty()) {
          SemanticDrillMetadata metadata;
          const auto tolerance = disa_xml_children(doc, drills.front(), "HoleTolerance");
          if (!tolerance.empty()) {
            metadata.tolerance_x = disa_xml_number(doc, tolerance.front(), "X");
            metadata.tolerance_y = disa_xml_number(doc, tolerance.front(), "Y");
          }
          const auto figures = disa_xml_children(doc, drills.front(), "DrillFigure");
          if (!figures.empty()) metadata.figure = SemanticDrillFigure{
            .type = disa_xml_text(doc, figures.front(), "DrillFigureType").value_or(""),
            .characters = disa_xml_text(doc, figures.front(), "Characters").value_or(""),
            .width = disa_xml_number(doc, figures.front(), "Width"),
            .height = disa_xml_number(doc, figures.front(), "Height")};
          if (metadata.tolerance_x || metadata.tolerance_y || metadata.figure)
            object.drill = std::move(metadata);
        }
      }
      if (object.source_type == "FootprintRegion") {
        SemanticRegionRules rules{
          .type = disa_xml_text(doc, node, "RegionType").value_or(""),
          .layer = disa_xml_text(doc, node, "Layer").value_or("")};
        for (const auto option : disa_xml_children(doc, node, "ProhibitedOption"))
          rules.prohibited_options.push_back(text(doc, option));
        object.region = std::move(rules);
      }
      if (object.source_type == "FootprintImage") {
        object.image_layer = disa_xml_text(doc, node, "Layer").value_or("");
        object.image_mirrored = disa_xml_bool(doc, node, "Mirror");
        object.image_keep_ratio = disa_xml_bool(doc, node, "KeepRatio");
      }
      read_structure_semantics(doc, node, object);
      if (object.attribute_key) consume(attachment_source_budget, object.attribute_key->size());
      if (object.attribute_value) consume(attachment_source_budget, object.attribute_value->size());
      for (const auto& ref : object.pin_attributes) consume(attachment_source_budget, ref.size());
      if (object.symbol_structure) for (const auto& part : object.symbol_structure->subparts) {
        consume(attachment_source_budget, part.name.size() + (part.mode ? part.mode->size() : 0));
        for (const auto& ref : part.shapes) consume(attachment_source_budget, ref.size());
      }
      if (object.source_type == "SymbolText" || object.source_type == "FootprintText" ||
          object.source_type == "SymbolAttribute" || object.source_type == "FootprintAttribute") {
        const auto source = ids.find(disa_xml_text(doc, node, "Text").value_or(""));
        if (source != ids.end() && embedded_fonts.matches(source->second))
          object.text_definition = embedded_fonts.definition(source->second);
        for (const auto& [key, value] : object.text_definition)
          consume(attachment_source_budget, key.size() + value.size());
      }
      if (object.pin_color)
        std::transform(object.pin_color->begin(), object.pin_color->end(), object.pin_color->begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
      if (has_values(object)) properties.objects.push_back(std::move(object));
      else if (object.source_type == "SymbolShape" || object.source_type == "SymbolText" ||
               object.source_type == "SymbolAttachment" || object.source_type == "FootprintLine" ||
               object.source_type == "FootprintRegion" || object.source_type == "FootprintImage" || object.source_type == "FootprintText")
        graphic_owners.push_back(std::move(object));
      if (doc.nodes[node].name == "SymbolAttribute" || doc.nodes[node].name == "FootprintAttribute")
        business_keys.insert(disa_xml_text(doc, node, "Key").value_or(""));
      for (const auto& ref : references(doc, node, work))
        if (const auto found = ids.find(ref); found != ids.end()) pending.push_back(found->second);
    }
    if (std::any_of(properties.objects.begin(), properties.objects.end(), [](const auto& item) { return !item.text_definition.empty() || item.fill_style; }))
      for (auto& item : graphic_owners) properties.objects.push_back(std::move(item));
    while (std::any_of(business_keys.begin(), business_keys.end(), [&](const auto& key) {
      return key == properties.prefix || key.starts_with(properties.prefix + "/");
    })) properties.prefix += '_';
    result.emplace(properties.root_id, std::move(properties));
  }
  return result;
}

void append_semantic_properties(SExprNode& target, const SemanticProperties& properties,
                               std::span<const SemanticBinding> bindings, bool symbol_format,
                               std::size_t* remaining_output_bytes) {
  std::size_t local_budget = 256U * 1024U * 1024U;
  auto& output_budget = remaining_output_bytes ? *remaining_output_bytes : local_budget;
  count_native(target, output_budget);
  if (properties.objects.empty()) return;
  std::unordered_map<std::string, std::set<std::string>> targets_by_owner;
  for (const auto& binding : bindings) {
    validate_path(target, binding.target_path);
    targets_by_owner[binding.source_type + "/" + escaped(binding.source_id)].insert(binding.target_path);
  }
  std::set<std::string> keys;
  std::size_t next_id = 0;
  for (const auto& child : target.items) {
    if (!child.is_list() || child.items.size() < 3 || child.items[0].value != "property") continue;
    keys.insert(child.items[1].value);
    for (const auto& field : child.items)
      if (field.is_list() && field.items.size() == 2 && field.items[0].value == "id") {
        std::size_t id = 0;
        const auto parsed = std::from_chars(field.items[1].value.data(),
            field.items[1].value.data() + field.items[1].value.size(), id);
        if (parsed.ec == std::errc{}) next_id = std::max(next_id, id + 1);
      }
  }
  const auto append = [&](const std::string& key, const std::string& value) {
    if (keys.contains(key)) throw std::runtime_error("源业务属性与语义属性键冲突: " + key);
    std::vector<SExprNode> items{atom("property"), atom(key, true), atom(value, true)};
    if (symbol_format) {
      items.push_back(list({atom("id"), atom(std::to_string(next_id++))}));
      items.push_back(list({atom("at"), atom("0"), atom("0"), atom("0")}));
      items.push_back(list({atom("effects"), atom("hide")}));
    }
    target.items.push_back(list(std::move(items)));
  };
  const auto emit_all = [&](const auto& emit) {
  emit(properties.prefix + "/Version", "1");
  for (const auto& object : properties.objects) {
    const auto base = properties.prefix + "/" + object.source_type + "/" + escaped(object.source_id) + "/";
    auto paths = targets_by_owner[object.source_type + "/" + escaped(object.source_id)];
    if (object.source_type == properties.root_type && object.source_id == properties.root_id) paths.insert("$");
    std::string targets;
    for (const auto& path : paths) { if (!targets.empty()) targets += ' '; targets += path; }
    emit(base + "Target", targets.empty() ? "-" : targets);
    for (const auto& [key, value] : object.text_definition) emit(base + "EmbeddedFont/" + key, value);
    emit_structure_semantics(object, [&](const auto& key, const auto& value) { emit(base + key, value); },
        [&](std::size_t index) {
          std::string result;
          for (const auto& path : targets_by_owner["SubPart/" + std::to_string(index)]) {
            if (!result.empty()) result += ' ';
            result += path;
          }
          if (result.empty()) throw std::runtime_error("子件语义缺少原生目标绑定");
          return result;
        });
    if (object.depth) emit(base + "Depth", precise(*object.depth));
    if (object.fill_line_width) emit(base + "FillLineWidth", precise(*object.fill_line_width));
    if (object.fill_style) emit(base + "FillStyle", *object.fill_style);
    if (object.pin_color) emit(base + "PinColor", *object.pin_color);
    if (object.purpose) emit(base + "Purpose", *object.purpose);
    if (object.attachment) {
      const auto& attachment = *object.attachment;
      emit(base + "Source", attachment.source);
      emit(base + "Board", attachment.board);
      emit(base + "Mirror", attachment.mirror ? "true" : "false");
      emit(base + "KeepRatio", attachment.keep_ratio ? "true" : "false");
      emit(base + "Board/X", precise(attachment.x));
      emit(base + "Board/Y", precise(attachment.y));
      emit(base + "Board/Width", precise(attachment.width));
      emit(base + "Board/Height", precise(attachment.height));
      emit(base + "Board/Rotation", precise(attachment.rotation));
      emit(base + "Board/ChamferX", precise(attachment.chamfer_x));
      emit(base + "Board/ChamferY", precise(attachment.chamfer_y));
      constexpr std::string_view corners[]{"ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL"};
      for (std::size_t index = 0; index < attachment.corners.size(); ++index)
        emit(base + "Board/" + std::string(corners[index]), attachment.corners[index]);
    }
    if (object.attribute_key) emit(base + "Key", *object.attribute_key);
    if (object.attribute_value) emit(base + "Value", *object.attribute_value);
    if (object.key_visible) emit(base + "KeyVisible", *object.key_visible ? "true" : "false");
    if (object.value_visible) emit(base + "ValueVisible", *object.value_visible ? "true" : "false");
    if (object.pad_stack_type) emit(base + "PadStackType", *object.pad_stack_type);
    if (object.drill) {
      const auto& drill = *object.drill;
      if (drill.tolerance_x) emit(base + "Drill/HoleTolerance/X", precise(*drill.tolerance_x));
      if (drill.tolerance_y) emit(base + "Drill/HoleTolerance/Y", precise(*drill.tolerance_y));
      if (drill.figure) {
        emit(base + "Drill/Figure/Type", drill.figure->type);
        emit(base + "Drill/Figure/Characters", drill.figure->characters);
        if (drill.figure->width) emit(base + "Drill/Figure/Width", precise(*drill.figure->width));
        if (drill.figure->height) emit(base + "Drill/Figure/Height", precise(*drill.figure->height));
      }
    }
    if (object.region) {
      emit(base + "RegionType", object.region->type);
      emit(base + "Layer", object.region->layer);
      for (std::size_t i = 0; i < object.region->prohibited_options.size(); ++i)
        emit(base + "ProhibitedOption/" + std::to_string(i), object.region->prohibited_options[i]);
    }
    if (object.image_layer) emit(base + "Layer", *object.image_layer);
    if (object.image_mirrored) emit(base + "Mirror", *object.image_mirrored ? "true" : "false");
    if (object.image_keep_ratio) emit(base + "KeepRatio", *object.image_keep_ratio ? "true" : "false");
    for (std::size_t index = 0; index < object.tolerances.size(); ++index) {
      const auto& tolerance = object.tolerances[index];
      const auto prefix = base + "Tolerance/" + std::to_string(index) + "/";
      emit(prefix + "Type", tolerance.type);
      emit(prefix + "IsZero", tolerance.is_zero ? "true" : "false");
      emit(prefix + "Limit", precise(tolerance.limit));
    }
  }
  };
  std::unordered_set<std::string> owners;
  for (const auto& object : properties.objects)
    if (!owners.insert(object.source_type + "/" + escaped(object.source_id)).second)
      throw std::runtime_error("语义所属对象重复");
  emit_all([&](const std::string& key, const std::string& value) {
    if (key.size() > 1024U * 1024U || value.size() > 1024U * 1024U)
      throw GeometryResourceLimit("语义属性键或值超过目标单atom预算");
    consume(output_budget, 128 + quoted_bytes(key) + quoted_bytes(value));
  });
  emit_all(append);
}
}  // namespace disa_converter::detail
