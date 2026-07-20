#pragma once

#include "kicad_interop/symbol.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop {

// Footprint 路线独立于 symbol/schematic：封装具有真实物理几何、焊盘层和制造层语义，不能由
// 原理图符号强行推导。IR 覆盖当前 DFOO footprint 可表达子集；未覆盖的已引用对象必须通过诊断阻断。
struct FootprintDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string path;
};

struct FootprintTextIR {
  std::string id;
  std::optional<std::string> source_stamp;
  std::string kind;
  std::string value;
  std::string layer;
  KicadAt at;
  double font_size = 1.0;
  bool hidden = false;
};

struct FootprintAttributeIR {
  std::string id;
  std::string key;
  std::string value;
  std::string layer;
  FootprintTextIR text;
  bool value_visible = true;
};

struct FootprintPropertyIR {
  std::string key;
  std::string value;
};

struct FootprintPadStackLayerIR {
  std::string layer;
  KicadPoint size;
  KicadPoint offset;
  std::string shape = "rect";
};

struct FootprintPadStackIR {
  std::string id;
  std::string name;
  std::string type;
  KicadPoint size;
  std::string shape = "rect";
  std::optional<double> drill_diameter;
  bool drill_plated = true;
  std::vector<std::string> layers;
  std::vector<FootprintPadStackLayerIR> layer_shapes;
};

struct FootprintPadIR {
  std::string id;
  std::optional<std::string> source_stamp;
  std::string number;
  std::string pad_stack;
  std::string type = "smd";
  KicadAt at;
  KicadPoint size;
  std::string shape = "rect";
  std::optional<double> drill_diameter;
  std::vector<std::string> layers;
};

struct FootprintLineIR {
  std::string id;
  std::optional<std::string> source_stamp;
  KicadPoint start;
  KicadPoint end;
  std::string layer;
  double width = 0.0;
};

struct FootprintIR {
  std::string id;
  std::string name;
  std::string value;
  std::string reference;
  std::vector<FootprintPadStackIR> pad_stacks;
  std::vector<FootprintPadIR> pads;
  std::vector<FootprintLineIR> lines;
  std::vector<FootprintAttributeIR> attributes;
  std::vector<FootprintPropertyIR> properties;
};

struct FootprintPackageIR {
  std::vector<FootprintIR> footprints;
};

struct KicadFootprintAst {
  std::string root_token;
  std::string format_id = "kicad-footprint";
  std::optional<double> version;
  std::optional<std::string> generator;
  std::optional<LosslessSemanticSource> lossless_source;
  std::string source_text;
  SExprNode source_node;
  FootprintPackageIR ir;
};

struct DisaLayerPadShapeRecord {
  std::string layer;
  std::string regular_pad;
};

struct DisaDrillRecord {
  std::string hole_shape;
  bool plated = true;
};

struct DisaPadStackRecord {
  std::string id;
  std::string name;
  std::string pad_stack_type;
  std::vector<DisaLayerPadShapeRecord> layer_pad_shapes;
  std::optional<DisaDrillRecord> drill;
};

struct DisaPadShapeRecord {
  std::string id;
  std::vector<std::string> shapes;
};

struct DisaRectangleRecord {
  std::string id;
  KicadPoint position;
  double width = 0.0;
  double height = 0.0;
  double rotation = 0.0;
};

struct DisaCircleRecord {
  std::string id;
  KicadPoint center;
  double radius = 0.0;
};

struct DisaArcRecord {
  std::string id;
  KicadPoint center;
  double radius = 0.0;
  double start_angle = 0.0;
  double end_angle = 0.0;
};

struct DisaLineSegmentRecord {
  std::string id;
  KicadPoint start;
  KicadPoint end;
};

struct DisaPolycurveRecord {
  std::string id;
  std::vector<std::string> curves;
};

struct DisaPolygonRecord {
  std::string id;
  std::string outline;
  std::vector<std::string> holes;
};

struct DisaFootprintRegionRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string layer;
  std::string region_type;
  std::string shape;
};

struct DisaTextRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string text;
  KicadAt at;
  double font_size = 1.0;
};

struct DisaFootprintAttributeRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string key;
  std::string value;
  std::string layer;
  std::string text;
  bool value_visible = true;
};

