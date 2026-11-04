#include "disa_converter/converter.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"
#include "../src/disa_geometry.hpp"
#include "../src/disa_semantic_properties.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace {
using namespace disa_converter;

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

bool has_code(const CliResult& result, std::string_view code) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
                     [&](const auto& diagnostic) { return diagnostic.code == code; });
}

void input_budget_reaches_xml_parser() {
  std::ifstream file(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/tests/fixtures/standard-symbol.dsym", std::ios::binary);
  require(static_cast<bool>(file), "无法读取符号夹具");
  std::string source{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  source.append(5U * 1024U * 1024U, ' ');
  ConversionRequest request{};
  request.input_name = "large.dsym"; request.input_format = "disa-xml-dsym";
  require(request.max_bytes == 32U * 1024U * 1024U, "默认输入预算必须为32MiB");
  require(run_conversion(request, source).ok, "超过5MiB但处于默认预算内的XML必须能转换");
  request.max_bytes = source.size() - 1;
  const auto rejected = run_conversion(request, source);
  require(!rejected.ok && rejected.artifacts.empty() && has_code(rejected, "DISA_INPUT_TOO_LARGE"),
          "显式输入预算必须在解析之前拒绝超限数据");
  request.max_bytes = source.size();
  require(run_conversion(request, source).ok, "恰好等于显式预算的XML必须可解析");

  request.batch_files = {{"a.dsym", source}, {"b.dsym", source}};
  const auto batch = run_conversion(request, {});
  require(!batch.ok && batch.artifacts.empty() && has_code(batch, "DISA_INPUT_TOO_LARGE"),
          "核心批量入口必须限制源文件总量");
  request.batch_files.clear();
  source.resize(32U * 1024U * 1024U, ' ');
  request.max_bytes = 32U * 1024U * 1024U;
  require(run_conversion(request, source).ok, "默认32MiB边界必须能转换");
  source.push_back(' ');
  require(!run_conversion(request, source).ok, "32MiB加一必须受默认预算约束");
  request.max_bytes = 64U * 1024U * 1024U;
  require(run_conversion(request, source).ok, "显式扩容必须贯通核心与XML解析器");
}

void curve_budget_is_request_local() {
  const std::string source =
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Ellipse2D><ID>e</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>"
      "<AxisX><X>1</X><Y>0</Y></AxisX><RadiusX>1</RadiusX><RadiusY>2</RadiusY></Ellipse2D>"
      "<SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>"
      "<Symbol><ID>s</ID><Name>ellipse</Name><SubPart><Name>1</Name><Shapes>sh</Shapes>"
      "</SubPart></Symbol></root>";
  ConversionRequest request{};
  request.input_name = "ellipse.dsym"; request.input_format = "disa-xml-dsym";
  request.max_curve_segments = 4;
  const auto small = run_conversion(request, source);
  require(!small.ok && small.artifacts.empty() && has_code(small, "RESOURCE_LIMIT_EXCEEDED"),
          "过小曲线预算必须使用资源超限诊断");
  request.max_curve_segments = 256;
  require(run_conversion(request, source).ok, "后续请求增大曲线预算后必须成功");
  request.max_curve_segments = 4;
  require(!run_conversion(request, source).ok, "前一请求不能污染后一请求的预算");
  request.max_curve_segments = 0;
  require(run_conversion(request, source).exit_code == 2, "零曲线预算必须作为参数错误拒绝");
  request.max_curve_segments = kMaxCurveSegments + 1;
  require(run_conversion(request, source).exit_code == 2, "超过硬上限的预算必须拒绝");
}

void semantic_output_is_bounded_before_ast_expansion() {
  const std::string id(65536, 'x');
  std::string fields;
  for (std::size_t i = 0; i < 4096; ++i)
    fields += "<Tolerance><ToleranceType>DistanceTolerance</ToleranceType><IsZero>true</IsZero>"
              "<LimitsValue>1e-8</LimitsValue></Tolerance>";
  for (const auto& kind : {std::string("Symbol"), std::string("Footprint")}) {
    const std::string source =
        "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\"><" + kind +
        "><ID>" + id + "</ID><Name>bounded</Name>" + fields + "</" + kind + "></root>";
    ConversionRequest request{};
    request.input_name = kind == "Symbol" ? "large.dsym" : "large.dfoo";
    request.input_format = kind == "Symbol" ? "disa-xml-dsym" : "disa-xml-dfoo";
    const auto result = run_conversion(request, source);
    require(!result.ok && result.artifacts.empty() && has_code(result, "RESOURCE_LIMIT_EXCEEDED"),
            "长ID与重复容差须在分配巨量目标属性前拒绝");
  }
  const std::string circle =
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Circle2D><ID>c</ID><Radius>3000</Radius></Circle2D><FootprintLine><ID>" + id +
      "</ID><Shape>c</Shape><Layer>TopSilkscreenLayer</Layer></FootprintLine>"
      "<Footprint><ID>f</ID><Name>bounded</Name><Shapes>" + id + "</Shapes></Footprint></root>";
  ConversionRequest request{};
  request.input_name = "identity.dfoo"; request.input_format = "disa-xml-dfoo";
  const auto result = run_conversion(request, circle);
  require(!result.ok && result.artifacts.empty() && has_code(result, "RESOURCE_LIMIT_EXCEEDED"),
          "分段重复持有长源ID也必须在分配前限制，不能只限制最后编码长度");
  auto shared = circle;
  auto at = shared.find("3000"); shared.replace(at, 4, "1");
  const std::string root = "<Footprint><ID>g</ID><Name>shared</Name><Shapes>" + id + "</Shapes></Footprint>";
  for (int i = 0; i < 32; ++i) {
    auto another = root;
    another.replace(another.find("<ID>g</ID>"), 10, "<ID>g" + std::to_string(i) + "</ID>");
    shared.insert(shared.find("</root>"), another);
  }
  request.input_name = "shared.dfoo";
  const auto multi = run_conversion(request, shared);
  require(!multi.ok && multi.artifacts.empty() && has_code(multi, "RESOURCE_LIMIT_EXCEEDED"),
          "多根共享曲线必须累计身份复制预算，不能逐封装重置");
}

void whitespace_identifiers_keep_each_reference_and_semantics() {
  const std::string source =
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Circle2D><ID> c1 </ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<Circle2D><ID> c2 </ID><CenterPoint><X>4</X><Y>0</Y></CenterPoint><Radius>2</Radius></Circle2D>"
      "<SymbolShape><ID> sh1 </ID><Shape> c1 </Shape><Depth>1</Depth></SymbolShape>"
      "<SymbolShape><ID> sh2 </ID><Shape> c2 </Shape><Depth>2</Depth></SymbolShape>"
      "<Symbol><ID> s </ID><Name>whitespace</Name><SubPart><Name>1</Name>"
      "<Shapes> sh1 </Shapes><Shapes> sh2 </Shapes></SubPart></Symbol></root>";
  ConversionRequest request{};
  request.input_name = "whitespace.dsym"; request.input_format = "disa-xml-dsym";
  const auto result = run_conversion(request, source);
  require(result.ok && result.artifacts.size() == 1,
          "xs:ID及IDREF的外围空白应归一化且不能把重复引用读成首项");
  const auto& output = result.artifacts.front().content;
  const auto first_circle = output.find("(circle");
  require(first_circle != std::string::npos && output.find("(circle", first_circle + 1) != std::string::npos,
          "两个不同的重复引用必须各自投影为真实圆图元");
  const auto parsed = parse_s_expr_document(output);
  const auto& symbol = parsed.expressions.front().items.at(3);
  const auto property = [&](std::string_view key, std::string_view value) {
    return std::any_of(symbol.items.begin(), symbol.items.end(), [&](const auto& node) {
      return node.is_list() && node.items.size() >= 3 && node.items[0].value == "property" &&
          node.items[1].value == key && node.items[2].value == value;
    });
  };
  require(property("DISA.Semantics/SymbolShape/sh1/Depth", "1") &&
          property("DISA.Semantics/SymbolShape/sh2/Depth", "2") &&
          std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& diagnostic) {
            return diagnostic.code == "GSYM_METADATA_PRESERVED" &&
                diagnostic.message.find("对象 s:") != std::string::npos &&
                diagnostic.message.find("Depth=2") != std::string::npos;
          }) == 1,
          "Depth须逐对象保留且按归一后的源根汇总一次");
}

