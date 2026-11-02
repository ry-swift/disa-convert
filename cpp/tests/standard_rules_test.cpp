#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"
#include "../src/disa_standard.hpp"
#include "../src/disa_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace disa_converter;
void require(bool value, const std::string& message) { if (!value) throw std::runtime_error(message); }
std::string compact(const std::string& text, bool ignore_stamps = false) {
  std::function<std::string(const SExprNode&)> flatten = [&](const auto& node) -> std::string {
    if (node.is_atom()) return node.atom_type == SExprAtomType::String ? "\"" + node.value + "\"" : node.value;
    if (ignore_stamps && !node.items.empty() && node.items.front().value == "tstamp") return "";
    std::string out = "(";
    for (const auto& item : node.items) { if (out.size() > 1) out += ' '; out += flatten(item); }
    return out + ')';
  };
  return flatten(parse_s_expr_document(text).expressions.front());
}
std::string root(const std::string& body) { return "<root xmlns=\"" + std::string(kDisaSymbolPackageXmlNamespace) + "\">" + body + "</root>"; }
std::string field(const std::string& name, const std::string& text) { return "<" + name + ">" + text + "</" + name + ">"; }
std::string point(const std::string& name, double x, double y) { return field(name, field("X", std::to_string(x)) + field("Y", std::to_string(y))); }
std::string symbol(const std::string& objects, const std::string& shape = "sh") {
  return root(objects + "<Symbol><ID>s</ID><Name>test</Name><SubPart><Name>1</Name>" + field("Shapes", shape) + "</SubPart></Symbol>");
}
CliResult convert(const std::string& source, bool footprint = false) {
  ConversionRequest request{};
  request.input_name = footprint ? "test.dfoo" : "test.dsym";
  request.input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym";
  request.source_bytes = source.size();
  return run_conversion(request, source);
}
bool has(const CliResult& result, const std::string& code) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& d) { return d.code == code; });
}
void blocked(const CliResult& result, const std::string& code) {
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && has(result, code), "必须阻断: " + code);
}
std::string read(const std::string& path) {
  std::ifstream file(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/" + path);
  require(bool(file), "找不到夹具: " + path);
  return {std::istreambuf_iterator<char>(file), {}};
}
void replace(std::string& source, const std::string& a, const std::string& b) {
  const auto where = source.find(a); require(where != source.npos, "缺少替换位置: " + a); source.replace(where, a.size(), b);
}

void coverage_and_unknown_fields() {
  require(detail::standard_fields().size() == 211 && detail::standard_roots().size() == 45 &&
          detail::standard_enums().size() == 13,
          "标准基线变化时须更新覆盖审查和测试");
  std::size_t blocked_fields = 0;
  for (const auto& f : detail::standard_fields()) {
    const auto policy = detail::standard_field_policy(f.owner, f.name);
    require(policy == "mapped" || policy == "neutral-only" || policy == "legacy-warning" || policy == "blocked", "字段没有处置规则");
    if (policy != "blocked") continue;
    auto doc = detail::parse_disa_xml_document(root(field(std::string(f.owner), "<ID>a</ID>" + field(std::string(f.name), "1"))));
    auto node = detail::disa_xml_children(doc, *doc.root_index, f.owner).front();
    const auto diagnostics = detail::validate_standard_object(doc, node, false);
    require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
      return d.code == "TARGET_SEMANTICS_UNCONFIRMED";
    }), "未支持标准字段必须有阻断: " + std::string(f.owner) + "." + std::string(f.name));
    ++blocked_fields;
  }
  require(blocked_fields > 0 && detail::standard_field_policy("Text2D", "InvertedExpansion") == "blocked",
          "未覆盖的反相文字仍须明确阻断，不能将字段目录误报为全部支持");
  const auto source = symbol("<Circle2D><ID>c</ID><Radius>1</Radius><FutureFlag>true</FutureFlag></Circle2D>"
                              "<SymbolShape><ID>sh</ID><Shape>c</Shape></SymbolShape>");
  blocked(convert(source), "DISA_EXTENSION_UNSUPPORTED");
  blocked(convert(symbol("<Pin><ID>sh</ID><ElectricalType>invented</ElectricalType>"
      "<Location><X>0</X><Y>0</Y></Location><PinLength>0</PinLength><Rotation>0</Rotation></Pin>")), "INVALID_DISA_ENUM");
  blocked(convert(symbol("<Pin><ID>sh</ID><ElectricalType>Ground</ElectricalType>"
      "<Location><X>0</X><Y>0</Y></Location><PinLength>0</PinLength><Rotation>0</Rotation></Pin>")), "TARGET_SEMANTICS_UNCONFIRMED");
  blocked(convert(symbol("<Polycurve2D><ID>c</ID><Curve>c</Curve></Polycurve2D><SymbolShape><ID>sh</ID><Shape>c</Shape></SymbolShape>")), "CYCLIC_DISA_REFERENCE");
  for (const auto& enumeration : detail::standard_enums()) {
    const auto definitions = detail::standard_fields();
    const auto f = std::find_if(definitions.begin(), definitions.end(), [&](const auto& value) { return value.type == enumeration.name; });
    require(f != definitions.end(), "枚举必须有字段使用");
    auto values = std::string(enumeration.values) + "|not_a_standard_value";
    std::size_t begin = 0;
    while (begin < values.size()) {
      const auto end = values.find('|', begin);
      const auto value = values.substr(begin, end == values.npos ? end : end - begin);
      auto fields = "<ID>a</ID>" + field(std::string(f->name), value);
      if (f->owner == "Pin") {
        if (f->name != "ElectricalType") fields += "<ElectricalType>Power</ElectricalType>";
        fields += "<Location><X>0</X><Y>0</Y></Location><PinLength>0</PinLength><Rotation>0</Rotation>";
      }
      auto doc = detail::parse_disa_xml_document(root(field(std::string(f->owner), fields)));
      const auto node = detail::disa_xml_children(doc, *doc.root_index, f->owner).front();
      const auto diagnostics = detail::validate_standard_object(doc, node, false);
      const bool invalid = std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) { return d.code == "INVALID_DISA_ENUM"; });
      require(invalid == (value == "not_a_standard_value"), "标准枚举校验错误: " + value);
      if (end == values.npos) break;
      begin = end + 1;
    }
  }
}

