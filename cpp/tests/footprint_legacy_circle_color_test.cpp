#include "disa_converter/converter.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace disa_converter;
void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

void replace(std::string& text, const std::string& before, const std::string& after) {
  const auto position = text.find(before);
  require(position != text.npos, "测试替换必须命中源文本: " + before);
  text.replace(position, before.size(), after);
}

std::string root(const std::string& objects, const std::string& shapes) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + objects +
      "<Footprint><ID>f</ID><Name>legacy-circle-color</Name>" + shapes + "</Footprint></root>";
}

std::string circles(bool wrapped = true, bool shared = false) {
  std::string objects, shapes;
  for (const auto* id : {"1", "2"}) {
    const std::string suffix = id;
    objects += "<Circle2D><ID>c" + suffix + "</ID><CenterPoint><X>-3.81</X><Y>10.172</Y>"
        "</CenterPoint><Radius>0.2</Radius></Circle2D>";
    if (wrapped && (!shared || suffix == "1"))
      objects += "<Polycurve2D><ID>p" + suffix + "</ID><Curve>c" + suffix + "</Curve></Polycurve2D>";
    objects += "<FootprintLine><ID>l" + suffix + "</ID><Depth>" + suffix + "</Depth><Shape>" +
        (wrapped ? "p" : "c") + (shared ? "1" : suffix) + "</Shape><Layer>" +
        (suffix == "1" ? "TopSilkscreenLayer" : "TopAssemblyLayer") +
        "</Layer><LineWidth>0.4</LineWidth></FootprintLine>";
    shapes += "<Shapes>l" + suffix + "</Shapes>";
  }
  return root(objects, shapes);
}

std::string attributes(const std::string& field) {
  std::string objects, shapes;
  for (const auto* id : {"1", "2"}) {
    const std::string suffix = id;
    objects += "<Text2D><ID>t" + suffix + "</ID><Text>TEXT</Text><OriginPoint><X>" + suffix +
        "</X><Y>2</Y></OriginPoint><FontSize>1</FontSize></Text2D>"
        "<FootprintAttribute><ID>a" + suffix + "</ID><Key>Note" + suffix +
        "</Key><Value>TEXT</Value><Text>t" + suffix + "</Text><Layer>" +
        (suffix == "1" ? "TopSilkscreenLayer" : "TopAssemblyLayer") +
        "</Layer><KeyVisible>false</KeyVisible><ValueVisible>true</ValueVisible>" + field + "</FootprintAttribute>";
    shapes += "<Shapes>a" + suffix + "</Shapes>";
  }
  return root(objects, shapes);
}

CliResult convert(const std::string& source, bool footprint = true) {
  ConversionRequest request{};
  request.input_name = footprint ? "legacy.dfoo" : "legacy.dsym";
  request.input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym";
  return run_conversion(request, source);
}

std::size_t diagnostics(const CliResult& result, std::string_view code, std::string_view severity) {
  return static_cast<std::size_t>(std::count_if(result.diagnostics.begin(), result.diagnostics.end(),
      [&](const auto& diagnostic) { return diagnostic.code == code && diagnostic.severity == severity; }));
}

SExprNode output(const CliResult& result) {
  std::string message = "兼容输入必须转换成功";
  for (const auto& diagnostic : result.diagnostics) message += "\n" + diagnostic.code + ": " + diagnostic.message;
  require(result.ok && result.exit_code == 0 && result.artifacts.size() == 1, message);
  return parse_s_expr_document(result.artifacts.front().content).expressions.front();
}

bool headed(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().value == head;
}

std::vector<std::string> native_graphics(const SExprNode& node) {
  std::vector<std::string> result;
  for (const auto& item : node.items)
    if (headed(item, "fp_line") || headed(item, "fp_text")) result.push_back(print_s_expr_node(item));
  return result;
}

