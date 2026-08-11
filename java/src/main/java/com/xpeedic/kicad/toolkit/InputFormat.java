package com.xpeedic.kicad.toolkit;

/** CLI 对外支持的输入格式。 */
public enum InputFormat {
  AUTO("auto"),
  KICAD_SYMBOL_LIB("kicad-symbol-lib"),
  GSCH_SYMBOL_LIB("gsch-symbol-lib"),
  KICAD_SCHEMATIC("kicad-schematic"),
  DISA_JSON_DSYM("disa-json-dsym"),
  DISA_XML_DSYM("disa-xml-dsym"),
  DISA_JSON_DFOO("disa-json-dfoo"),
  DISA_XML_DFOO("disa-xml-dfoo");

  private final String cliId;

  InputFormat(String cliId) {
    this.cliId = cliId;
  }

  public String cliId() {
    return cliId;
  }
}
