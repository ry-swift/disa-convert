package com.xpeedic.kicad.toolkit;

import static org.junit.jupiter.api.Assertions.*;

import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicReference;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

class KiCadToolkitClientTest {
  @TempDir Path temp;

  @Test void publicFormatsAndDefaultsAreStable() {
    assertEquals(List.of("auto", "kicad-symbol-lib", "gsch-symbol-lib", "kicad-schematic",
        "disa-json-dsym", "disa-xml-dsym", "disa-json-dfoo", "disa-xml-dfoo"),
        java.util.Arrays.stream(InputFormat.values()).map(InputFormat::cliId).toList());
    assertEquals(List.of("auto", "kicad-symbol-lib", "gsch-symbol-lib", "kicad-schematic",
        "symbol-ir-json", "schematic-ir-json", "disa-json-dsym", "disa-xml-dsym", "gftp-footprint"),
        java.util.Arrays.stream(OutputFormat.values()).map(OutputFormat::cliId).toList());
    ToolkitConfig config = ToolkitConfig.defaults(Path.of("tool.exe"));
    assertEquals(Duration.ofSeconds(30), config.timeout());
    assertEquals(10L * 1024 * 1024, config.maxBytes());
  }

  @Test void mapsUnknownFieldsAndKeepsStderr() throws Exception {
    ToolkitResult result = client("success").version();
    assertTrue(result.ok());
    assertEquals("fake-stderr-中文", result.stderr());
    assertEquals("中文", ((java.util.Map<?, ?>) result.document()).get("name"));
    assertEquals(1.25, ((Number) ((java.util.Map<?, ?>) result.document()).get("decimal")).doubleValue());
  }

  @Test void returnsBusinessExitCodes() throws Exception {
    for (int exit = 1; exit <= 3; exit++) {
      ToolkitResult result = client("exit" + exit).inspect(temp.resolve("不存在.kicad_sym"), InputFormat.AUTO);
      assertEquals(exit, result.exitCode());
      assertFalse(result.ok());
    }
  }

  @Test void rejectsInvalidAndInconsistentContracts() {
    assertKind(ToolkitException.Kind.PROTOCOL, () -> client("invalid").version());
    assertKind(ToolkitException.Kind.PROTOCOL, () -> client("schema-mismatch").version());
    assertKind(ToolkitException.Kind.PROTOCOL, () -> client("exit-mismatch").version());
    assertKind(ToolkitException.Kind.PROTOCOL, () -> client("ok-mismatch").version());
  }

  @Test void timeoutTerminatesProcess() {
    assertKind(ToolkitException.Kind.TIMEOUT,
        () -> client("sleep", Duration.ofMillis(100)).validate(temp.resolve("a.kicad_sym"), InputFormat.AUTO));
    Path target = temp.resolve("timeout.gsym");
    assertDoesNotThrow(() -> Files.writeString(target, "old"));
    assertKind(ToolkitException.Kind.TIMEOUT, () -> client("sleep", Duration.ofMillis(100)).convertToFile(
        temp.resolve("a.kicad_sym"), InputFormat.AUTO, OutputFormat.AUTO, target));
    assertDoesNotThrow(() -> assertEquals("old", Files.readString(target)));
  }

  @Test void interruptionTerminatesProcessAndRestoresFlag() throws Exception {
    AtomicReference<ToolkitException> failure = new AtomicReference<>();
    AtomicBoolean interrupted = new AtomicBoolean();
    Thread worker = new Thread(() -> {
      try {
        client("sleep").version();
      } catch (ToolkitException error) {
        failure.set(error);
        interrupted.set(Thread.currentThread().isInterrupted());
      }
    });
    worker.start();
    Thread.sleep(100);
    worker.interrupt();
    worker.join(3_000);
    assertFalse(worker.isAlive());
    assertEquals(ToolkitException.Kind.INTERRUPTED, failure.get().kind());
    assertTrue(interrupted.get());
  }

  @Test void convertToFilePublishesOnlyOnSuccess() throws Exception {
    Path target = temp.resolve("中文 空格/result.gsym");
    Files.createDirectories(target.getParent());
    Files.writeString(target, "old");
    ToolkitResult result = client("success").convertToFile(
        temp.resolve("输入 文件.kicad_sym"), InputFormat.KICAD_SYMBOL_LIB,
        OutputFormat.GSCH_SYMBOL_LIB, target);
    assertEquals("generated", Files.readString(target));
    assertEquals(List.of(target.toAbsolutePath()), result.outputFiles());

    Files.writeString(target, "old-again");
    ToolkitResult failed = client("exit1").convertToFile(
        temp.resolve("input.kicad_sym"), InputFormat.AUTO, OutputFormat.AUTO, target);
    assertEquals(1, failed.exitCode());
    assertEquals("old-again", Files.readString(target));

    assertKind(ToolkitException.Kind.OUTPUT, () -> client("outside").convertToFile(
        temp.resolve("input.kicad_sym"), InputFormat.AUTO, OutputFormat.AUTO, target));
    assertEquals("old-again", Files.readString(target));
  }