std::string property(const SExprNode& node, const std::string& name) {
  const auto found = std::find_if(node.items.begin(), node.items.end(), [&](const auto& item) {
    return headed(item, "property") && item.items.size() > 2 && item.items[1].value == name;
  });
  require(found != node.items.end(), "缺少语义属性: " + name);
  return found->items[2].value;
}

void blocked(const std::string& source, std::string_view code, bool footprint = true) {
  const auto result = convert(source, footprint);
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && diagnostics(result, code, "blocking") > 0,
          "无效输入必须阻断且不发布产物: " + std::string(code));
}

void compatible_circles() {
  for (const bool shared : {false, true}) {
    const auto result = convert(circles(true, shared));
    const auto target = output(result);
    require(diagnostics(result, "DISA_CIRCLE_CURVE_REFERENCE", "warning") == (shared ? 1U : 2U),
            "每个兼容单圆包装必须产生一次明确告警");
    const auto expected = native_graphics(output(convert(circles(false, shared))));
    require(!expected.empty() && native_graphics(target) == expected,
            "单圆包装必须与直接圆的圆心、半径、线宽、图层及来源身份一致");
    for (const auto* id : {"l1", "l2"})
      require(property(target, "DISA.Semantics/FootprintLine/" + std::string(id) + "/Target").find("$/") == 0,
              "兼容圆必须保持封装线的目标绑定");
  }
  auto spaced = circles();
  for (const auto* field : {"ID", "Curve"})
    replace(spaced, "<" + std::string(field) + ">c1</" + field + ">",
            "<" + std::string(field) + "> c1 </" + field + ">");
  replace(spaced, "<ID>p1</ID>", "<ID> p1 </ID>");
  replace(spaced, "<Shape>p1</Shape>", "<Shape> p1 </Shape>");
  output(convert(spaced));
}

void rejects_other_circle_roles() {
  const std::string line = "<LineSegment2D><ID>segment</ID><StartPoint><X>0</X><Y>0</Y></StartPoint>"
      "<EndPoint><X>1</X><Y>0</Y></EndPoint></LineSegment2D>";
  for (const auto* extra : {"<Curve>c1</Curve>", "<Curve>segment</Curve>"}) {
    auto source = circles();
    replace(source, "<Curve>c1</Curve>", "<Curve>c1</Curve>" + std::string(extra));
    replace(source, "</root>", line + "</root>");
    blocked(source, "INVALID_DISA_REFERENCE_TYPE");
  }
  for (const auto* consumer : {
      "<Polygon2D><ID>face</ID><Outline>p1</Outline></Polygon2D>",
      "<Stroke><ID>stroke</ID><Curve>p1</Curve><Width>0.1</Width></Stroke>",
      "<Polycurve2D><ID>nested</ID><Curve>p1</Curve></Polycurve2D>"}) {
    auto source = circles();
    replace(source, "</root>", std::string(consumer) + "</root>");
    blocked(source, "INVALID_DISA_REFERENCE_TYPE");
  }
  auto orphan = circles();
  replace(orphan, "<Shape>p1</Shape>", "<Shape>c1</Shape>");
  blocked(orphan, "INVALID_DISA_REFERENCE_TYPE");
  for (const auto* radius : {"0", "-0.2"}) {
    auto source = circles();
    replace(source, "<Radius>0.2</Radius>", "<Radius>" + std::string(radius) + "</Radius>");
    blocked(source, "INVALID_DISA_GEOMETRY");
  }
  auto missing = circles();
  replace(missing, "<Curve>c1</Curve>", "<Curve>missing</Curve>");
  blocked(missing, "MISSING_OBJECT_REFERENCE");
  auto duplicate = circles();
  replace(duplicate, "<ID>c2</ID>", "<ID>c1</ID>");
  blocked(duplicate, "DUPLICATE_DISA_ID");
  auto extension = circles();
  replace(extension, "</Circle2D>", "<FutureFlag>true</FutureFlag></Circle2D>");
  blocked(extension, "UNSUPPORTED_DISA_FIELD");
  const std::string symbol = "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<Polycurve2D><ID>p</ID><Curve>c</Curve></Polycurve2D><SymbolShape><ID>shape</ID><Shape>p</Shape></SymbolShape>"
      "<Symbol><ID>s</ID><Name>symbol</Name><SubPart><Name>1</Name><Shapes>shape</Shapes></SubPart></Symbol></root>";
  blocked(symbol, "INVALID_DISA_REFERENCE_TYPE", false);
}