void native_output_budget_without_metadata() {
  const auto root = parse_s_expr_document("(symbol \"budget\" (property \"Value\" \"a\\\"\\\\b\"))").expressions.front();
  std::size_t remaining = 4096;
  detail::consume_native_output_budget(root, remaining);
  const auto cost = 4096 - remaining;
  remaining = 2 * cost - 1;
  detail::consume_native_output_budget(root, remaining);
  bool rejected = false;
  try { detail::consume_native_output_budget(root, remaining); }
  catch (const detail::GeometryResourceLimit&) { rejected = true; }
  require(rejected, "原生输出预算须跨符号累计");

  auto target = root;
  SemanticProperties metadata;
  metadata.root_type = "Symbol"; metadata.root_id = "source";
  SemanticObject object;
  object.source_type = "Symbol"; object.source_id = "source"; object.depth = 1;
  metadata.objects.push_back(std::move(object));
  rejected = false;
  try { detail::append_semantic_properties(target, metadata, {}, cost + 127); }
  catch (const detail::GeometryResourceLimit&) { rejected = true; }
  require(rejected && target.items.size() == root.items.size(),
          "源信息必须使用跨根剩余预算，并在扩展AST前完整预检");

  SymbolLibraryIR library;
  library.symbols.emplace_back();
  library.symbols.back().name = "bounded";
  PropertyIR property{};
  property.key = "payload"; property.value = std::string(64U * 1024U * 1024U, '\x01');
  library.symbols.back().properties.push_back(std::move(property));
  rejected = false;
  try { (void)serialize_gsym(library); }
  catch (const detail::GeometryResourceLimit&) { rejected = true; }
  require(rejected, "无语义元数据的GSYM仍须在编码转义后的256MiB预算处拒绝");
}
}  // namespace

int main() {
  try {
    input_budget_reaches_xml_parser(); curve_budget_is_request_local();
    semantic_output_is_bounded_before_ast_expansion();
    whitespace_identifiers_keep_each_reference_and_semantics();
    native_output_budget_without_metadata();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