void geometry_and_invariance() {
  const auto shape = "<SymbolShape><ID>sh</ID><Shape>r</Shape></SymbolShape>";
  const auto rectangle = "<Rectangle><ID>r</ID>" + point("Position", 2, 3) + "<Width>4</Width><Height>2</Height><Rotation>1.5707963267948966</Rotation></Rectangle>";
  auto source = symbol(rectangle + shape);
  auto package = parse_disa_symbol_package_xml(source);
  require(!has_blocking_disa_diagnostic(package), "旋转矩形应可转换");
  const auto lib = to_symbol_library_ir(package);
  const auto& g = lib.symbols.front().units.front().graphics.front().graphic;
  require(g.kind == "polyline" && g.points.size() == 5 && std::abs(g.points[1].x - 2) < 1e-9 && std::abs(g.points[1].y - 7) < 1e-9,
          "矩形必须绕 Position 旋转");
  const auto baseline = convert(source).artifacts.front().content;
  require(compact(convert(symbol(shape + rectangle)).artifacts.front().content) == compact(baseline), "对象顺序不可改变兼容几何");
  replace(source, "<ID>r</ID>", "<ID>renamed</ID>"); replace(source, "<Shape>r</Shape>", "<Shape>renamed</Shape>");
  require(compact(convert(source).artifacts.front().content) == compact(baseline), "ID 改名不可改变几何");
  std::string prefixed;
  for (std::size_t i = 0; i < source.size(); ++i) {
    prefixed += source[i];
    if (source[i] == '<') {
      if (i + 1 < source.size() && source[i + 1] == '/') prefixed += source[++i];
      prefixed += "d:";
    }
  }
  replace(prefixed, "xmlns=", "xmlns:d=");
  require(convert(prefixed).ok && compact(convert(prefixed).artifacts.front().content) == compact(baseline), "命名空间前缀应等价");
  replace(prefixed, "http://disa.org.cn", "http://wrong.invalid"); blocked(convert(prefixed), "XML_NAMESPACE_MISMATCH");
  const auto line = "<LineSegment2D><ID>l</ID>" + point("StartPoint", 0, 0) + point("EndPoint", 1, 0) + "</LineSegment2D>";
  const auto arc = "<Arc2D><ID>a</ID>" + point("CenterPoint", 1, 1) + "<Radius>1</Radius><StartAngle>-1.5707963267948966</StartAngle><EndAngle>0</EndAngle></Arc2D>";
  const auto mixed = symbol(line + arc + "<Polycurve2D><ID>r</ID><Curve>l</Curve><Curve>a</Curve></Polycurve2D>" + shape);
  auto result = convert(mixed);
  require(result.ok && has(result, "SYMBOL_CURVE_APPROXIMATED"), "混合曲线须有误差诊断");
  auto disconnected = mixed; replace(disconnected, "<EndPoint><X>1.000000", "<EndPoint><X>2.000000");
  require(has_blocking_disa_diagnostic(parse_disa_symbol_package_xml(disconnected)), "兼容曲线仍须连续");
  for (double radius : {0.01, 1.0, 100.0}) {
    const auto pts = detail::sample_arc({}, radius, 0, 3.141592653589793);
    for (std::size_t i = 1; i < pts.size(); ++i) {
      const auto midpoint = Point2D{(pts[i - 1].x + pts[i].x) / 2, (pts[i - 1].y + pts[i].y) / 2};
      require(radius - std::hypot(midpoint.x, midpoint.y) < 0.000901, "圆弧误差越界");
    }
  }
  const std::array<Point2D, 3> controls{{{0, 0}, {1, 2}, {2, 0}}};
  const auto curve = detail::sample_bezier(controls);
  require(curve.size() > 2 && curve.front().x == 0 && curve.back().x == 2, "非三次贝塞尔应有界离散");
  for (unsigned i = 0; i <= 1000; ++i) {
    const auto t = static_cast<double>(i) / 1000;
    Point2D p{2 * t, 4 * t * (1 - t)};
    double distance = 100;
    for (std::size_t j = 1; j < curve.size(); ++j) {
      const auto a = curve[j - 1], b = curve[j];
      const auto dx = b.x - a.x, dy = b.y - a.y;
      const auto factor = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
      distance = std::min(distance, std::hypot(p.x - a.x - factor * dx, p.y - a.y - factor * dy));
    }
    require(distance < 0.000901, "贝塞尔轮廓误差越界");
  }
}

