package com.xpeedic.kicad.toolkit;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;

final class FakeCli {
  private FakeCli() {}

  public static void main(String[] args) throws Exception {
    String mode = args[0];
    String[] cli = Arrays.copyOfRange(args, 1, args.length);
    if (mode.equals("sleep")) {
      Thread.sleep(10_000);
      return;
    }
    if (mode.equals("invalid")) {
      System.out.print("not-json");
      System.exit(1);
    }

    Path argsFile = valueAfter(cli, "--fake-args-file");
    if (argsFile != null) Files.write(argsFile, Arrays.asList(cli), StandardCharsets.UTF_8);
    Path output = valueAfter(cli, "--output");
    if (output != null && mode.startsWith("success")) {
      if (mode.startsWith("success-dir")) {
        Files.createDirectories(output);
        Files.writeString(output.resolve("one.gsym"), "one", StandardCharsets.UTF_8);
        Files.writeString(output.resolve("two.gsym"), "two", StandardCharsets.UTF_8);
        if (mode.equals("success-dir-extra")) {
          Files.writeString(output.resolve("undeclared.txt"), "extra", StandardCharsets.UTF_8);
        }
      } else {
        Files.createDirectories(output.getParent());
        Files.writeString(output, "generated", StandardCharsets.UTF_8);
      }
    }

    int processExit = switch (mode) {
      case "exit1" -> 1;
      case "exit2" -> 2;
      case "exit3" -> 3;
      case "exit-mismatch" -> 2;
      default -> 0;
    };
    int jsonExit = mode.equals("exit-mismatch") ? 1 : processExit;
    boolean ok = mode.equals("ok-mismatch") ? false : jsonExit == 0;
    String schema = mode.equals("schema-mismatch") ? "2.0" : "1.0";
    String outputs = mode.equals("outside") ? "[\"" + json(output.getParent().resolve("outside.gsym")) + "\"]"
        : output == null ? "[]" : mode.startsWith("success-dir")
        ? "[\"" + json(output.resolve("one.gsym")) + "\",\"" + json(output.resolve("two.gsym")) + "\"]"
        : "[\"" + json(output) + "\"]";
    System.err.print("fake-stderr-中文");
    System.out.printf("""
        {"schemaVersion":"%s","command":"fake","ok":%s,"exitCode":%d,
         "formatId":"kicad-symbol-lib","kind":"symbol-library","unknown":"ignored",
         "metrics":{"kind":"symbol-library","sourceBytes":1,"symbolDefinitionCount":1,
          "schematicSymbolInstanceCount":0,"connectionNodeCount":0,"footprintCount":0,
          "footprintPadCount":0,"footprintGraphicCount":0,"diagnosticCount":0,
          "blockingDiagnosticCount":0,"future":true},
         "diagnostics":[],"document":{"name":"中文","decimal":1.25},
         "artifacts":[{"filename":"x.gsym","formatId":"gsch-symbol-lib","kind":"symbol-library","future":1}],
         "outputFiles":%s,"futureTop":true}
        """, schema, ok, jsonExit, outputs);
    System.exit(processExit);
  }

  private static Path valueAfter(String[] args, String name) {
    for (int i = 0; i + 1 < args.length; i++) {
      if (args[i].equals(name)) return Path.of(args[i + 1]);
    }
    return null;
  }

  private static String json(Path path) {
    return path.toAbsolutePath().toString().replace("\\", "\\\\").replace("\"", "\\\"");
  }
}
