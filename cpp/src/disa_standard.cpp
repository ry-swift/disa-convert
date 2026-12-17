#include "disa_standard.hpp"
#include "disa_symbol_common.hpp"
#include "disa_tolerance.hpp"
#include "disa_rectangle_geometry.hpp"
#include "disa_source_constraints.hpp"
#include "disa_compatibility.hpp"
#include "disa_text_effects.hpp"
#include "disa_footprint_props.hpp"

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
    {"FontSubsetting", "Text|FontDefinition|FontShape|Width|Height"},
    {"Symbol", "Name|SubPart|Tolerance|IsHomogeneous"}, {"SubPart", "Name|Shapes|Mode"},
    {"SymbolAttribute", "Key|Value|Text|ValueVisible|FillColor|Depth"},
    {"SymbolText", "Text|FillColor|Depth"},
    {"SymbolAttachment", "Source|Board|Mirror|KeepRatio|Depth"},
    {"SymbolShape", "Shape|LineWidth|LineStyle|LineVisible|FillStyle|FillVisible|FillColor|LineColor|Depth|FillLineWidth"},
    {"Pin", "ElectricalType|PinShape|Location|Rotation|PinLength|PinVisible|PinName|PinNumber|PinColor|Depth|Attribute"},
    {"FontDefinition", "Align|FontFamily|Italic|Weight|Width"},
    {"Text2D", "FontDefinition|FontSize|OriginPoint|Rotation|Text"},
    {"Rectangle", "Position|Width|Height|Rotation|ChamferX|ChamferY|ChamferUL|ChamferUR|ChamferLL|ChamferLR"},
    {"Circle2D", "CenterPoint|Radius"}, {"Ellipse2D", "CenterPoint|AxisX|RadiusX|RadiusY"},
    {"Donut", "CenterPoint|InnerRadius|OuterRadius"}, {"Stroke", "Curve|Width"},
    {"EllipticArc2D", "CenterPoint|AxisX|RadiusX|RadiusY|StartAngle|EndAngle"},
    {"NGON", "CenterPoint|Radius|Sides|Rotation|IsCircumscribed"},
    {"Arc2D", "CenterPoint|Radius|StartAngle|EndAngle"},
    {"LineSegment2D", "StartPoint|EndPoint"}, {"Polycurve2D", "Curve"},
    {"BezierCurve2D", "ControlPoint"}, {"Polygon2D", "Outline|Hole"},
    {"Position2D", "X|Y"}, {"Direction2D", "X|Y"}, {"Vector2Dd", "X|Y"},
    {"Footprint", "Name|Pad|Shapes|Tolerance"}, {"Pad", "Location|Rotation|PadNumber|PadStack"},
    {"PadStack", "Name|PadStackType|LayerPadShape|Drill|Tolerance"}, {"PadShape", "Shape|Tolerance"},
    {"ZeroDomain", "IsZero|LimitsValue|ToleranceType"},
    {"LayerPadShape", "Layer|RegularPad|ThermalPad|AntiPad"},
    {"Drill", "HoleShape|Plated|DrillArray|HoleTolerance|DrillFigure"},
    {"DrillFigure", "Characters|DrillFigureType|Width|Height"},
    {"FootprintLine", "Layer|Shape|LineWidth|Depth"}, {"FootprintText", "Layer|Text|Depth"},
    {"FootprintAttribute", "Layer|Key|Value|Text|ValueVisible|Depth"},
    {"FootprintRegion", "Layer|RegionType|Shape|ProhibitedOption|Depth"},
    {"FootprintImage", "Layer|Source|Board|Mirror|KeepRatio|Depth"},
};
constexpr Fields neutral[] = {
    {"FontDefinition", "CharSpace|LineSpace|Overline|Strikenout|Underline"},
    {"Text2D", "Mirror"}, {"SymbolShape", "Mirror"},
    {"SymbolAttribute", "KeyVisible"},
    {"FootprintAttribute", "KeyVisible"},
};
// 历史转换合同已接受这些字段；未映射内容必须告警，不能误作格式错误。
constexpr Fields legacy[] = {
    {"Symbol", "IsHomogeneous|Purpose"}, {"Footprint", "Purpose"},
};
bool listed(ArrayView<Fields> rules, std::string_view owner, std::string_view field) {
  return std::any_of(rules.begin(), rules.end(), [&](const auto& r) {
    return owner == r.owner && member(r.names, field);
  });
}
}  // namespace

