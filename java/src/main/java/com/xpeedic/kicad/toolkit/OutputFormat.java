package com.xpeedic.kicad.toolkit;

/** CLI 对外支持的输出格式。 */
public enum OutputFormat {
  AUTO("auto"),
  KICAD_SYMBOL_LIB("kicad-symbol-lib"),
  GSCH_SYMBOL_LIB("gsch-symbol-lib"),
  KICAD_SCHEMATIC("kicad-schematic"),
  SYMBOL_IR_JSON("symbol-ir-json"),
  SCHEMATIC_IR_JSON("schematic-ir-json"),
  DISA_JSON_DSYM("disa-json-dsym"),
  DISA_XML_DSYM("disa-xml-dsym"),
  GFTP_FOOTPRINT("gftp-footprint");

  private final String cliId;

  OutputFormat(String cliId) {
    this.cliId = cliId;
  }

  public String cliId() {
    return cliId;
  }
}
