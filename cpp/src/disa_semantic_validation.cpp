#include "disa_semantics.hpp"
#include "disa_converter/string_utils.hpp"
#include "disa_standard.hpp"
#include "disa_source_constraints.hpp"
#include "disa_compatibility.hpp"
#include "disa_footprint_props.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <unordered_map>
#include <unordered_set>

namespace disa_converter::detail {
namespace {
std::string trim(std::string text) {
  const auto first = text.find_first_not_of(" \r\n\t");
  if (first == text.npos) return {};
  return text.substr(first, text.find_last_not_of(" \r\n\t") - first + 1);
}
bool member(std::string_view values, std::string_view item) {
  while (!values.empty()) {
    const auto end = values.find('|');
    if (values.substr(0, end) == item) return true;
    if (end == values.npos) break;
    values.remove_prefix(end + 1);
  }
  return false;
}
std::string content(const DisaXmlDocument& doc, std::size_t node) {
  std::string out;
  for (auto child : doc.nodes[node].children)
    if (doc.nodes[child].type == DisaXmlNodeType::Text || doc.nodes[child].type == DisaXmlNodeType::CData)
      out += doc.nodes[child].text;
  return out;
}
// XSD 的 IDREF 没有记录目标类型；按正文中的继承关系检查已知角色。
std::string_view reference_types(std::string_view owner, std::string_view field) {
  if (field == "FontDefinition") return "FontDefinition";
  if (field == "Board") return "Rectangle";
  if (owner == "Pin") return "SymbolAttribute";
  if (field == "Text") return "Text2D|FontSubsetting";
  if (owner == "SubPart") return "SymbolShape|SymbolText|SymbolAttribute|Pin|SymbolAttachment";
  if (owner == "Footprint" && field == "Shapes")
    return "FootprintLine|FootprintRegion|FootprintAttribute|FootprintText|FootprintImage";
  if (owner == "Footprint") return "Pad";
  if (owner == "Pad") return "PadStack";
  if (owner == "LayerPadShape") return "PadShape";
  // 4001.11 表2/表4的 Curve 仅允许 Curve2D，Loop2D 与 Face2D 是独立基类。
  if (owner == "Polycurve2D" && field == "Curve")
    return "LineSegment2D|Arc2D|EllipticArc2D|BezierCurve2D|Rectangle";
  if (owner == "Stroke" && field == "Curve")
    return "LineSegment2D|Arc2D|EllipticArc2D|BezierCurve2D";
  if (owner == "FootprintRegion" || owner == "FootprintImage" || owner == "FontSubsetting")
    return "Polygon2D|Donut|Stroke";
  if (owner == "Polygon2D") return "Circle2D|Ellipse2D|Polycurve2D|Rectangle|NGON";
  // 22 §4.2.4 的 Shape 使用环/曲线显示规则；不能把 Face2D 的孔面混入该角色。
  if (owner == "SymbolShape")
    return "LineSegment2D|Arc2D|Circle2D|Ellipse2D|EllipticArc2D|BezierCurve2D|Polycurve2D|Rectangle|NGON";
  return "LineSegment2D|Arc2D|Circle2D|Ellipse2D|EllipticArc2D|BezierCurve2D|Polycurve2D|Polygon2D|Rectangle|Donut|NGON|Stroke";
}
}  // namespace

SemanticDocument read_semantic_document(std::string_view source, bool footprint, const DisaXmlLimits& limits) {
  SemanticDocument result;
  result.footprint = footprint;
  result.xml = parse_disa_xml_document(source, limits);
  for (const auto& d : result.xml.diagnostics)
    result.diagnostics.push_back({d.severity, d.code, d.message + " (" + d.path + ")", "parser"});
  if (!result.diagnostics.empty() || !result.xml.root_index) return result;
  // 规范名只用于标准校验；原树的 QName 和路径留给业务层独立检查。
  const auto& doc = result.xml;
  std::vector<std::string> names(doc.nodes.size());
  std::vector<bool> standard(doc.nodes.size());
  bool extension = false;
  auto block = [&](std::string code, std::string message, std::size_t node) {
    result.diagnostics.push_back({"blocking", std::move(code), std::move(message) +
        " (" + doc.nodes[node].path + ")", "parser"});
  };
  using Bindings = std::unordered_map<std::string, std::string>;
  std::function<void(std::size_t, Bindings)> resolve = [&](std::size_t index, Bindings bindings) {
    const auto& node = doc.nodes[index];
    if (node.type != DisaXmlNodeType::Element) return;
    std::unordered_set<std::string> attributes;
    for (const auto& attr : node.attributes) {
      if (!attributes.insert(attr.name).second) block("XML_MALFORMED", "XML 属性重复", index);
      if (attr.name == "xmlns") bindings[""] = attr.value;
      else if (starts_with(attr.name, "xmlns:")) bindings[attr.name.substr(6)] = attr.value;
      else extension = true;
      if ((attr.name == "xmlns" || starts_with(attr.name, "xmlns:")) &&
          ((attr.name == "xmlns:xml" && attr.value != "http://www.w3.org/XML/1998/namespace") ||
          attr.name == "xmlns:xmlns" || (attr.value == "http://www.w3.org/2000/xmlns/") ||
          (attr.name != "xmlns:xml" && attr.value == "http://www.w3.org/XML/1998/namespace")))
        block("XML_NAMESPACE_MISMATCH", "XML 保留命名空间绑定非法", index);
    }
    const auto uri_for = [&](std::string_view name) -> std::string {
      const auto colon = name.find(':');
      if (colon != name.npos && (colon == 0 || colon + 1 == name.size() || name.find(':', colon + 1) != name.npos))
        block("XML_NAMESPACE_MISMATCH", "XML 限定名称非法", index);
      const auto prefix = std::string(colon == name.npos ? "" : name.substr(0, colon));
      const auto found = bindings.find(prefix);
      if (colon != name.npos && (found == bindings.end() || found->second.empty()))
        block("XML_NAMESPACE_MISMATCH", "XML 前缀未绑定: " + prefix, index);
      return found == bindings.end() ? "" : found->second;
    };
    const auto uri = uri_for(node.name);
    const auto colon = node.name.find(':');
    const auto local = node.name.substr(colon == node.name.npos ? 0 : colon + 1);
    standard[index] = uri == kSemanticNamespace;
    names[index] = standard[index] ? local : "{" + uri + "}" + local;
    if (!standard[index]) extension = true;
    attributes.clear();
    for (const auto& attr : node.attributes) {
      if (attr.name == "xmlns" || starts_with(attr.name, "xmlns:")) continue;
      const auto separator = attr.name.find(':');
      const auto key = separator == attr.name.npos ? "{}" + attr.name :
          "{" + uri_for(attr.name) + "}" + attr.name.substr(separator + 1);
      if (!attributes.insert(key).second) block("XML_MALFORMED", "展开后的 XML 属性重复", index);
    }
    for (auto child : node.children) resolve(child, bindings);
  };
  resolve(*doc.root_index, {{"xml", "http://www.w3.org/XML/1998/namespace"}});
  if (names[*doc.root_index] != "root" || !standard[*doc.root_index]) {
    block("XML_NAMESPACE_MISMATCH", "输入必须是 DISA XML root", *doc.root_index);
    return result;
  }
  std::unordered_map<std::string_view, std::vector<SchemaField>> schema;
  for (const auto& f : standard_fields()) schema[f.owner].push_back(f);
  // 兼容字段只加入本次校验视图，不改正式标准字段清单。
  if (footprint) schema["FootprintAttribute"].push_back({"FootprintAttribute", "FillColor", "RGBA", 1});
  const auto circle_wrappers = footprint ? footprint_circle_curve_wrappers(doc, names)
                                         : std::unordered_set<std::size_t>{};
  std::size_t extension_bytes = 0;
  const auto reserve_diagnostic = [&](std::initializer_list<std::size_t> sizes) {
    for (const auto bytes : sizes) {
      if (bytes > kConversionOutputLimit - extension_bytes)
        throw GeometryResourceLimit("扩展及兼容诊断超过 256 MiB 输出预算");
      extension_bytes += bytes;
    }
  };
  auto unsupported = [&](std::string code, std::string subject, std::string_view id,
                         std::size_t node, std::string_view suffix = {}) {
    // 在复制长 ID 前累计预算；固定余量覆盖文案和诊断元数据。
    reserve_diagnostic({subject.size(), id.size(), doc.nodes[node].path.size(), suffix.size(), 256U});
    extension = true;
    std::string message = "标准未声明" + subject;
    if (!id.empty()) message += "（对象 ID=" + std::string(id) + "）";
    result.diagnostics.push_back({"blocking", std::move(code), std::move(message) +
        "；请核对名称及源文件所用标准版本。 (" + doc.nodes[node].path + std::string(suffix) + ")", "parser"});
  };
  auto check_attributes = [&](std::size_t node, std::string_view owner, std::string_view id) {
    for (const auto& attr : doc.nodes[node].attributes) {
      if (attr.name == "xmlns" || starts_with(attr.name, "xmlns:")) continue;
      unsupported("UNSUPPORTED_DISA_FIELD", " XML 属性 " + std::string(owner) + "/@" + attr.name,
                  id, node, "/@" + attr.name);
    }
  };
  // 非法标量子树仍需定位属性和外部命名空间；只在首个扩展元素处停止明细递归。
  std::function<void(std::size_t, std::string_view, std::string_view)> scalar_extensions;
  scalar_extensions = [&](std::size_t node, std::string_view owner, std::string_view id) {
    if (doc.nodes[node].type != DisaXmlNodeType::Element) return;
    if (!standard[node]) {
      unsupported("UNSUPPORTED_DISA_FIELD", "字段 " + std::string(owner) + "/" + doc.nodes[node].name, id, node);
      return;
    }
    check_attributes(node, std::string(owner) + "/" + doc.nodes[node].name, id);
    for (auto child : doc.nodes[node].children) scalar_extensions(child, doc.nodes[node].name, id);
  };
  std::unordered_map<std::string, std::size_t> ids;
  std::vector<std::size_t> objects;
  for (auto index : doc.nodes[*doc.root_index].children) {
    if (doc.nodes[index].type != DisaXmlNodeType::Element) continue;
    objects.push_back(index);
    const auto id = trim(disa_xml_text(doc, index, "ID", names).value_or(""));
    const bool known = standard[index] && schema.find(names[index]) != schema.end();
    if (known && id.empty()) block("XML_MALFORMED", "标准对象需要非空 ID", index);
    if (!id.empty() && !ids.emplace(id, index).second) block("DUPLICATE_DISA_ID", "对象 ID 重复: " + id, index);
    if (standard[index] && names[index] == (footprint ? "Footprint" : "Symbol"))
      result.roots.push_back({id, disa_xml_text(doc, index, "Name", names).value_or(id)});
    if (!known) extension = true;
  }
  if (result.roots.empty()) block("MISSING_ACTIVE_ROOT", "缺少所选家族的根对象", *doc.root_index);
  std::unordered_map<std::size_t, std::vector<std::size_t>> edges;
  std::function<void(std::size_t, std::size_t, std::string_view, std::string_view)> validate;
  validate = [&](std::size_t object, std::size_t node, std::string_view owner, std::string_view id) {
    const auto definitions = schema.find(owner);
    if (definitions == schema.end()) return;
    check_attributes(node, owner, id);
    for (const auto& diagnostic : validate_source_constraints(doc, node, owner, names))
      result.diagnostics.push_back({diagnostic.severity, diagnostic.code,
          diagnostic.message + " (" + diagnostic.path + ")", "parser"});
    if (footprint && owner == "Footprint")
      for (const auto& diagnostic : read_footprint_props(doc, node, names).diagnostics) {
        if (diagnostic.severity != "blocking") continue;
        reserve_diagnostic({diagnostic.message.size(), diagnostic.path.size(), 256U});
        result.diagnostics.push_back({diagnostic.severity, diagnostic.code,
            diagnostic.message + " (" + diagnostic.path + ")", "parser"});
      }
    std::unordered_map<std::string, unsigned> counts;
    for (auto child : doc.nodes[node].children) {
      const auto& value_node = doc.nodes[child];
      const auto& value_name = names[child];
      if (value_node.type != DisaXmlNodeType::Element) continue;
      if (footprint && owner == "Footprint" && standard[child] && value_name == "props") continue;
      const auto f = std::find_if(definitions->second.begin(), definitions->second.end(),
          [&](const auto& field) { return standard[child] && field.name == value_name; });
      if (f == definitions->second.end()) {
        unsupported("UNSUPPORTED_DISA_FIELD", "字段 " + std::string(owner) + "/" + value_node.name, id, child);
        continue;
      }
      if (++counts[value_name] > f->maximum && f->maximum != 0)
        block("INVALID_DISA_CARDINALITY", "字段超过标准最大次数: " + value_name, child);
      if (schema.find(f->type) != schema.end()) { validate(object, child, f->type, id); continue; }
      check_attributes(child, std::string(owner) + "/" + value_node.name, id);
      const auto value = trim(content(doc, child));
      for (auto nested : value_node.children)
        if (doc.nodes[nested].type == DisaXmlNodeType::Element) {
          block("INVALID_DISA_SCALAR", "标准标量不能包含子对象", child);
          scalar_extensions(nested, value_node.name, id);
        }
      if (f->type == "xs:IDREF") {
        const auto target = ids.find(value);
        if (target == ids.end()) block("MISSING_OBJECT_REFERENCE", "引用对象不存在: " + value, child);
        else {
          edges[object].push_back(target->second);
          const auto& type = names[target->second];
          if (owner == "Polycurve2D" && f->name == "Curve" && type == "Rectangle")
            result.diagnostics.push_back({"warning", "DISA_RECTANGLE_CURVE_REFERENCE",
                "矩形曲线引用按实际闭合轮廓兼容 (" + value_node.path + ")", "compatibility"});
          const bool circle_wrapper = owner == "Polycurve2D" && f->name == "Curve" &&
              type == "Circle2D" && circle_wrappers.count(node);
          if (circle_wrapper) {
            reserve_diagnostic({value_node.path.size(), 256U});
            result.diagnostics.push_back({"warning", "DISA_CIRCLE_CURVE_REFERENCE",
                "封装线独占的单圆包装按原圆轮廓兼容 (" + value_node.path + ")", "compatibility"});
          }
          if (!circle_wrapper && standard[target->second] && schema.find(type) != schema.end() && !member(reference_types(owner, f->name), type))
            block("INVALID_DISA_REFERENCE_TYPE", "引用对象类型与字段角色不匹配: " + type, child);
        }
      }
      for (const auto& enumeration : standard_enums()) {
        if (enumeration.name != f->type || member(enumeration.values, value)) continue;
        const bool legacy = (f->name == "Purpose" && value.empty()) ||
            (f->name == "PadStackType" && member("through-pin|smd", value)) ||
            !legacy_rectangle_chamfer_type(owner, f->name, value).empty();
        if (!legacy) block("INVALID_DISA_ENUM", "非法枚举值: " + value, child);
      }
      if (f->type == "xs:boolean" && !member("true|false|1|0", value))
        block("INVALID_DISA_BOOLEAN", "非法布尔值", child);
      if (f->type == "RGBA" && (value.size() != 8 || value.find_first_not_of("0123456789abcdefABCDEF") != value.npos))
        block("INVALID_DISA_COLOR", "颜色需要八位 RGBA", child);
      else if (legacy_footprint_color_field(footprint, owner, value_name)) {
        if (opaque_black_rgba(value)) {
          reserve_diagnostic({id.size(), value_node.path.size(), 256U});
          result.diagnostics.push_back({"warning", "FOOTPRINT_ATTRIBUTE_COLOR_PRESERVED",
              "对象 " + std::string(id) + ": 非标准黑色字段由语义属性保留，文字显示采用目标图层颜色；"
              "Genesis 显示尚未验证 (" + value_node.path + ")", "compatibility"});
        } else unsupported("UNSUPPORTED_DISA_FIELD", "字段 " + std::string(owner) + "/" + value_node.name, id, child);
      }
      if (member("xs:int|xs:integer|xs:positiveInteger", f->type)) {
        auto digits = std::string_view(value);
        const bool negative = starts_with(digits, '-');
        if (starts_with(digits, '+') || negative) digits.remove_prefix(1);
        bool valid = !digits.empty() && digits.find_first_not_of("0123456789") == digits.npos;
        if (f->type == "xs:positiveInteger") valid = valid && !negative && digits.find_first_not_of('0') != digits.npos;
        if (f->type == "xs:int" && valid) {
          auto input = std::string_view(value);
          if (starts_with(input, '+')) input.remove_prefix(1);
          std::int32_t number = 0;
          const auto parsed = std::from_chars(input.data(), input.data() + input.size(), number);
          valid = parsed.ec == std::errc{} && parsed.ptr == input.data() + input.size();
        }
        if (!valid) block("INVALID_DISA_NUMBER", "整数词法或取值范围非法", child);
        continue;
      }
      if (member("xs:double|xs:float", f->type)) {
        if (is_empty_rectangle_chamfer(owner, f->name, value)) continue;
        double number = 0;
        auto input = std::string_view(value);
        if (starts_with(input, '+')) input.remove_prefix(1);
        const auto parsed = std::from_chars(input.data(), input.data() + input.size(), number);
        if (parsed.ec != std::errc{} || parsed.ptr != input.data() + input.size() || !std::isfinite(number))
          block("INVALID_DISA_NUMBER", "数值必须为合法有限数值", child);
        else if ((member("Radius|RadiusX|RadiusY|InnerRadius|OuterRadius", f->name) && number <= 0) ||
                 (member("Width|Height|LineWidth|PinLength|FontSize", f->name) && number < 0))
          block(owner == "Ellipse2D" ? "INVALID_SYMBOL_ELLIPSE" : "INVALID_DISA_GEOMETRY", "几何尺寸非法", child);
        else if (owner == "Text2D" && f->name == "FontSize" && number == 0 &&
                 !hidden_zero_size_text(doc, node, names))
          block("INVALID_DISA_GEOMETRY", "零字号仅兼容全部消费者显式隐藏的属性", child);
      }
    }
    if (member("Position2D|Direction2D|Vector2Dd", owner) && (counts["X"] != 1 || counts["Y"] != 1))
      block("INVALID_DISA_GEOMETRY", "二维数值需要 X 和 Y", node);
    if (owner == "Direction2D" && disa_xml_number(doc, node, "X", names) == 0 && disa_xml_number(doc, node, "Y", names) == 0)
      block("INVALID_SYMBOL_ELLIPSE", "方向向量不能为零", node);
  };
  check_attributes(*doc.root_index, "root", {});
  for (auto object : objects) {
    const auto id = trim(disa_xml_text(doc, object, "ID", names).value_or(""));
    if (standard[object] && schema.find(names[object]) != schema.end()) validate(object, object, names[object], id);
    else unsupported("UNSUPPORTED_DISA_OBJECT_TYPE", "对象 root/" + doc.nodes[object].name, id, object);
  }
  // 空锡膏矩形是历史占位；其它焊盘及孔仍要求正尺寸，与兼容视图是否生成无关。
  auto check_shape = [&](const std::string& ref, bool empty_paste) {
    const auto found = ids.find(trim(ref));
    if (found == ids.end()) return;
    const auto node = found->second;
    if (names[node] != "Rectangle") return;
    const auto width = disa_xml_number(doc, node, "Width", names), height = disa_xml_number(doc, node, "Height", names);
    if (width && height && (*width <= 0 || *height <= 0) && !(empty_paste && *width >= 0 && *height >= 0))
      block("INVALID_DISA_GEOMETRY", "焊盘或孔尺寸必须大于零", node);
  };
  for (auto object : objects) {
    if (names[object] != "PadStack") continue;
    const auto drills = disa_xml_children(doc, object, "Drill", names);
    const auto type = trim(disa_xml_text(doc, object, "PadStackType", names).value_or(""));
    if ((type == "SMDPad" && !drills.empty()) || (type == "ThroughPad" && drills.empty()))
      block("INVALID_DISA_PADSTACK", "焊盘类型与钻孔声明不一致", object);
    for (auto drill : drills) check_shape(disa_xml_text(doc, drill, "HoleShape", names).value_or(""), false);
    for (auto layer : disa_xml_children(doc, object, "LayerPadShape", names)) {
      const auto name = trim(disa_xml_text(doc, layer, "Layer", names).value_or(""));
      for (const auto role : {"RegularPad", "ThermalPad", "AntiPad"}) {
        const auto pad = ids.find(trim(disa_xml_text(doc, layer, role, names).value_or("")));
        if (pad == ids.end()) continue;
        for (auto shape : disa_xml_children(doc, pad->second, "Shape", names))
          check_shape(content(doc, shape), std::string_view(role) == "RegularPad" && member("TopPasteMaskLayer|BottomPasteMaskLayer", name));
      }
    }
  }
  // 先完成扩展反馈，避免引用循环提前返回时丢失兼容汇总码。
  if (extension) result.diagnostics.push_back({"blocking", "DISA_EXTENSION_UNSUPPORTED",
      "目标格式未定义这些扩展对象、字段或属性的表达，不能保证转换正确", "parser"});
  // 检查整个已声明引用图，包括未被根对象引用的库对象，避免遗漏断链。
  std::unordered_map<std::size_t, unsigned> colors;
  struct Frame { std::size_t node, next; };
  for (auto object : objects) {
    if (colors[object]) continue;
    std::vector<Frame> stack{{object, 0}};
    colors[object] = 1;
    while (!stack.empty()) {
      auto& frame = stack.back();
      if (frame.next == edges[frame.node].size()) { colors[frame.node] = 2; stack.pop_back(); continue; }
      const auto target = edges[frame.node][frame.next++];
      if (colors[target] == 1) { block("CYCLIC_DISA_REFERENCE", "标准对象引用循环", target); return result; }
      if (!colors[target]) { colors[target] = 1; stack.push_back({target, 0}); }
    }
  }
  return result;
}
}  // namespace disa_converter::detail
