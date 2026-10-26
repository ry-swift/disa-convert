#include "disa_standard.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <charconv>
#include <unordered_map>

namespace disa_converter::detail {
namespace {
#include "disa_standard_schema.inc"

bool member(std::string_view values, std::string_view item) {
  while (!values.empty()) {
    const auto end = values.find('|');
    if (values.substr(0, end) == item) return true;
    if (end == values.npos) break;
    values.remove_prefix(end + 1);
  }
  return false;
}
struct Fields { std::string_view owner, names; };
constexpr Fields mapped[] = {
    {"Symbol", "Name|SubPart"}, {"SubPart", "Name|Shapes"},
    {"SymbolAttribute", "Key|Value|Text|ValueVisible"},
    {"SymbolText", "Text"},
    {"SymbolShape", "Shape|LineWidth|LineStyle|LineVisible|FillStyle|FillVisible|FillColor|LineColor"},
    {"Pin", "ElectricalType|PinShape|Location|Rotation|PinLength|PinVisible|PinName|PinNumber"},
    {"FontDefinition", "Align|FontFamily|Italic|Weight"},
    {"Text2D", "FontDefinition|FontSize|OriginPoint|Rotation|Text"},
    {"Rectangle", "Position|Width|Height|Rotation"},
    {"Circle2D", "CenterPoint|Radius"}, {"Ellipse2D", "CenterPoint|AxisX|RadiusX|RadiusY"},
    {"Arc2D", "CenterPoint|Radius|StartAngle|EndAngle"},
    {"LineSegment2D", "StartPoint|EndPoint"}, {"Polycurve2D", "Curve"},
    {"BezierCurve2D", "ControlPoint"}, {"Polygon2D", "Outline|Hole"},
    {"Position2D", "X|Y"}, {"Direction2D", "X|Y"}, {"Vector2Dd", "X|Y"},
    {"Footprint", "Name|Pad|Shapes"}, {"Pad", "Location|Rotation|PadNumber|PadStack"},
    {"PadStack", "Name|PadStackType|LayerPadShape|Drill"}, {"PadShape", "Shape"},
    {"LayerPadShape", "Layer|RegularPad|ThermalPad|AntiPad"},
    {"Drill", "HoleShape|Plated|DrillArray|HoleTolerance|DrillFigure"},
    {"DrillFigure", "Characters|DrillFigureType|Width|Height"},
    {"FootprintLine", "Layer|Shape|LineWidth"}, {"FootprintText", "Layer|Text"},
    {"FootprintAttribute", "Layer|Key|Value|Text|ValueVisible"},
    {"FootprintRegion", "Layer|RegionType|Shape|ProhibitedOption"},
};
constexpr Fields neutral[] = {
    {"FontDefinition", "CharSpace|LineSpace|Width|Overline|Strikenout|Underline"},
    {"Text2D", "Mirror"}, {"SymbolShape", "Mirror"},
    {"SymbolAttribute", "KeyVisible"}, {"FootprintAttribute", "KeyVisible"},
    {"Rectangle", "ChamferX|ChamferY"},
};
// 历史转换合同已接受这些字段；未映射内容必须告警，不能误作格式错误。
constexpr Fields legacy[] = {
    {"Symbol", "IsHomogeneous|Purpose|Tolerance"}, {"Footprint", "Purpose|Tolerance"},
    {"SymbolAttribute", "Depth|FillColor"}, {"SymbolText", "Depth|FillColor"},
    {"SymbolShape", "Depth|FillLineWidth"}, {"Pin", "Depth|PinColor"},
    {"FootprintAttribute", "Depth"}, {"FootprintText", "Depth"},
    {"FootprintLine", "Depth"}, {"FootprintRegion", "Depth"},
    {"PadShape", "Tolerance"}, {"PadStack", "Tolerance"},
    {"ZeroDomain", "IsZero|LimitsValue|ToleranceType"},
};
bool listed(std::span<const Fields> rules, std::string_view owner, std::string_view field) {
  return std::any_of(rules.begin(), rules.end(), [&](const auto& r) {
    return owner == r.owner && member(r.names, field);
  });
}
}  // namespace

std::span<const SchemaField> standard_fields() { return kStandardFields; }
std::span<const SchemaRoot> standard_roots() { return kStandardRoots; }
std::span<const SchemaEnum> standard_enums() { return kStandardEnums; }
bool is_empty_rectangle_chamfer(std::string_view owner, std::string_view field, std::string_view value) {
  // 标准倒角尺寸可省略且默认 0；历史空标签只在这两个字段上按未指定兼容。
  return owner == "Rectangle" && member("ChamferX|ChamferY", field) &&
      value.find_first_not_of(" \t\r\n") == value.npos;
}
std::string_view legacy_rectangle_chamfer_type(std::string_view owner, std::string_view field,
                                             std::string_view value) {
  // 客户 SOP_8 源 XML 注释明确约定 0 为圆角、1 为直线切角；不能推广到其它枚举。
  if (owner != "Rectangle" || !member("ChamferUL|ChamferUR|ChamferLL|ChamferLR", field)) return {};
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == value.npos) return {};
  value = value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
  if (value == "0") return "Elliptic";
  if (value == "1") return "LineSgement";
  return {};
}
std::vector<double> disa_color(const DisaXmlDocument& doc, std::size_t node, std::string_view field) {
  const auto text = disa_xml_text(doc, node, field);
  if (!text || text->size() != 8) return {};
  std::vector<double> out;
  for (std::size_t i = 0; i < 8; i += 2) {
    unsigned value = 0;
    const auto result = std::from_chars(text->data() + i, text->data() + i + 2, value, 16);
    if (result.ec != std::errc{} || result.ptr != text->data() + i + 2) return {};
    out.push_back(i == 6 ? static_cast<double>(value) / 255 : static_cast<double>(value));
  }
  return out;
}
std::string_view standard_field_policy(std::string_view owner, std::string_view field) {
  if (field == "ID" || listed(mapped, owner, field)) return "mapped";
  if (listed(neutral, owner, field)) return "neutral-only";
  if (listed(legacy, owner, field)) return "legacy-warning";
  return "blocked";
}
bool standard_object_supported(std::string_view type, bool footprint) {
  return footprint
      ? member("Footprint|Pad|PadStack|PadShape|Rectangle|Circle2D|Arc2D|LineSegment2D|Polycurve2D|Polygon2D|Text2D|FontDefinition|FootprintAttribute|FootprintText|FootprintLine|FootprintRegion", type)
      : member("Symbol|Pin|SymbolAttribute|FontDefinition|Text2D|SymbolText|SymbolShape|LineSegment2D|Polycurve2D|Circle2D|Ellipse2D|Arc2D|Rectangle|BezierCurve2D", type);
}

