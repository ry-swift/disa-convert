#include "disa_converter/converter.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace disa_converter;
namespace {
void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

std::string xml_text(std::string_view value) {
  std::string result;
  for (const char ch : value) {
    if (ch == '&') result += "&amp;";
    else if (ch == '<') result += "&lt;";
    else if (ch == '>') result += "&gt;";
    else result += ch;
  }
  return result;
}

void set_layer(std::string& source, std::string_view object, std::optional<std::string_view> layer) {
  const auto begin = source.find("<" + std::string(object) + ">");
  require(begin != source.npos, "测试对象必须存在");
  const auto field = source.find("<Layer>", begin);
  const auto end = source.find("</Layer>", field);
  require(field != source.npos && end != source.npos, "测试层字段必须存在");
  source.replace(field, end + 8 - field, layer ? "<Layer>" + xml_text(*layer) + "</Layer>" : "");
}

std::string source_for(std::string_view layer) {
  std::ifstream file(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/tests/fixtures/standard-smd.dfoo");
  require(bool(file), "必须读取标准封装夹具");
  std::string source{std::istreambuf_iterator<char>(file), {}};
  const std::string objects =
      "<Polycurve2D><ID>region-curve</ID><Curve>r</Curve></Polycurve2D>"
      "<Polygon2D><ID>polygon</ID><Outline>region-curve</Outline></Polygon2D>"
      "<FootprintRegion><ID>region</ID><Layer>DocumentLayer</Layer>"
      "<RegionType>Fill</RegionType><Shape>polygon</Shape></FootprintRegion>"
      "<Text2D><ID>label-text</ID><Text>LABEL</Text><OriginPoint><X>1</X><Y>2</Y></OriginPoint>"
      "<FontSize>1.1</FontSize></Text2D>"
      "<Text2D><ID>reference-text</ID><Text>U1</Text><OriginPoint><X>3</X><Y>4</Y></OriginPoint>"
      "<FontSize>0.8</FontSize></Text2D>"
      "<FootprintText><ID>label</ID><Layer>DocumentLayer</Layer><Text>label-text</Text></FootprintText>"
      "<FootprintAttribute><ID>attribute</ID><Key>Designator</Key><Value>U1</Value>"
      "<Layer>DocumentLayer</Layer><Text>reference-text</Text><ValueVisible>true</ValueVisible></FootprintAttribute>";
  source.insert(source.find("<Footprint>"), objects);
  source.insert(source.find("</Footprint>"), "<Shapes>region</Shapes><Shapes>label</Shapes><Shapes>attribute</Shapes>");
  for (const auto* object : {"FootprintLine", "FootprintRegion", "FootprintText", "FootprintAttribute"})
    set_layer(source, object, layer);
  return source;
}

CliResult convert(const std::string& source) {
  return run_conversion({.input_name = "custom-layers.dfoo", .input_format = "disa-xml-dfoo"}, source);
}

bool headed(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().value == head;
}

const SExprNode& child(const SExprNode& node, std::string_view head) {
  const auto found = std::find_if(node.items.begin(), node.items.end(),
      [&](const auto& item) { return headed(item, head); });
  require(found != node.items.end(), "输出缺少字段: " + std::string(head));
  return *found;
}

SExprNode output(const CliResult& result, std::string_view source_layer) {
  std::string failure = "图形层转换失败: " + std::string(source_layer) + ", exit=" + std::to_string(result.exit_code);
  for (const auto& diagnostic : result.diagnostics)
    failure += "\n" + diagnostic.severity + " " + diagnostic.code + ": " + diagnostic.message;
  require(result.ok && result.exit_code == 0 && result.artifacts.size() == 1, failure);
  auto document = parse_s_expr_document(result.artifacts.front().content);
  require(document.expressions.size() == 1 && headed(document.expressions.front(), "footprint"),
          "转义后的层名不得插入额外表达式");
  return std::move(document.expressions.front());
}

std::vector<std::string> geometry_without_layers(const SExprNode& root) {
  std::vector<std::string> nodes;
  for (auto node : root.items) {
    if (!headed(node, "fp_line") && !headed(node, "fp_text") &&
        !headed(node, "pad") && !headed(node, "gpadstack")) continue;
    node.items.erase(std::remove_if(node.items.begin(), node.items.end(), [](const auto& field) {
      return headed(field, "layer") || headed(field, "subclass_des");
    }), node.items.end());
    nodes.push_back(print_s_expr_node(node));
  }
  return nodes;
}

void check_layers(const SExprNode& root, std::string_view line_layer, std::string_view text_layer) {
  std::size_t lines = 0, texts = 0, pads = 0;
  for (const auto& node : root.items) {
    const bool line = headed(node, "fp_line");
    const bool source_text = headed(node, "fp_text") && node.items.at(1).value != "value";
    if (line || source_text) {
      const auto& layer = child(node, "layer");
      const auto& subclass = child(node, "subclass_des");
      require(layer.items.size() == 2 && layer.items[1].atom_type == SExprAtomType::String &&
              layer.items[1].value == (line ? line_layer : text_layer), "输出层名必须完整保留");
      require(subclass.items.size() == 3 && subclass.items[2].atom_type == SExprAtomType::String &&
              subclass.items[2].value == text_layer, "subclass_des 必须保留完整层名");
      if (line) ++lines;
      else ++texts;
    }
    if (headed(node, "pad")) ++pads;
  }
  require(lines == 5 && texts == 2 && pads == 1, "必须保留线、区域轮廓、文字、属性及焊盘数量");
}

void preserves_custom_layers() {
  const auto baseline = output(convert(source_for("TopSilkscreenLayer")), "TopSilkscreenLayer");
  check_layers(baseline, "SILKTOP", "Silkscreen_Top");
  for (const auto* layer : {"MECHANICAL13", "MECHANICAL15", "mechanical", "Part RefDes/Silkscreen_Top",
                            "自定义 机械层", "  assembly notes  ", "mechanical\"\\(layer \"TopLayer\")", "A&B<工艺>"}) {
    const auto root = output(convert(source_for(layer)), layer);
    check_layers(root, layer, layer);
    require(geometry_without_layers(root) == geometry_without_layers(baseline),
            "更换图形层不得改变坐标、尺寸、文字内容或焊盘栈");
  }
  for (const auto& [source, target] : {
      std::pair{"BottomSilkscreenLayer", "Silkscreen_Bottom"},
      std::pair{"TopAssemblyLayer", "Assembly_Top"}, std::pair{"BottomAssemblyLayer", "Assembly_Bottom"},
      std::pair{"DocumentLayer", "DocumentLayer"}, std::pair{"TopLayer", "TopLayer"},
      std::pair{"BoardOutlineLayer", "BoardOutlineLayer"}})
    check_layers(output(convert(source_for(source)), source), target, target);
}

void blocked(const CliResult& result) {
  const bool has_layer_error = std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
    return d.severity == "blocking" && d.code == "UNSUPPORTED_DFOO_LAYER";
  });
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && has_layer_error,
          "无效层必须阻断且不产生半成品");
}

void rejects_invalid_layers() {
  for (const auto* object : {"FootprintLine", "FootprintRegion", "FootprintText", "FootprintAttribute"}) {
    for (const auto* layer : {"", " \t\r\n"}) {
      auto source = source_for("MECHANICAL15");
      set_layer(source, object, layer);
      blocked(convert(source));
    }
    auto missing = source_for("MECHANICAL15");
    set_layer(missing, object, std::nullopt);
    blocked(convert(missing));
  }
  auto pad_layer = source_for("MECHANICAL15");
  set_layer(pad_layer, "LayerPadShape", "MECHANICAL15");
  blocked(convert(pad_layer));
}
}  // namespace

int main() {
  try {
    preserves_custom_layers();
    rejects_invalid_layers();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