void pin_text_and_property_ownership() {
  for (const auto& [source, target] : {std::pair{"Line", "line"}, {"Dot", "inverted"}, {"Clock", "clock"},
      {"DotClock", "inverted_clock"}, {"ClockLow", "clock_low"}, {"InputLow", "input_low"},
      {"OutputLow", "output_low"}, {"FallingEdgeClock", "edge_clock_high"}}) {
    const auto result = convert(symbol("<SymbolAttribute><ID>name</ID><Key>Pin Name</Key><Value>N</Value></SymbolAttribute>"
        "<SymbolAttribute><ID>number</ID><Key>Pin Number</Key><Value>1</Value></SymbolAttribute>"
        "<Pin><ID>sh</ID><PinName>name</PinName><PinNumber>number</PinNumber><ElectricalType>Input</ElectricalType>"
        "<Location><X>0</X><Y>0</Y></Location><PinLength>0</PinLength><Rotation>0</Rotation>" + field("PinShape", source) + "</Pin>"));
    require(result.ok && compact(result.artifacts.front().content).find(std::string("(pin input ") + target) != std::string::npos,
            "引脚样式必须逐一映射");
  }
  const auto source = root("<FontDefinition><ID>font</ID><Align>TopRight</Align></FontDefinition>"
      "<Text2D><ID>text</ID><FontDefinition>font</FontDefinition><FontSize>1</FontSize>" + point("OriginPoint", 4, 5) + "<Text>LABEL</Text></Text2D>"
      "<SymbolAttribute><ID>name</ID><Key>Pin Name</Key><Value>LABEL</Value><Text>text</Text></SymbolAttribute>"
      "<SymbolAttribute><ID>number</ID><Key>Pin Number</Key><Value>1</Value></SymbolAttribute>"
      "<Pin><ID>p</ID><PinName>name</PinName><PinNumber>number</PinNumber><ElectricalType>Input</ElectricalType>"
      "<Location><X>0</X><Y>0</Y></Location><PinLength>0</PinLength><Rotation>0</Rotation></Pin>"
      "<SymbolAttribute><ID>a</ID><Key>OwnerA</Key><Value>A</Value></SymbolAttribute>"
      "<SymbolAttribute><ID>b</ID><Key>OwnerB</Key><Value>B</Value></SymbolAttribute>"
      "<Symbol><ID>s1</ID><Name>A</Name><SubPart><Name>1</Name><Shapes>a</Shapes><Shapes>p</Shapes></SubPart>"
      "<SubPart><Name>2</Name><Shapes>p</Shapes></SubPart></Symbol>"
      "<Symbol><ID>s2</ID><Name>B</Name><SubPart><Name>1</Name><Shapes>b</Shapes></SubPart></Symbol>");
  require(convert(source).ok, "子件属性应按所属子件保留并给出静态编辑告警");
  auto lossless = source;
  replace(lossless, "<SymbolAttribute><ID>a</ID><Key>OwnerA</Key><Value>A</Value></SymbolAttribute>",
      "<SymbolAttribute><ID>a</ID><Key>Reference</Key><Value>U</Value><ValueVisible>false</ValueVisible></SymbolAttribute>");
  auto package = parse_disa_symbol_package_xml(lossless);
  require(!has_blocking_disa_diagnostic(package) && convert(lossless).ok,
          "多部件共用隐藏标准属性及独立符号原生属性必须能无损转换");
  auto lib = to_symbol_library_ir(package);
  require(lib.symbols.size() == 2 && lib.symbols[0].units.size() == 2, "归属检查前必须生成两个符号及两个部件");
  require(lib.symbols[0].units[0].name != lib.symbols[0].units[1].name, "多部件必须有不同的目标单元名");
  for (const auto& property : lib.symbols[0].properties) require(property.key != "OwnerB", "属性不可跨符号泄漏");
  require(std::any_of(lib.symbols[1].properties.begin(), lib.symbols[1].properties.end(),
      [](const auto& property) { return property.key == "OwnerB" && property.value == "B"; }), "独立符号属性不能被丢弃");
  const auto out = compact(serialize_gsym(lib));
  require(out.find("(name \"LABEL\" (effects (font (size 1 1)) (justify right top))") != out.npos &&
          out.find("(text \"LABEL\"") == out.npos, "标签值与样式必须归属引脚，不能复制独立 text");
  require(has(convert(lossless), "PIN_LABEL_POSITION_APPROXIMATED"), "原生标签布局必须明确告警");
}