void compatible_black_attributes() {
  const auto baseline = output(convert(attributes("")));
  for (const auto* color : {"000000FF", "000000ff", "000000fF"}) {
    const auto result = convert(attributes("<FillColor>" + std::string(color) + "</FillColor>"));
    const auto target = output(result);
    require(diagnostics(result, "FOOTPRINT_ATTRIBUTE_COLOR_PRESERVED", "warning") == 2,
            "每个属性颜色必须单独告警");
    require(native_graphics(target) == native_graphics(baseline), "兼容黑色不得改变文字内容、布局和图层");
    for (const auto* id : {"a1", "a2"}) {
      const auto prefix = "DISA.Semantics/FootprintAttribute/" + std::string(id);
      require(property(target, prefix + "/FillColor") == "000000FF", "属性源颜色必须保留为规范化RGBA");
      require(property(target, prefix + "/Target") == property(baseline, prefix + "/Target"),
              "新增颜色语义不得改变目标绑定");
    }
  }
  output(convert(attributes("<d:FillColor xmlns:d=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
                            "000000FF</d:FillColor>")));
}

void rejects_unsupported_colors() {
  for (const auto* color : {"FF0000FF", "00000080", "00000000", "FFFFFFFF"})
    blocked(attributes("<FillColor>" + std::string(color) + "</FillColor>"), "UNSUPPORTED_DISA_FIELD");
  for (const auto* color : {"", "black", "#000000FF", "000000", "000000FFF", "000000FG"})
    blocked(attributes("<FillColor>" + std::string(color) + "</FillColor>"), "INVALID_DISA_COLOR");
  blocked(attributes("<FillColor>000000FF</FillColor><FillColor>000000FF</FillColor>"), "INVALID_DISA_CARDINALITY");
  blocked(attributes("<FillColor><value>000000FF</value></FillColor>"), "INVALID_DISA_SCALAR");
  blocked(attributes("<FillColor xmlns=\"urn:future\">000000FF</FillColor>"), "UNSUPPORTED_DISA_FIELD");
  blocked(attributes("<FillColor extra=\"1\">000000FF</FillColor>"), "UNSUPPORTED_DISA_FIELD");
  auto text_color = attributes("");
  replace(text_color, "</Text2D>", "<FillColor>000000FF</FillColor></Text2D>");
  blocked(text_color, "UNSUPPORTED_DISA_FIELD");
}

void diagnostic_expansion_is_bounded() {
  std::string fields;
  for (std::size_t index = 0; index < 4096; ++index) fields += "<FillColor>000000FF</FillColor>";
  const std::string identity(65536, 'i');
  const auto source = root("<FootprintAttribute><ID>" + identity + "</ID><Key>Note</Key><Value>TEXT</Value>" +
      fields + "</FootprintAttribute>", "<Shapes>" + identity + "</Shapes>");
  const auto result = convert(source);
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && result.output_files.empty() &&
          diagnostics(result, "RESOURCE_LIMIT_EXCEEDED", "blocking") == 1,
          "长ID放大的重复颜色告警必须受资源预算限制且不发布产物");
}
}  // namespace

int main() {
  try {
    compatible_circles();
    rejects_other_circle_roles();
    compatible_black_attributes();
    rejects_unsupported_colors();
    diagnostic_expansion_is_bounded();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