std::vector<DisaXmlDiagnostic> validate_standard_object(const DisaXmlDocument& doc,
                                                      std::size_t node, bool footprint, bool empty_paste_rectangle) {
  std::vector<DisaXmlDiagnostic> out;
  const auto id = disa_xml_text(doc, node, "ID").value_or("?");
  const auto emit = [&](std::string code, std::string message, std::size_t at) {
    out.push_back({"blocking", std::move(code),
                   "对象 " + id + ": " + message, doc.nodes[at].path});
  };
  const auto warn = [&](std::string message, std::size_t at) {
    out.push_back({"warning", "DISA_LEGACY_COMPATIBILITY",
                   "对象 " + id + ": " + message, doc.nodes[at].path});
  };
  std::function<void(std::size_t, std::string_view)> check = [&](std::size_t parent, std::string_view owner) {
    std::unordered_map<std::string, unsigned> counts;
    for (const auto child : doc.nodes[parent].children) {
      if (doc.nodes[child].type != DisaXmlNodeType::Element) continue;
      const auto& name = doc.nodes[child].name;
      const auto count = ++counts[name];
      const auto field = std::find_if(std::begin(kStandardFields), std::end(kStandardFields), [&](const auto& f) {
        return f.owner == owner && f.name == name;
      });
      // 既有时间戳扩展只影响输出标识，不接受其它未声明字段。
      if (field == std::end(kStandardFields)) {
        if (member("UUID|Uuid|uuid", name) && parent == node && count == 1) continue;
        emit("UNSUPPORTED_DISA_FIELD", "未声明的字段 " + name, child);
        continue;
      }
      if (field->maximum && count > field->maximum)
        emit("INVALID_DISA_CARDINALITY", "字段出现次数超过标准上限: " + name, child);
      std::string value;
      for (const auto text : doc.nodes[child].children)
        if (doc.nodes[text].type == DisaXmlNodeType::Text || doc.nodes[text].type == DisaXmlNodeType::CData)
          value += doc.nodes[text].text;
      const auto enumeration = std::find_if(std::begin(kStandardEnums), std::end(kStandardEnums),
          [&](const auto& e) { return e.name == field->type; });
      if (enumeration != std::end(kStandardEnums) && !member(enumeration->values, value)) {
        const auto chamfer_type = legacy_rectangle_chamfer_type(owner, name, value);
        if (!chamfer_type.empty())
          warn("数字倒角类型按历史约定识别: " + name + "=" + value + " -> " + std::string(chamfer_type), child);
        else if ((name == "Purpose" && value.empty()) ||
            (owner == "PadStack" && name == "PadStackType" && member("through-pin|smd", value)))
          warn("沿用历史空用途或焊盘类型别名: " + name + "=" + value, child);
        else emit("INVALID_DISA_ENUM", "枚举值不在标准定义中: " + name + "=" + value, child);
      }
      if (field->type == "RGBA" && disa_color(doc, parent, name).empty())
        emit("INVALID_DISA_COLOR", "颜色必须为八位 RGBA 十六进制值", child);
      if ((name == "FillStyle" && value != "None" && value != "Solid") ||
          (name == "LineStyle" && value == "Phantom"))
        warn("填充或线型沿用历史默认样式: " + value, child);
      if (name == "LineVisible" && disa_xml_bool(doc, parent, name) == false)
        warn("轮廓可见性按线色与填充共同映射，目标读取端仍须核验", child);
      if (owner == "FontDefinition" && name == "Weight") {
        const auto weight = disa_xml_number(doc, parent, name);
        if (weight != 0.0 && weight != 400.0 && weight != 700.0)
          warn("字重沿用历史常规/粗体近似", child);
      }
      const bool empty_chamfer = is_empty_rectangle_chamfer(owner, name, value);
      if (empty_chamfer) warn("空倒角按未指定处理，采用默认值 0: " + name, child);
      else if (member("xs:double|xs:float|xs:integer|xs:int|xs:positiveInteger", field->type)) {
        const auto number = disa_xml_number(doc, parent, name);
        if (!number || !std::isfinite(*number)) emit("INVALID_DISA_NUMBER", "数值必须有限: " + name, child);
        else if ((member("Radius|RadiusX|RadiusY|Height|FontSize", name) ||
                  (owner == "Rectangle" && name == "Width")) && *number <= 0 &&
                 !(empty_paste_rectangle && owner == "Rectangle" && member("Width|Height", name) && *number == 0))
          emit(owner == "Ellipse2D" ? "INVALID_SYMBOL_ELLIPSE" : "INVALID_DISA_GEOMETRY", "尺寸必须大于零: " + name, child);
        else if (member("LineWidth|PinLength", name) && *number < 0)
          emit("INVALID_DISA_GEOMETRY", "尺寸不得为负: " + name, child);
      }
      if (field->type == "xs:boolean" && !disa_xml_bool(doc, parent, name))
        emit("INVALID_DISA_BOOLEAN", "非法布尔值: " + name, child);
      const bool complex = std::any_of(std::begin(kStandardFields), std::end(kStandardFields),
          [&](const auto& f) { return f.owner == field->type; });
      if (complex) check(child, field->type);
      else for (const auto nested : doc.nodes[child].children)
        if (doc.nodes[nested].type == DisaXmlNodeType::Element)
          emit("UNSUPPORTED_DISA_FIELD", "标量字段包含未声明子节点", nested);
      const auto policy = standard_field_policy(owner, name);
      if (policy == "blocked") {
        const bool corner = owner == "Rectangle" && member("ChamferUL|ChamferUR|ChamferLL|ChamferLR", name);
        // 仅两个尺寸都显式为零才不改变矩形；非零、缺失或非法尺寸不得靠忽略角类型通过。
        const bool zero_chamfer = corner && disa_xml_number(doc, parent, "ChamferX") == 0.0 &&
                                           disa_xml_number(doc, parent, "ChamferY") == 0.0;
        if (!zero_chamfer) emit("TARGET_SEMANTICS_UNCONFIRMED",
            corner ? "矩形圆角/切角尚无已证实的目标表达，仅双零倒角尺寸可等价为普通矩形: " + name
                   : "尚无等价目标表达: " + name, child);
      }
      else if (policy == "legacy-warning") warn("历史兼容字段未映射: " + name, child);
      else if (policy == "neutral-only" && !empty_chamfer) {
        const bool zero = field->type == "xs:boolean" ? disa_xml_bool(doc, parent, name) == false
                                                     : disa_xml_number(doc, parent, name) == 0.0;
        if (!zero) warn("沿用历史默认值，未映射: " + name, child);
      }
      if (footprint && ((owner == "FontDefinition" &&
          ((name == "Align" && value != "Center") || (name == "FontFamily" && !value.empty()) ||
           (name == "Italic" && disa_xml_bool(doc, parent, name) == true) ||
           (name == "Weight" && disa_xml_number(doc, parent, name) != 0.0))) ||
          (owner == "FootprintAttribute" && name == "ValueVisible" && disa_xml_bool(doc, parent, name) == false)))
        warn("GFTP 沿用历史字体/可见性默认表达: " + name, child);
    }
    if (member("Position2D|Direction2D|Vector2Dd", owner) && (counts["X"] != 1 || counts["Y"] != 1))
      emit("INVALID_DISA_GEOMETRY", "二维数值必须同时给出 X 和 Y", parent);
  };
  check(node, doc.nodes[node].name);
  if (!footprint && doc.nodes[node].name == "Pin") {
    const auto type = disa_xml_text(doc, node, "ElectricalType").value_or("Power");
    if (type == "Ground" || type == "Terminator")
      emit("TARGET_SEMANTICS_UNCONFIRMED", "引脚电气类型无已证实映射: " + type, node);
  }
  if (footprint && doc.nodes[node].name == "PadStack") {
    const auto type = disa_xml_text(doc, node, "PadStackType").value_or("");
    if (type != "SMDPad" && type != "ThroughPad")
      warn("焊盘栈沿用历史孔和层几何推导，不保留类型语义: " + type, node);
  }
  return out;
}
}  // namespace disa_converter::detail