struct DisaFootprintLineRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string layer;
  std::string shape;
  double width = 0.0;
};

struct DisaPadRecord {
  std::string id;
  std::optional<std::string> uuid;
  KicadPoint location;
  std::string number;
  std::string pad_stack;
  double rotation = 0.0;
};

struct DisaFootprintRecord {
  std::string id;
  std::string name;
  std::vector<std::string> pads;
  std::vector<std::string> shapes;
};

struct DisaFootprintRecordSet {
  std::vector<DisaFootprintRecord> footprints;
  std::vector<DisaPadRecord> pads;
  std::vector<DisaPadStackRecord> pad_stacks;
  std::vector<DisaPadShapeRecord> pad_shapes;
  std::vector<DisaRectangleRecord> rectangles;
  std::vector<DisaCircleRecord> circles;
  std::vector<DisaArcRecord> arcs;
  std::vector<DisaLineSegmentRecord> line_segments;
  std::vector<DisaPolycurveRecord> polycurves;
  std::vector<DisaPolygonRecord> polygons;
  std::vector<DisaFootprintRegionRecord> regions;
  std::vector<DisaTextRecord> texts;
  std::vector<DisaFootprintAttributeRecord> attributes;
  std::vector<DisaFootprintLineRecord> lines;
};

struct DisaFootprintPackage {
  std::string format_id;
  std::optional<LosslessSemanticSource> lossless_source;
  FootprintPackageIR ir;
  std::vector<FootprintDiagnostic> diagnostics;
};

struct FootprintExportOptions {
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  int space = 2;
  bool trailing_newline = true;
  std::optional<LosslessSemanticSource> lossless_source;
};

struct FootprintExportArtifact {
  std::string filename;
  std::string format_id;
  std::string kind;
  std::string content;
};

struct FootprintExportResult {
  bool ok = false;
  std::vector<FootprintExportArtifact> artifacts;
  std::vector<FootprintDiagnostic> diagnostics;
};

struct FootprintSemanticChange {
  std::string path;
  std::string before;
  std::string after;
};

KicadFootprintAst parse_kicad_footprint(const SExprDocument& document);
DisaFootprintPackage parse_disa_footprint_package_json(std::string_view source);
DisaFootprintPackage parse_disa_footprint_package_xml(std::string_view source);
FootprintPackageIR footprint_package_from_disa_records(const DisaFootprintRecordSet& records,
                                                       std::vector<FootprintDiagnostic>& diagnostics);
std::string serialize_footprint_ir_json(const FootprintPackageIR& package, int space = 2,
                                        bool trailing_newline = true);
std::string serialize_kicad_footprint(const KicadFootprintAst& ast, const FootprintPackageIR& package,
                                      bool trailing_newline = true);
std::string serialize_kicad_footprint_from_ir(const FootprintPackageIR& package, bool trailing_newline = true);
std::string serialize_gftp_footprint_from_ir(const FootprintPackageIR& package, bool trailing_newline = true,
                                             const std::optional<LosslessSemanticSource>& lossless_source =
                                                 std::nullopt);
std::string serialize_disa_footprint_package_json(const FootprintPackageIR& package, int space = 2,
                                                  bool trailing_newline = true,
                                                  const std::optional<LosslessSemanticSource>& lossless_source =
                                                      std::nullopt);
std::string serialize_disa_footprint_package_xml(const FootprintPackageIR& package, bool trailing_newline = true,
                                                 const std::optional<LosslessSemanticSource>& lossless_source =
                                                     std::nullopt);
FootprintExportResult export_footprint_artifacts(const KicadFootprintAst& ast, const FootprintPackageIR& package,
                                                 const FootprintExportOptions& options);
bool has_blocking_footprint_diagnostic(const DisaFootprintPackage& package);
LosslessSemanticSource make_footprint_lossless_source(std::string_view format_id, std::string_view source);
std::optional<FootprintPackageIR> footprint_ir_from_lossless_source(const LosslessSemanticSource& source);
std::vector<FootprintSemanticChange> diff_footprint_semantics(const FootprintPackageIR& before,
                                                              const FootprintPackageIR& after);

}  // namespace kicad_interop