void footprint_semantics() {
  auto source = read("cpp/tests/fixtures/standard-smd.dfoo");
  const auto success = convert(source, true);
  require(success.ok && success.metrics.pad_count == 1 && success.metrics.graphic_count == 1, "标准 SMD 基线");
  require(success.artifacts.front().content.find("(at 3 -4 0)") != std::string::npos, "焊盘位置/Y 翻转错误");
  auto renamed = source; replace(renamed, "<ID>r</ID>", "<ID>renamed</ID>");
  replace(renamed, "<Shape>r</Shape>", "<Shape>renamed</Shape>");
  auto same = convert(renamed, true);
  require(same.ok && compact(same.artifacts.front().content, true) == compact(success.artifacts.front().content, true),
          "DFOO 引用 ID 改名不能改变制造语义");
  auto huge = source; replace(huge, "<Width>2</Width>", "<Width>1e308</Width>");
  require(!convert(huge, true).ok && convert(huge, true).artifacts.empty(), "超出目标精度时不得输出空壳");
  auto extra = source; replace(extra, "<RegularPad>shape</RegularPad>", "<RegularPad>shape</RegularPad><AntiPad>shape</AntiPad>");
  const auto anti = convert(extra, true);
  require(anti.ok && compact(anti.artifacts.front().content).find("(antipad (rectangle") != std::string::npos,
          "铜层隔离形状必须保留为原生 antipad，而非删除或降级");
  extra = source; replace(extra, "<Shape>r</Shape>", "<Shape>r</Shape><Shape>r</Shape>");
  blocked(convert(extra, true), "TARGET_SEMANTICS_UNCONFIRMED");
  for (const auto type : {"Fill", "Keepout", "Keepin"}) {
    extra = source;
    replace(extra, "<Shapes>line</Shapes>", "<Shapes>line</Shapes><Shapes>region</Shapes>");
    replace(extra, "</root>", "<Polygon2D><ID>polygon</ID><Outline>r</Outline></Polygon2D><FootprintRegion><ID>region</ID><Layer>TopLayer</Layer>" +
      field("RegionType", type) + (std::string_view(type) == "Fill" ? "" : "<ProhibitedOption>Pad</ProhibitedOption>") +
      "<Shape>polygon</Shape></FootprintRegion></root>");
    const auto region = convert(extra, true);
    if (std::string_view(type) == "Keepout")
      require(region.ok && region.metrics.graphic_count == 2 &&
              region.artifacts.front().content.find("(keepout") != std::string::npos,
              "有完整已验证规则映射的区域必须形成原生Keepout");
    else require(region.ok && region.artifacts.front().content.find(
        std::string_view(type) == "Fill" ? "(zone" : "RegionType") != std::string::npos,
        "Fill须原生填充，Keepin须保留中性边界与规则属性");
  }
  extra = source; replace(extra, "SMDPad", "ThroughPad");
  replace(extra, "</PadStack>", "<Drill><HoleShape>hole</HoleShape><Plated>true</Plated>" + point("DrillArray", 0, 0) + "</Drill></PadStack>");
  replace(extra, "</root>", "<Circle2D><ID>hole</ID>" + point("CenterPoint", 0, 0) + "<Radius>0.2</Radius></Circle2D></root>");
  auto through = convert(extra, true);
  require(through.ok && through.artifacts.front().content.find("END LAYER") == std::string::npos &&
          through.artifacts.front().content.find("DEFAULT INTERNAL") == std::string::npos, "有孔不代表可以补造铜层");
  const auto single_hole = extra;
  replace(extra, "</Drill>", point("DrillArray", 1, 0) + "</Drill>"); blocked(convert(extra, true), "TARGET_SEMANTICS_UNCONFIRMED");
  extra = single_hole; replace(extra, "</Drill>", point("HoleTolerance", 0.01, 0.01) + "</Drill>");
  const auto hole_tolerance = convert(extra, true);
  require(hole_tolerance.ok && hole_tolerance.artifacts.front().content.find("Drill/HoleTolerance/X") != std::string::npos,
          "孔公差须保留为绑定实际栈的原生属性");
  extra = source; replace(extra, "<Rotation>0</Rotation>", "<Rotation>1</Rotation>");
  require(convert(extra, true).ok, "共同局部旋转应由原生pad角表达");
  extra = single_hole; replace(extra, point("DrillArray", 0, 0), point("DrillArray", 1, 0));
  const auto offset_hole = convert(extra, true);
  require(offset_hole.ok, "独立孔偏移应由原生焊盘栈表达");
  const auto offset_geometry = compact(offset_hole.artifacts.front().content);
  require(offset_geometry.find("(at 4 -4 0)") != std::string::npos &&
          offset_geometry.find("(offsetX -1000000)") != std::string::npos &&
          offset_geometry.find("(size 400000 400000)") != std::string::npos,
          "1mm孔偏移须移动孔中心并补偿正铜偏移，保持孔径");
  const auto bus = convert(read("BUSPCI.xml.dfoo"), true);
  require(bus.ok && bus.metrics.pad_count == 120 && bus.artifacts.front().content.find("BlindBuriedVia") != std::string::npos,
          "真实BUSPCI须保留120焊盘及源类型属性并完成转换");
  extra = single_hole; replace(extra, "ThroughPad", "BlindBuriedVia");
  replace(extra, point("DrillArray", 0, 0), point("DrillArray", 0.0005, 0));
  const auto tiny_offset = convert(extra, true);
  require(tiny_offset.ok && tiny_offset.artifacts.front().content.find("BlindBuriedVia") != std::string::npos,
          "总轮廓误差预算内的微小孔中心差可表达，仍须保留原栈类型");
  replace(extra, point("DrillArray", 0.0005, 0), point("DrillArray", 0.0011, 0));
  const auto precise_offset = convert(extra, true);
  require(precise_offset.ok && precise_offset.artifacts.front().content.find("BlindBuriedVia") != std::string::npos,
          "独立孔偏移不受共心近似阈值限制，仍须保留原栈类型");
  const auto precise_geometry = compact(precise_offset.artifacts.front().content);
  require(precise_geometry.find("(at 3.0011 -4 0)") != std::string::npos &&
          precise_geometry.find("(offsetX -1100)") != std::string::npos &&
          precise_geometry.find("(size 400000 400000)") != std::string::npos,
          "0.0011mm独立偏移须保持全局孔中心、铜面中心和孔径");
}

