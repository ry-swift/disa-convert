#include "disa_converter/footprint.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
std::string layer(const std::string& role, const std::string& reference,
                  const std::string& name = "TopLayer") {
  return "<LayerPadShape><Layer>" + name + "</Layer><" + role + ">" + reference +
      "</" + role + "></LayerPadShape>";
}
std::string document(const std::string& layers) {
  std::string objects;
  for (const auto* identity : {"r", "t", "a", "other"}) {
    objects += "<Circle2D><ID>c_" + std::string(identity) + "</ID><CenterPoint><X>0</X><Y>0</Y>"
        "</CenterPoint><Radius>1</Radius></Circle2D><PadShape><ID>" + identity + "</ID><Shape>c_" +
        identity + "</Shape></PadShape>";
  }
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + objects +
      "<PadStack><ID>s</ID><Name>stack</Name><PadStackType>SMDPad</PadStackType>" + layers +
      "</PadStack><Pad><ID>p</ID><PadStack>s</PadStack><PadNumber>1</PadNumber>"
      "<Location><X>3</X><Y>4</Y></Location></Pad>"
      "<Footprint><ID>f</ID><Name>merge</Name><Pad>p</Pad></Footprint></root>";
}
DisaFootprintPackage converted(const std::string& declarations) {
  auto package = parse_disa_footprint_package_xml(document(declarations));
  std::string errors;
  for (const auto& diagnostic : package.diagnostics)
    if (diagnostic.severity == "blocking") errors += diagnostic.code + ": " + diagnostic.message + '\n';
  if (!errors.empty()) throw std::runtime_error(errors);
  require(package.ir.footprints.size() == 1 && package.ir.footprints.front().pad_stacks.size() == 1,
          "合并后的焊盘栈必须唯一存在");
  return package;
}
const FootprintPadStackLayerIR& find_layer(const DisaFootprintPackage& package, const std::string& name) {
  const auto& layers = package.ir.footprints.front().pad_stacks.front().layer_shapes;
  const auto found = std::find_if(layers.begin(), layers.end(), [&](const auto& shape) { return shape.layer == name; });
  require(found != layers.end(), "缺少目标制造层");
  return *found;
}
void require_roles(const FootprintPadStackLayerIR& shape) {
  require(shape.regular_present && shape.regular_source_id == "r", "常规焊盘来源必须保留");
  require(shape.thermal_pad && shape.thermal_pad->source_id == "t", "热焊盘来源必须保留");
  require(shape.anti_pad && shape.anti_pad->source_id == "a", "隔离焊盘来源必须保留");
}
void complementary_roles_and_repeated_references() {
  const auto regular = layer("RegularPad", "r");
  const auto thermal = layer("ThermalPad", "t");
  const auto anti = layer("AntiPad", "a");
  for (const auto& declarations : {regular + thermal + anti, anti + thermal + regular,
                                  regular + thermal + anti + regular + thermal + anti}) {
    const auto package = converted(declarations);
    require(package.ir.footprints.front().pad_stacks.front().layer_shapes.size() == 1,
            "同一层的互补角色和相同引用必须只产生一个层");
    require_roles(find_layer(package, "F.Cu"));
    require(export_gftp(package.ir).ok, "互补角色合并后必须能导出");
  }
  const auto negatives = converted(regular + layer("ThermalPad", "t", "InnerLayer") +
                                   layer("AntiPad", "a", "InnerLayer"));
  const auto& inner = find_layer(negatives, "*.Cu");
  require(!inner.regular_present && inner.regular_source_id.empty() && inner.thermal_pad && inner.anti_pad,
          "纯负片内层不得伪造常规铜形状");
}
void conflicting_roles_are_rejected() {
  for (const auto* role : {"RegularPad", "ThermalPad", "AntiPad"}) {
    const std::string reference = std::string(role) == "RegularPad" ? "r" : std::string(role) == "ThermalPad" ? "t" : "a";
    for (const bool reverse : {false, true}) {
      const auto first = layer(role, reverse ? "other" : reference);
      const auto second = layer(role, reverse ? reference : "other");
      const auto regular = std::string(role) == "RegularPad" ? "" : layer("RegularPad", "r");
      const auto package = parse_disa_footprint_package_xml(document(regular + first + second));
      require(has_blocking_footprint_diagnostic(package) && package.ir.footprints.empty(),
              "不同引用即使几何相同，也不得覆盖或丢弃后成功");
      require(std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [&](const auto& diagnostic) {
        return diagnostic.severity == "blocking" && diagnostic.code == "TARGET_SEMANTICS_UNCONFIRMED" &&
            diagnostic.path.find("$.PadStack.s.LayerPadShape[") == 0 &&
            diagnostic.path.find(role) != std::string::npos && diagnostic.message.find("other") != std::string::npos &&
            diagnostic.message.find(reference) != std::string::npos;
      }), "冲突诊断必须定位源栈、声明序号、角色及两个引用");
    }
  }
}
void multiple_layer_keeps_existing_conflict_boundary() {
  const auto all = layer("RegularPad", "r", "MultipleLayer") + layer("ThermalPad", "t", "MultipleLayer") +
      layer("AntiPad", "a", "MultipleLayer");
  const auto package = converted(all);
  require(package.ir.footprints.front().pad_stacks.front().layer_shapes.size() == 3,
          "全层互补角色合并后仍须展开三层");
  for (const auto* name : {"F.Cu", "*.Cu", "B.Cu"}) require_roles(find_layer(package, name));
  for (const auto& declarations : {all + layer("RegularPad", "r"), layer("AntiPad", "a") + all}) {
    const auto conflicting = parse_disa_footprint_package_xml(document(declarations));
    require(has_blocking_footprint_diagnostic(conflicting) && conflicting.ir.footprints.empty(),
            "全层展开与显式层冲突不得隐式采用优先级");
  }
}
}  // namespace

int main() {
  try { complementary_roles_and_repeated_references(); conflicting_roles_are_rejected();
        multiple_layer_keeps_existing_conflict_boundary(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  std::cout << "同层焊盘角色合并测试通过\n";
  return 0;
}