  @Test void convertToDirectoryPublishesWholeNewDirectory() throws Exception {
    Path target = temp.resolve("输出 目录");
    ToolkitResult result = client("success-dir").convertToDirectory(
        temp.resolve("input.kicad_sym"), InputFormat.AUTO,
        List.of(OutputFormat.GSCH_SYMBOL_LIB, OutputFormat.SYMBOL_IR_JSON), target);
    assertEquals("one", Files.readString(target.resolve("one.gsym")));
    assertEquals(2, result.outputFiles().size());
    assertThrows(IllegalArgumentException.class, () -> client("success-dir").convertToDirectory(
        temp.resolve("input.kicad_sym"), InputFormat.AUTO, List.of(OutputFormat.AUTO), target));

    Path failedTarget = temp.resolve("failed directory");
    ToolkitResult failed = client("exit1").convertToDirectory(temp.resolve("input.kicad_sym"),
        InputFormat.AUTO, List.of(OutputFormat.AUTO), failedTarget);
    assertEquals(1, failed.exitCode());
    assertFalse(Files.exists(failedTarget));

    Path extraTarget = temp.resolve("extra directory");
    assertKind(ToolkitException.Kind.OUTPUT, () -> client("success-dir-extra").convertToDirectory(
        temp.resolve("input.kicad_sym"), InputFormat.AUTO, List.of(OutputFormat.AUTO), extraTarget));
    assertFalse(Files.exists(extraTarget));
  }

  @Test void buildsExpectedArgumentArrays() throws Exception {
    Path capture = temp.resolve("args.txt");
    KiCadToolkitClient client = client("success", Duration.ofSeconds(5), "--fake-args-file", capture.toString());
    client.version();
    List<String> args = Files.readAllLines(capture);
    assertTrue(args.contains("--version"));

    client.inspect(temp.resolve("中文 input.kicad_sym"), InputFormat.KICAD_SYMBOL_LIB);
    args = Files.readAllLines(capture);
    assertTrue(args.containsAll(List.of("inspect", "--input", temp.resolve("中文 input.kicad_sym").toAbsolutePath().toString(),
        "--input-format", "kicad-symbol-lib", "--max-bytes", "10485760")));

    client.validate(temp.resolve("input.kicad_sym"), InputFormat.AUTO);
    args = Files.readAllLines(capture);
    assertTrue(args.containsAll(List.of("validate", "--input-format", "auto", "--max-bytes", "10485760")));

    Path output = temp.resolve("capture.gsym");
    client.convertToFile(temp.resolve("input.kicad_sym"), InputFormat.AUTO, OutputFormat.GSCH_SYMBOL_LIB, output);
    args = Files.readAllLines(capture);
    assertTrue(args.containsAll(List.of("convert", "--format", "gsch-symbol-lib", "--output")));

    client("success-dir", Duration.ofSeconds(5), "--fake-args-file", capture.toString())
        .convertToDirectory(temp.resolve("input.kicad_sym"), InputFormat.AUTO,
        List.of(OutputFormat.GSCH_SYMBOL_LIB, OutputFormat.SYMBOL_IR_JSON), temp.resolve("captured directory"));
    args = Files.readAllLines(capture);
    assertTrue(args.containsAll(List.of("convert", "--format", "gsch-symbol-lib,symbol-ir-json", "--output")));
  }

  @Test void launchFailureHasDedicatedCategory() {
    ToolkitConfig config = ToolkitConfig.defaults(temp.resolve("missing-executable"));
    assertKind(ToolkitException.Kind.LAUNCH, () -> new KiCadToolkitClient(config).version());
  }

  private KiCadToolkitClient client(String mode) {
    return client(mode, Duration.ofSeconds(5));
  }

  private KiCadToolkitClient client(String mode, Duration timeout, String... suffix) {
    String java = Path.of(System.getProperty("java.home"), "bin", "java").toString();
    List<String> command = new ArrayList<>(List.of(java, "-cp", System.getProperty("java.class.path"), FakeCli.class.getName(), mode));
    command.addAll(List.of(suffix));
    ToolkitConfig config = new ToolkitConfig(Path.of(java), timeout, 10L * 1024 * 1024);
    return new KiCadToolkitClient(config, command);
  }

  private static void assertKind(ToolkitException.Kind kind, Throwing action) {
    ToolkitException error = assertThrows(ToolkitException.class, action::run);
    assertEquals(kind, error.kind());
  }

  private interface Throwing { void run() throws Exception; }
}