void legacy_fields_and_zero_paste_boundary() {
  auto source = read("cpp/tests/fixtures/standard-symbol.dsym");
  replace(source, "</Symbol>", "<Purpose/><IsHomogeneous>false</IsHomogeneous><Tolerance>"
      "<IsZero>true</IsZero><LimitsValue>1e-8</LimitsValue><ToleranceType>DistanceTolerance</ToleranceType></Tolerance></Symbol>");
  const auto tolerance = convert(source);
  require(tolerance.ok && tolerance.artifacts.front().content.find("Tolerance/0/Limit") == std::string::npos &&
          std::any_of(tolerance.diagnostics.begin(), tolerance.diagnostics.end(), [](const auto& d) {
            return d.code == "GSYM_METADATA_NOT_EXPORTED" && d.message.find("Tolerance=3") != std::string::npos;
          }), "GSYM根容差不生成属性且必须明确汇总未导出的源字段副本");
  replace(source, "1e-8", "nan"); blocked(convert(source), "INVALID_DISA_NUMBER");
  source = read("cpp/tests/fixtures/standard-smd.dfoo");
  replace(source, "</PadStack>", "<LayerPadShape><Layer>TopPasteMaskLayer</Layer><RegularPad>empty</RegularPad></LayerPadShape></PadStack>");
  replace(source, "</root>", "<Rectangle><ID>zero</ID><Width>0</Width><Height>0</Height></Rectangle>"
      "<PadShape><ID>empty</ID><Shape>zero</Shape></PadShape></root>");
  const auto paste = convert(source, true);
  require(paste.ok &&
          paste.artifacts.front().content.find("mask_past_top") == std::string::npos, "零锡膏不生成几何");
  auto bad = source; replace(bad, "TopPasteMaskLayer", "BottomLayer");
  blocked(convert(bad, true), "INVALID_DISA_GEOMETRY");
  bad = source; replace(bad, "<Width>0</Width>", "<Width>-1</Width>");
  blocked(convert(bad, true), "INVALID_DISA_GEOMETRY");
  bad = source; replace(bad, "</PadStack>", "<Drill><HoleShape>zero</HoleShape></Drill></PadStack>");
  blocked(convert(bad, true), "INVALID_DISA_GEOMETRY");
  bad = source; replace(bad, "<RegularPad>shape</RegularPad>", "<RegularPad>empty</RegularPad>");
  blocked(convert(bad, true), "INVALID_DISA_GEOMETRY");
}
void footprint_rectangle_origin() {
  for (const bool rotated : {false, true}) for (const bool via_curve : {false, true})
    for (const auto* layer : {"TopSilkscreenLayer", "TopAssemblyLayer", "DocumentLayer"}) {
      const auto rectangle = "<Rectangle><ID>r</ID>" + point("Position", 2, 3) +
          "<Width>4</Width><Height>2</Height>" + field("Rotation", rotated ? "1.5707963267948966" : "0") + "</Rectangle>";
      const auto source = root(rectangle + (via_curve ? "<Polycurve2D><ID>curve</ID><Curve>r</Curve></Polycurve2D>" : "") +
          "<FootprintLine><ID>line</ID>" + field("Shape", via_curve ? "curve" : "r") + field("Layer", layer) +
          "<LineWidth>0.2</LineWidth></FootprintLine><Footprint><ID>fp</ID><Name>rectangle</Name><Shapes>line</Shapes></Footprint>");
      const auto package = parse_disa_footprint_package_xml(source);
      require(!has_blocking_footprint_diagnostic(package) && package.ir.footprints.size() == 1,
              "直接引用矩形必须可转换");
      const auto& lines = package.ir.footprints.front().lines;
      const std::vector<Point2D> expected = rotated ? std::vector<Point2D>{{2, 3}, {2, 7}, {4, 7}, {4, 3}} :
          std::vector<Point2D>{{2, 3}, {6, 3}, {6, 1}, {2, 1}};
      require(lines.size() == 4, "矩形必须保留四条边");
      for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& start = expected[i];
        const auto& end = expected[(i + 1) % expected.size()];
        require(std::hypot(lines[i].start.x - start.x, lines[i].start.y - start.y) < 1e-9 &&
                std::hypot(lines[i].end.x - end.x, lines[i].end.y - end.y) < 1e-9 && lines[i].width == 0.2,
                "轮廓必须以 Position 为左上角和旋转原点，保持闭合与线宽");
      }
      require(convert(source, true).ok, "修正后的矩形必须能导出 GFTP");
    }
}

