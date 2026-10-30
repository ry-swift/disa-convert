#include "disa_converter/footprint.hpp"
#include "disa_converter/string_utils.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace disa_converter;
namespace {
void require(bool value, const std::string& message) {
  if (!value) throw std::runtime_error(message);
}
const SExprNode& child(const SExprNode& node, std::string_view name) {
  for (const auto& item : node.items)
    if (item.is_list() && !item.items.empty() && item.items.front().value == name) return item;
  throw std::runtime_error("缺少原生节点: " + std::string(name));
}
std::string rectangle(const std::string& id, double x, double y, double width, double height) {
  return "<Rectangle><ID>" + id + "</ID><Position><X>" + std::to_string(x) + "</X><Y>" +
      std::to_string(y) + "</Y></Position><Width>" + std::to_string(width) + "</Width><Height>" +
      std::to_string(height) + "</Height></Rectangle>";
}
std::string source(bool hole = false, std::string controls = "<KeepRatio>false</KeepRatio><Mirror>false</Mirror>",
                   std::string image_sources = "<Source>face</Source>", double board_x = 2) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" +
      rectangle("outer", 2, 3, 4, 2) + rectangle("board", board_x, 3, 4, 2) +
      (hole ? rectangle("hole", 3, 2.5, 1, 1) : "") +
      "<Polygon2D><ID>face</ID><Outline>outer</Outline>" +
      (hole ? "<Hole>hole</Hole>" : "") + "</Polygon2D>" +
      "<FootprintImage><ID>image</ID><Layer>TopSilkscreenLayer</Layer><Depth>7</Depth>" +
      "<Board>board</Board>" + controls + image_sources + "</FootprintImage>" +
      "<Footprint><ID>fp</ID><Name>image</Name><Shapes>image</Shapes></Footprint></root>";
}
void static_image_keeps_its_global_geometry() {
  const auto package = parse_disa_footprint_package_xml(source());
  require(!has_blocking_footprint_diagnostic(package), "静态等框图片应能解析");
  const auto& pieces = package.ir.footprints.front().keepouts;
  require(pieces.size() == 1 && pieces.front().source_type == "FootprintImage" && pieces.front().id == "image",
          "图片分片必须保持原图像身份");
  require(pieces.front().outline.front().x == 2 && pieces.front().outline.front().y == 3,
          "全局Source不得按Board重复缩放或平移");
  const auto result = export_gftp(package.ir);
  require(result.ok, "静态图片应输出原生实心面");
  const auto tree = parse_s_expr_document(result.content).expressions.front();
  require(child(child(tree, "zone"), "fill").items.at(1).value == "yes", "图片不得输出空心边界");
  require(result.content.find("/FootprintImage/image/Target") != std::string::npos &&
          result.content.find("/FootprintImage/image/Depth") != std::string::npos,
          "深度必须绑定到真实图片分片，不得丢失对象归属");
}
void holes_are_real_native_faces() {
  const auto package = parse_disa_footprint_package_xml(source(true));
  require(!has_blocking_footprint_diagnostic(package), "带洞图片应可分解");
  const auto& pieces = package.ir.footprints.front().keepouts;
  require(pieces.size() > 1, "图片内洞不能填实为单个外轮廓");
  for (const auto& piece : pieces)
    require(piece.source_type == "FootprintImage" && piece.id == "image", "各分片必须绑定同一图片");
  require(export_gftp(package.ir).ok, "带洞图片分解后应可原生导出");
}
void image_metadata_without_depth_still_binds_to_geometry() {
  auto xml = source();
  const std::string depth = "<Depth>7</Depth>";
  xml.erase(xml.find(depth), depth.size());
  const auto package = parse_disa_footprint_package_xml(xml);
  require(!has_blocking_footprint_diagnostic(package), "图片Depth缺省不得丢失其它属性");
  const auto output = export_gftp(package.ir);
  require(output.ok, "缺省Depth的静态图片应能导出");
  const auto tree = parse_s_expr_document(output.content).expressions.front();
  unsigned matched = 0;
  for (const auto& item : tree.items) {
    if (!item.is_list() || item.items.size() < 3 || item.items.front().value != "property") continue;
    const auto& key = item.items[1].value;
    const auto& value = item.items[2].value;
    if (ends_with(key, "/FootprintImage/image/Target")) {
      require(starts_with(value, "$/"), "图片Target必须绑定实际片而非占位");
      ++matched;
    } else if (ends_with(key, "/FootprintImage/image/Layer")) {
      require(value == "TopSilkscreenLayer", "图片源层不得丢失");
      ++matched;
    } else if (ends_with(key, "/FootprintImage/image/Mirror") ||
               ends_with(key, "/FootprintImage/image/KeepRatio")) {
      require(value == "false", "图片控制属性须保留原值");
      ++matched;
    }
  }
  require(matched == 4, "未声明Depth的图片仍须有完整归属和控制属性");
}
void source_identifiers_follow_the_existing_xml_normalization() {
  auto xml = source();
  const auto board = xml.find("<Board>board</Board>");
  xml.replace(board, std::string("<Board>board</Board>").size(), "<Board> \n<![CDATA[board]]>\t </Board>");
  const auto face = xml.find("<Source>face</Source>");
  xml.replace(face, std::string("<Source>face</Source>").size(), "<Source> \n<![CDATA[face]]>\t </Source>");
  const auto package = parse_disa_footprint_package_xml(xml);
  require(!has_blocking_footprint_diagnostic(package) && export_gftp(package.ir).ok,
          "图片IDREF须沿用标准XML标识归一规则");
}
void unsupported_controls_and_geometry_stay_blocked() {
  const auto rejected = [](const std::string& xml, const std::string& label) {
    require(has_blocking_footprint_diagnostic(parse_disa_footprint_package_xml(xml)), label);
  };
  rejected(source(false, "<KeepRatio>false</KeepRatio><Mirror>true</Mirror>"), "镜像规则缺证不能忽略标记");
  rejected(source(false, "<KeepRatio>true</KeepRatio><Mirror>false</Mirror>"), "比例锁缺证不能忽略标记");
  rejected(source(false, "<Mirror>false</Mirror>"), "缺少比例声明不能擅自补默认值");
  rejected(source(false, "<KeepRatio>false</KeepRatio><Mirror>false</Mirror>", ""), "Source至少一项");
  require(!has_blocking_footprint_diagnostic(parse_disa_footprint_package_xml(source(false,
      "<KeepRatio>false</KeepRatio><Mirror>false</Mirror>", "<Source>face</Source><Source>face</Source>"))),
      "重复Source应按真实面并集合并");
  rejected(source(false, "<KeepRatio>false</KeepRatio><Mirror>false</Mirror>", "<Source>face</Source>", 4),
           "Source与Board不等框不能猜变换");
  auto rotated = source();
  const auto board = rotated.find("<ID>board</ID>");
  rotated.insert(rotated.find("</Rectangle>", board), "<Rotation>0.2</Rotation>");
  rejected(rotated, "Board旋转缺证不得忽略");
  auto outside_hole = source(true);
  const auto hole = outside_hole.find("<ID>hole</ID>");
  const auto x = outside_hole.find("<X>", hole);
  outside_hole.replace(x, outside_hole.find("</X>", x) + 4 - x, "<X>20</X>");
  rejected(outside_hole, "源图片外部岛不能冒充内洞");
  auto donut = source(false, "<KeepRatio>false</KeepRatio><Mirror>false</Mirror>", "<Source>donut</Source>");
  donut.insert(donut.find("</root>"), "<Donut><ID>donut</ID><InnerRadius>1</InnerRadius><OuterRadius>2</OuterRadius></Donut>");
  const auto package = parse_disa_footprint_package_xml(donut);
  require(has_blocking_footprint_diagnostic(package) &&
      std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [](const auto& diagnostic) {
        return diagnostic.code == "TARGET_SEMANTICS_UNCONFIRMED";
      }) && std::none_of(package.diagnostics.begin(), package.diagnostics.end(), [](const auto& diagnostic) {
        return diagnostic.code == "INVALID_DISA_REFERENCE_TYPE";
      }), "Donut图片与画框不等框须阻断变换，不能误报源引用类型错误");
}
}  // namespace

int main() {
  try {
    static_image_keeps_its_global_geometry();
    holes_are_real_native_faces();
    image_metadata_without_depth_still_binds_to_geometry();
    source_identifiers_follow_the_existing_xml_normalization();
    unsupported_controls_and_geometry_stay_blocked();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
