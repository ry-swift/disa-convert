#include "kicad_interop/schematic.hpp"

#include <cstddef>
#include <string>

namespace kicad_interop {
namespace {
// uuid 是 KiCad 原理图对象最可靠的稳定键；缺失 uuid 时使用输入顺序兜底，保证同一次解析输出稳定。
// 这种索引 id 只适合日志和本次结果比对，不能当作跨编辑版本的永久标识。
std::string stable_node_id(std::string_view prefix, const std::optional<std::string>& uuid, std::size_t index) {
  return uuid ? std::string(prefix) + ":" + *uuid : std::string(prefix) + ":" + std::to_string(index);
}
PropertyIR property_to_ir(const SymbolPropertyAst& property, std::string_view owner_id) {
  return {
      .id = std::string(owner_id) + "/property:" + property.key,
      .key = property.key,
      .value = property.value,
      .at = property.at,
      .hidden = property.hidden,
      .effects = property.effects,
  };
}
SchematicSymbolInstanceIR symbol_to_ir(const SchematicSymbolInstanceAst& symbol, std::size_t index) {
  const auto id = stable_node_id("schematic-symbol", symbol.uuid, index);
  SchematicSymbolInstanceIR ir{
      .id = id,
      .lib_id = symbol.lib_id,
      .at = symbol.at,
      .unit = symbol.unit,
      .body_style = symbol.body_style,
      .uuid = symbol.uuid,
  };
  for (const auto& property : symbol.properties) ir.properties.push_back(property_to_ir(property, id));
  for (const auto& pin : symbol.pins) ir.pins.push_back({.number = pin.number, .uuid = pin.uuid});
  if (symbol.instances) {
    SchematicInstancesIR instances;
    for (const auto& project : symbol.instances->projects) {
      SchematicProjectInstanceIR project_ir{.name = project.name};
      for (const auto& path : project.paths) {
        project_ir.paths.push_back({.path = path.path, .reference = path.reference, .unit = path.unit});
      }
      instances.projects.push_back(project_ir);
    }
    ir.instances = instances;
  }
  return ir;
}
SchematicPolylineIR polyline_to_ir(const SchematicWireAst& node, std::string_view prefix, std::size_t index) {
  return {.id = stable_node_id(prefix, node.uuid, index), .points = node.points, .stroke = node.stroke, .uuid = node.uuid};
}
SchematicBusEntryIR bus_entry_to_ir(const SchematicBusEntryAst& entry, std::size_t index) {
  return {.id = stable_node_id("bus-entry", entry.uuid, index), .at = entry.at, .size = entry.size, .stroke = entry.stroke, .uuid = entry.uuid};
}
SchematicJunctionIR junction_to_ir(const SchematicJunctionAst& junction, std::size_t index) {
  return {.id = stable_node_id("junction", junction.uuid, index), .at = junction.at, .diameter = junction.diameter, .color = junction.color, .uuid = junction.uuid};
}
SchematicNoConnectIR no_connect_to_ir(const SchematicNoConnectAst& node, std::size_t index) {
  return {.id = stable_node_id("no-connect", node.uuid, index), .at = node.at, .uuid = node.uuid};
}
SchematicLabelIR label_to_ir(const SchematicLabelAst& label, std::string_view prefix, std::size_t index) {
  const auto id = stable_node_id(prefix, label.uuid, index);
  SchematicLabelIR ir{.id = id, .text = label.text, .at = label.at, .fields_autoplaced = label.fields_autoplaced, .effects = label.effects, .uuid = label.uuid};
  for (const auto& property : label.properties) ir.properties.push_back(property_to_ir(property, id));
  return ir;
}
SchematicGlobalLabelIR global_label_to_ir(const SchematicGlobalLabelAst& label, std::size_t index) {
  SchematicGlobalLabelIR ir;
  static_cast<SchematicLabelIR&>(ir) = label_to_ir(label, "global-label", index);
  ir.shape = label.shape;
  return ir;
}
SchematicHierarchicalLabelIR hierarchical_label_to_ir(const SchematicHierarchicalLabelAst& label, std::size_t index) {
  SchematicHierarchicalLabelIR ir;
  static_cast<SchematicLabelIR&>(ir) = label_to_ir(label, "hierarchical-label", index);
  ir.shape = label.shape;
  return ir;
}
SchematicSheetPathInstanceIR sheet_path_to_ir(const SchematicSheetPathInstanceAst& path, std::string_view prefix,
                                              std::size_t index) {
  return {.id = std::string(prefix) + "/path:" + (path.path.empty() ? std::to_string(index) : path.path),
          .path = path.path,
          .page = path.page};
}
SchematicSheetInstancesIR sheet_instances_to_ir(const SchematicSheetInstancesAst& instances, std::string_view prefix) {
  SchematicSheetInstancesIR ir;
  for (std::size_t index = 0; index < instances.paths.size(); ++index) {
    ir.paths.push_back(sheet_path_to_ir(instances.paths[index], prefix, index));
  }
  for (const auto& project : instances.projects) {
    SchematicSheetProjectInstanceIR project_ir{.name = project.name};
    const auto child_prefix = std::string(prefix) + "/project:" + project.name;
    for (std::size_t index = 0; index < project.paths.size(); ++index) {
      project_ir.paths.push_back(sheet_path_to_ir(project.paths[index], child_prefix, index));
    }
    ir.projects.push_back(project_ir);
  }
  return ir;
}
SchematicSheetIR sheet_to_ir(const SchematicSheetAst& sheet, std::size_t index) {
  const auto id = stable_node_id("sheet", sheet.uuid, index);
  SchematicSheetIR ir{.id = id, .at = sheet.at, .size = sheet.size, .fields_autoplaced = sheet.fields_autoplaced,
                      .stroke = sheet.stroke, .fill = sheet.fill, .uuid = sheet.uuid};
  for (const auto& property : sheet.properties) ir.properties.push_back(property_to_ir(property, id));
  for (std::size_t pin_index = 0; pin_index < sheet.pins.size(); ++pin_index) {
    const auto& pin = sheet.pins[pin_index];
    ir.pins.push_back({.id = stable_node_id(id + "/pin", pin.uuid, pin_index),
                       .name = pin.name,
                       .electrical_type = pin.electrical_type,
                       .at = pin.at,
                       .effects = pin.effects,
                       .uuid = pin.uuid});
  }
  if (sheet.instances) ir.instances = sheet_instances_to_ir(*sheet.instances, id + "/instance");
  return ir;
}
}  // namespace

SchematicIR to_schematic_ir(const KicadSchematicAst& schematic) {
  SymbolLibraryAst library;
  library.root_token = "kicad_symbol_lib";
  library.format_id = "kicad-symbol-lib";
  library.symbols = schematic.lib_symbols.symbols;
  library.unknown_entries = schematic.lib_symbols.unknown_entries;
  library.source = {.span = schematic.lib_symbols.source.span, .source_text = schematic.lib_symbols.source.source_text};

  // lib_symbols 通过 SymbolLibraryIR 转换，保证原理图嵌入符号和独立符号库共享同一套 id、属性和
  // pin 规则，避免 PC 侧看到两种不同符号模型。
  SchematicIR ir{
      .version = schematic.version,
      .generator = schematic.generator,
      .generator_version = schematic.generator_version,
      .uuid = schematic.uuid,
      .paper = schematic.paper,
      .embedded_fonts = schematic.embedded_fonts,
      .lib_symbols = to_symbol_library_ir(library).symbols,
      .sheet_instances = sheet_instances_to_ir(schematic.sheet_instances, "sheet-instance"),
  };
  for (std::size_t index = 0; index < schematic.symbols.size(); ++index) ir.symbols.push_back(symbol_to_ir(schematic.symbols[index], index));
  for (std::size_t index = 0; index < schematic.wires.size(); ++index) ir.wires.push_back(polyline_to_ir(schematic.wires[index], "wire", index));
  for (std::size_t index = 0; index < schematic.buses.size(); ++index) ir.buses.push_back(polyline_to_ir(schematic.buses[index], "bus", index));
  for (std::size_t index = 0; index < schematic.bus_entries.size(); ++index) ir.bus_entries.push_back(bus_entry_to_ir(schematic.bus_entries[index], index));
  for (std::size_t index = 0; index < schematic.junctions.size(); ++index) ir.junctions.push_back(junction_to_ir(schematic.junctions[index], index));
  for (std::size_t index = 0; index < schematic.no_connects.size(); ++index) ir.no_connects.push_back(no_connect_to_ir(schematic.no_connects[index], index));
  for (std::size_t index = 0; index < schematic.labels.size(); ++index) ir.labels.push_back(label_to_ir(schematic.labels[index], "label", index));
  for (std::size_t index = 0; index < schematic.global_labels.size(); ++index) ir.global_labels.push_back(global_label_to_ir(schematic.global_labels[index], index));
  for (std::size_t index = 0; index < schematic.hierarchical_labels.size(); ++index) ir.hierarchical_labels.push_back(hierarchical_label_to_ir(schematic.hierarchical_labels[index], index));
  for (std::size_t index = 0; index < schematic.sheets.size(); ++index) ir.sheets.push_back(sheet_to_ir(schematic.sheets[index], index));
  return ir;
}

}  // namespace kicad_interop