void empty_rectangle_chamfers() {
  const auto rectangle = "<Rectangle><ID>r</ID>" + point("Position", 0, 0) +
      "<Width>2</Width><Height>1</Height></Rectangle>";
  const auto check_object = [&](const std::string& fields, const std::string& expected = "") {
    auto source = rectangle;
    replace(source, "</Rectangle>", fields + "</Rectangle>");
    const auto doc = detail::parse_disa_xml_document(root(source));
    const auto node = detail::disa_xml_children(doc, *doc.root_index, "Rectangle").front();
    const auto diagnostics = detail::validate_standard_object(doc, node, false);
    const auto found = std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& d) {
      return d.severity == "blocking" && (expected.empty() || d.code == expected);
    });
    require(found == !expected.empty(), "对象校验不应放宽倒角以外的规则: " + expected);
  };
  for (const bool footprint : {false, true}) {
    const auto source = footprint ? read("cpp/tests/fixtures/standard-smd.dfoo") :
        symbol(rectangle + "<SymbolShape><ID>sh</ID><Shape>r</Shape></SymbolShape>");
    const auto baseline = convert(source, footprint);
    require(baseline.ok, "缺省倒角必须可转换");
    const auto with_fields = [&](const std::string& fields) {
      auto variant = source;
      replace(variant, "</Rectangle>", fields + "</Rectangle>");
      return convert(variant, footprint);
    };
    for (const auto& fields : {
        std::string("<ChamferX/><ChamferY/>"),
        std::string("<ChamferX></ChamferX><ChamferY></ChamferY>"),
        std::string("<ChamferX> \t\r\n</ChamferX><ChamferY><![CDATA[ \t\n]]></ChamferY>"),
        std::string("<ChamferX>0</ChamferX><ChamferY>0</ChamferY>")}) {
      const auto result = with_fields(fields);
      require(result.ok && result.artifacts.size() == 1 &&
          compact(result.artifacts.front().content) == compact(baseline.artifacts.front().content),
          "空白、缺省和零倒角必须产生一致输出");
      const auto warnings = std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
        return d.severity == "warning" && d.code == "DISA_LEGACY_COMPATIBILITY" &&
            d.message.find("空倒角") != std::string::npos;
      });
      require(warnings == (fields.find(">0<") == fields.npos ? 2 : 0), "空倒角必须逐字段告警且不重复");
      check_object(fields);
    }
    for (const auto* name : {"ChamferX", "ChamferY"}) {
      for (const auto* value : {"bad", "1oops", "NaN", "INF", "-INF", "1e309"}) {
        const auto fields = field(name, value);
        blocked(with_fields(fields), "INVALID_DISA_NUMBER");
        check_object(fields, "INVALID_DISA_NUMBER");
      }
      const auto duplicate = field(name, "") + field(name, "0");
      blocked(with_fields(duplicate), "INVALID_DISA_CARDINALITY");
      check_object(duplicate, "INVALID_DISA_CARDINALITY");
      const auto nested = field(name, "<Value/>");
      blocked(with_fields(nested), "INVALID_DISA_SCALAR");
      check_object(nested, "UNSUPPORTED_DISA_FIELD");
      const auto nonzero = with_fields(field(name, "0.29"));
      require(nonzero.ok && compact(nonzero.artifacts.front().content) == compact(baseline.artifacts.front().content),
              "未声明活动角时非零倒角尺寸不改变普通矩形");
    }
    auto empty_width = source;
    replace(empty_width, "<Width>2</Width>", "<Width/>");
    blocked(convert(empty_width, footprint), "INVALID_DISA_NUMBER");
    check_object("<Rotation/>", "INVALID_DISA_NUMBER");
  }
}

