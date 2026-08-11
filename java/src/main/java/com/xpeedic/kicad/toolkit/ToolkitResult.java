package com.xpeedic.kicad.toolkit;

import java.nio.file.Path;
import java.util.List;

/** stdout JSON 合同及独立 stderr 的不可变映射。 */
public record ToolkitResult(
    String schemaVersion,
    String command,
    boolean ok,
    int exitCode,
    String formatId,
    String kind,
    Metrics metrics,
    List<Diagnostic> diagnostics,
    Object document,
    List<Artifact> artifacts,
    List<Path> outputFiles,
    String stderr) {

  public ToolkitResult {
    diagnostics = List.copyOf(diagnostics);
    artifacts = List.copyOf(artifacts);
    outputFiles = List.copyOf(outputFiles);
  }

  public record Metrics(
      String kind,
      long sourceBytes,
      long symbolDefinitionCount,
      long schematicSymbolInstanceCount,
      long connectionNodeCount,
      long footprintCount,
      long footprintPadCount,
      long footprintGraphicCount,
      long diagnosticCount,
      long blockingDiagnosticCount) {}

  public record Diagnostic(String severity, String code, String message, String category) {}

  public record Artifact(String filename, String formatId, String kind, String content) {}

  ToolkitResult withOutputFiles(List<Path> files) {
    return new ToolkitResult(schemaVersion, command, ok, exitCode, formatId, kind, metrics,
        diagnostics, document, artifacts, files, stderr);
  }
}
