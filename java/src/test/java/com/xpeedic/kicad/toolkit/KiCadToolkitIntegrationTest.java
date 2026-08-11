package com.xpeedic.kicad.toolkit;

import static org.junit.jupiter.api.Assertions.*;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledIfSystemProperty;
import org.junit.jupiter.api.io.TempDir;

@EnabledIfSystemProperty(named = "toolkit.exe", matches = ".+")
class KiCadToolkitIntegrationTest {
  @TempDir Path temp;
  private KiCadToolkitClient client;
  private Path root;

  @BeforeEach void setUp() {
    Path executable = Path.of(System.getProperty("toolkit.exe")).toAbsolutePath().normalize();
    root = Path.of(System.getProperty("toolkit.fixtures", "..")).toAbsolutePath().normalize();
    client = new KiCadToolkitClient(ToolkitConfig.defaults(executable));
  }

  @Test void versionInspectAndValidateRealCli() throws Exception {
    ToolkitResult version = client.version();
    assertTrue(version.ok());
    assertEquals("version", version.command());

    ToolkitResult inspect = client.inspect(root.resolve("tlp250.kicad_sym"), InputFormat.AUTO);
    assertTrue(inspect.ok());
    assertEquals("kicad-symbol-lib", inspect.formatId());

    ToolkitResult validate = client.validate(root.resolve("tlp250.kicad_sym"), InputFormat.KICAD_SYMBOL_LIB);
    assertTrue(validate.ok());
  }

  @Test void convertsDsymAndDfooThroughRealCli() throws Exception {
    Path gsym = temp.resolve("中文 输出/video.gsym");
    ToolkitResult symbol = client.convertToFile(root.resolve("video_schlib_VCC.xml.dsym"),
        InputFormat.DISA_XML_DSYM, OutputFormat.GSCH_SYMBOL_LIB, gsym);
    assertTrue(symbol.ok());
    assertTrue(Files.size(gsym) > 0);

    Path gftp = temp.resolve("BUSPCI.gftp");
    ToolkitResult footprint = client.convertToFile(root.resolve("BUSPCI.xml.dfoo"),
        InputFormat.DISA_XML_DFOO, OutputFormat.GFTP_FOOTPRINT, gftp);
    assertTrue(footprint.ok());
    assertTrue(Files.readString(gftp).contains("(footprint"));
  }

  @Test void mapsRealCliExitCodesOneTwoAndThree() throws Exception {
    ToolkitResult unsupported = client.convertToFile(root.resolve("MY-STM32/MY-STM32.kicad_sch"),
        InputFormat.KICAD_SCHEMATIC, OutputFormat.SYMBOL_IR_JSON, temp.resolve("unsupported.json"));
    assertEquals(1, unsupported.exitCode());

    ToolkitResult mismatch = client.inspect(root.resolve("video_schlib_VCC.xml.dsym"), InputFormat.DISA_JSON_DSYM);
    assertEquals(2, mismatch.exitCode());

    ToolkitResult missing = client.inspect(temp.resolve("不存在 文件.kicad_sym"), InputFormat.AUTO);
    assertEquals(3, missing.exitCode());
  }

  @Test void convertsMultipleOutputsAsOneDirectory() throws Exception {
    Path output = temp.resolve("multi output");
    ToolkitResult result = client.convertToDirectory(root.resolve("tlp250.kicad_sym"), InputFormat.AUTO,
        List.of(OutputFormat.GSCH_SYMBOL_LIB, OutputFormat.SYMBOL_IR_JSON), output);
    assertTrue(result.ok());
    assertEquals(2, result.outputFiles().size());
    assertTrue(result.outputFiles().stream().allMatch(Files::isRegularFile));
  }
}