ArrayView<SchemaField> standard_fields() { return kStandardFields; }
ArrayView<SchemaRoot> standard_roots() { return kStandardRoots; }
ArrayView<SchemaEnum> standard_enums() { return kStandardEnums; }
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
  if (type == "FontSubsetting") return true;
  return footprint
      ? member("Footprint|Pad|PadStack|PadShape|Rectangle|Circle2D|Arc2D|Ellipse2D|BezierCurve2D|EllipticArc2D|NGON|LineSegment2D|Polycurve2D|Polygon2D|Donut|Stroke|Text2D|FontDefinition|FootprintAttribute|FootprintText|FootprintLine|FootprintRegion|FootprintImage", type)
      : member("Symbol|Pin|SymbolAttribute|FontDefinition|Text2D|SymbolText|SymbolShape|SymbolAttachment|LineSegment2D|Polycurve2D|Circle2D|Ellipse2D|EllipticArc2D|NGON|Arc2D|Rectangle|BezierCurve2D", type);
}

std::vector<DisaXmlDiagnostic> validate_standard_object(const DisaXmlDocument& doc,
                                                      std::size_t node, bool footprint, bool empty_paste_rectangle,
                                                      bool embedded_font) {
  (void)empty_paste_rectangle;  // 图形允许退化矩形；焊盘和孔的物理尺寸由其用途单独校验。
  auto out = member("Pin|SymbolAttachment", doc.nodes[node].name)
      ? validate_source_constraints(doc, node, doc.nodes[node].name)
                                          : validate_disa_tolerances(doc, node);
  if (footprint && doc.nodes[node].name == "Footprint") {
    const auto props = read_footprint_props(doc, node);
    out.insert(out.end(), props.diagnostics.begin(), props.diagnostics.end());
  }
  const auto id = disa_xml_text(doc, node, "ID").value_or("?");
  const auto family = disa_xml_text(doc, node, "FontFamily").value_or("");
  const bool numbered = footprint && !embedded_font && doc.nodes[node].name == "FontDefinition" &&
      numbered_footprint_font(family);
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
      if (footprint && owner == "Footprint" && name == "props") continue;
      auto field = std::find_if(std::begin(kStandardFields), std::end(kStandardFields), [&](const auto& f) {
        return f.owner == owner && f.name == name;
      });
      const bool legacy_color = legacy_footprint_color_field(footprint, owner, name);
      constexpr SchemaField color_field{"FootprintAttribute", "FillColor", "RGBA", 1};
      if (legacy_color) field = &color_field;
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
      else if (legacy_color && !opaque_black_rgba(value))
        emit("UNSUPPORTED_DISA_FIELD", "非标准颜色仅兼容不透明黑色", child);
      if (owner == "SymbolShape" && name == "LineStyle" && value == "Phantom")
        out.push_back({"warning", "PHANTOM_LINE_STYLE_UNVERIFIED",
            "对象 " + id + ": Phantom 按双点划线 dash_dot_dot 输出；Genesis 导入和显示尚未验证",
            doc.nodes[child].path});
      if (owner == "FontDefinition" && name == "Weight" && !embedded_font) {
        const auto weight = disa_xml_number(doc, parent, name);
        const auto family = disa_xml_text(doc, parent, "FontFamily").value_or("");
        // 内置字体采用线粗/字号比例；不能把比例值当成 TrueType 的数百级字重。
        const bool stroke_ratio = weight && stroke_font_weight(family, *weight, footprint);
        if (!stroke_ratio && weight != 0.0 && weight != 400.0 && weight != 700.0)
          emit("TARGET_SEMANTICS_UNCONFIRMED", "目标不能通过常规/粗体等价表达此字重", child);
      }
      const bool empty_chamfer = is_empty_rectangle_chamfer(owner, name, value);
      if (empty_chamfer) warn("空倒角按未指定处理，采用默认值 0: " + name, child);
      else if (member("xs:double|xs:float|xs:integer|xs:int|xs:positiveInteger", field->type)) {
        const auto number = disa_xml_number(doc, parent, name);
        if (!number || !std::isfinite(*number)) emit("INVALID_DISA_NUMBER", "数值必须有限: " + name, child);
        else if (name == "FontSize" && *number == 0 && hidden_zero_size_text(doc, parent))
          out.push_back({"warning", "DISA_HIDDEN_ZERO_FONT", "隐藏属性的零字号按原值保留", doc.nodes[child].path});
        else if (owner == "Rectangle" && member("ChamferX|ChamferY", name) && *number < 0 &&
                 inactive_rectangle_chamfer(doc, parent))
          out.push_back({"warning", "DISA_INACTIVE_CHAMFER", "零尺寸且无角类型的占位矩形不使用负倒角，投影为0", doc.nodes[child].path});
        else if (((member("Radius|RadiusX|RadiusY|FontSize", name) && *number <= 0) ||
                  (owner == "Rectangle" && member("Width|Height", name) && *number < 0) ||
                  (owner != "Rectangle" && name == "Height" && *number <= 0)))
          emit(owner == "Ellipse2D" ? "INVALID_SYMBOL_ELLIPSE" : "INVALID_DISA_GEOMETRY", "尺寸必须大于零: " + name, child);
        else if ((member("LineWidth|PinLength", name) ||
                  (owner == "Rectangle" && member("ChamferX|ChamferY", name))) && *number < 0)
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
      const auto policy = legacy_color ? "mapped" : standard_field_policy(owner, name);
      if ((owner == "SubPart" && name == "Mode") ||
          (owner == "Symbol" && name == "IsHomogeneous" && disa_xml_bool(doc, parent, name) == true))
        out.push_back({"warning", "SYMBOL_STRUCTURE_STATIC",
            "对象 " + id + ": 子件按独立静态单元导出，省略模式及同质声明", doc.nodes[child].path});
      if (policy == "blocked" && !(embedded_font && owner == "Text2D" && name == "InvertedExpansion")) {
        emit("TARGET_SEMANTICS_UNCONFIRMED", "尚无等价目标表达: " + name, child);
      }
      else if (policy == "legacy-warning") {
        // 中性值没有可观察的语义变化；其余内容不能继续告警后丢弃。
        const bool neutral_purpose = name == "Purpose" && (value.empty() || value == "Component");
        const bool neutral_homogeneous = name == "IsHomogeneous" &&
            (disa_xml_bool(doc, parent, name) == false || disa_xml_children(doc, parent, "SubPart").size() <= 1);
        const bool neutral_number = member("Depth|FillLineWidth", name) && disa_xml_number(doc, parent, name) == 0.0;
        if (owner == "Symbol" && name == "Purpose" && value == "Drawing") {
          // 仅承诺用户确认的静态绘图，不以BOM标记冒充原生模板用途。
          out.push_back({"warning", "DRAWING_STATIC_EXPORT", "对象 " + id +
              ": Drawing导出四个标准字段、静态图形和可见属性文字，并排除BOM/上板，省略源用途字段",
              doc.nodes[child].path});
        } else if (owner == "Symbol" && name == "Purpose" && is_network_purpose(value)) {
          out.push_back({"warning", "GSYM_NETWORK_CONNECTION_UNVERIFIED",
              "对象 " + id + ": 已保留 Purpose=" + value +
              " 属性及原始引脚信息。Genesis 原生网络连接行为尚未验证，请核对实际接网。",
              doc.nodes[child].path});
        } else if (owner == "Symbol" && name == "Purpose" && value == "NoneElectric") {
          out.push_back({"warning", "SYMBOL_NON_ELECTRIC_STATIC", "对象 " + id +
              ": 保留非电气图形并排除BOM/上板，省略源用途字段", doc.nodes[child].path});
        } else if (owner == "Footprint" && name == "Purpose" && value == "Mechanical") {
          out.push_back({"warning", "DISA_PURPOSE_PRESERVED", "对象 " + id +
              ": 保留非电气/机械用途及原始图元；目标软件用途行为未验证", doc.nodes[child].path});
        } else if (!neutral_purpose && !neutral_homogeneous && !neutral_number) {
          // 用途属于电气连接或图纸模板行为，不能仅改BOM/上板标记后当成普通符号。
          emit("TARGET_SEMANTICS_UNCONFIRMED", "字段尚无保真目标表达，禁止丢弃后成功: " + name, child);
        }
      }
      else if (policy == "neutral-only" && !empty_chamfer &&
               !(footprint && owner == "FootprintAttribute" && name == "KeyVisible" &&
                 disa_xml_bool(doc, parent, "ValueVisible") == false) &&
               !(embedded_font && (owner == "FontDefinition" || (owner == "Text2D" && name == "Mirror"))) &&
               !(footprint && owner == "Text2D" && name == "Mirror") &&
               // 行距只作用于相邻行；符号按每个实际文字消费者继续检查是否为单行。
               !(!footprint && owner == "FontDefinition" && name == "LineSpace" &&
                 disa_xml_number(doc, parent, name).value_or(-1) >= 0) &&
               !(numbered && owner == "FontDefinition" && member("CharSpace|LineSpace", name))) {
        const bool zero = field->type == "xs:boolean" ? disa_xml_bool(doc, parent, name) == false
                                                     : disa_xml_number(doc, parent, name) == 0.0;
        if (!zero) emit("TARGET_SEMANTICS_UNCONFIRMED", "非中性字段尚无保真目标表达: " + name, child);
      }
      if (owner == "FontDefinition" && name == "Width" && disa_xml_number(doc, parent, name).value_or(0) < 0)
        emit("INVALID_DISA_GEOMETRY", "字体字宽比例不得为负", child);
      if (numbered && member("CharSpace|LineSpace", name) && disa_xml_number(doc, parent, name).value_or(0) < 0)
        emit("INVALID_DISA_GEOMETRY", "字体间距比例不得为负", child);
    }
    if (member("Position2D|Direction2D|Vector2Dd", owner) && (counts["X"] != 1 || counts["Y"] != 1))
      emit("INVALID_DISA_GEOMETRY", "二维数值必须同时给出 X 和 Y", parent);
  };
  check(node, doc.nodes[node].name);
  const bool source_default = footprint && !embedded_font && doc.nodes[node].name == "FontDefinition" && family == "DEFAULT";
  if ((numbered || source_default) && std::none_of(out.begin(), out.end(), [](const auto& d) { return d.severity == "blocking"; })) {
    const auto parameters = "FontFamily=" + family + ", Width=" + disa_xml_text(doc, node, "Width").value_or("0") +
        ", Weight=" + disa_xml_text(doc, node, "Weight").value_or("0") +
        ", CharSpace=" + disa_xml_text(doc, node, "CharSpace").value_or("0") +
        ", LineSpace=" + disa_xml_text(doc, node, "LineSpace").value_or("0");
    const auto source_font = numbered ? "数字字体标识" : "来源内置字体 DEFAULT";
    out.push_back({"warning", "FOOTPRINT_FONT_SUBSTITUTED", "对象 " + id + ": " + parameters +
        "；" + source_font + "采用目标默认字体，保留尺寸与线粗，不承诺原字形一致", doc.nodes[node].path});
    if (numbered && (disa_xml_number(doc, node, "CharSpace").value_or(0) != 0 ||
        disa_xml_number(doc, node, "LineSpace").value_or(0) != 0))
      out.push_back({"warning", "FOOTPRINT_TEXT_SPACING_UNVERIFIED", "对象 " + id + ": " + parameters +
          "；间距按比例乘字号写入原生文字块，目标软件显示尚未验证；非零行距仅支持单行", doc.nodes[node].path});
  }
  if (doc.nodes[node].name == "Rectangle") {
    DisaSymbolRectangleRecord rectangle{};
    rectangle.width = disa_xml_number(doc, node, "Width").value_or(0);
    rectangle.height = disa_xml_number(doc, node, "Height").value_or(0);
    rectangle.chamfer_x = compatible_rectangle_chamfer(doc, node, "ChamferX");
    rectangle.chamfer_y = compatible_rectangle_chamfer(doc, node, "ChamferY");
    rectangle.corners = read_rectangle_corners(doc, node);
    try { validate_rectangle_chamfer(rectangle); }
    catch (const std::exception& error) { emit("INVALID_DISA_GEOMETRY", error.what(), node); }
  }
  if (!footprint && doc.nodes[node].name == "Pin") {
    const auto type = disa_xml_text(doc, node, "ElectricalType");
    if (type == "Terminator" || (type == "Ground" && !disa_xml_bool(doc, node, "PinVisible").value_or(true)))
      emit("TARGET_SEMANTICS_UNCONFIRMED", "引脚电气类型无已证实映射: " + *type, node);
  }
  if (footprint && doc.nodes[node].name == "PadStack") {
    const auto type = disa_xml_text(doc, node, "PadStackType").value_or("");
    if (type != "SMDPad" && type != "ThroughPad")
      warn("原始焊盘栈类型由原生property保留；目标节点按已声明孔和层几何表达，不代表目标自动执行该类型: " + type, node);
  }
  return out;
}
}  // namespace disa_converter::detail