void fill_and_visibility() {
  const auto circle = "<Circle2D><ID>c</ID><Radius>1</Radius></Circle2D>";
  const auto styled = [&](const std::string& style, const std::string& line = "true") {
    return symbol(std::string(circle) + "<SymbolShape><ID>sh</ID><Shape>c</Shape><LineVisible>" + line +
                  "</LineVisible><FillColor>112233FF</FillColor><FillStyle>Solid</FillStyle>" + style + "</SymbolShape>");
  };
  for (const auto& source : {styled("<FillVisible>false</FillVisible>"),
      symbol(std::string(circle) + "<SymbolShape><ID>sh</ID><Shape>c</Shape></SymbolShape>"),
      symbol(std::string(circle) + "<SymbolShape><ID>sh</ID><Shape>c</Shape><FillStyle>None</FillStyle>"
             "<FillColor>112233FF</FillColor></SymbolShape>")}) {
    const auto result = convert(source);
    require(result.ok, "无填充样例须成功");
    const auto out = compact(result.artifacts.front().content);
    require(out.find("(fill (type none))") != out.npos && out.find("(fill (type none) (color") == out.npos,
            "关闭填充时不得导出颜色");
  }
  auto transparent = styled("<FillVisible>true</FillVisible>");
  replace(transparent, "112233FF", "11223300");
  require(compact(convert(transparent).artifacts.front().content).find("(fill (type none))") != std::string::npos,
          "透明填充应为无填充");
  const auto solid = compact(convert(styled("<FillVisible>true</FillVisible>")).artifacts.front().content);
  require(solid.find("(fill (type outline) (color 17 34 51 1))") != solid.npos, "显式实心填充必须保留");
  const auto hidden_source = styled("<FillVisible>false</FillVisible>", "false");
  const auto hidden = convert(hidden_source);
  require(hidden.ok && compact(hidden.artifacts.front().content).find("(circle") == std::string::npos,
          "完全不可见的图形不得生成可见轮廓");
  auto conflict = hidden_source;
  replace(conflict, "</SymbolShape>", "<LineColor>A00000FF</LineColor></SymbolShape>");
  const auto official = convert(conflict);
  require(official.ok && compact(official.artifacts.front().content).find("(circle") == std::string::npos,
          "显式不可见的轮廓不能因非透明颜色重新变为可见");
  replace(conflict, "A00000FF", "A0000000");
  require(compact(convert(conflict).artifacts.front().content).find("(circle") == std::string::npos,
          "全透明轮廓与不可见填充不得输出图形");
  auto invalid = hidden_source;
  replace(invalid, "<Radius>1</Radius>", "<Radius>-1</Radius>");
  blocked(convert(invalid), "INVALID_DISA_GEOMETRY");
}
}  // namespace
int main() {
  try { coverage_and_unknown_fields(); geometry_and_invariance(); pin_text_and_property_ownership(); footprint_semantics(); legacy_fields_and_zero_paste_boundary(); footprint_rectangle_origin(); empty_rectangle_chamfers(); fill_and_visibility(); }
  catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
