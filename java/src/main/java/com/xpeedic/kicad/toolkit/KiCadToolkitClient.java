package com.xpeedic.kicad.toolkit;

import static java.nio.file.StandardCopyOption.ATOMIC_MOVE;
import static java.nio.file.StandardCopyOption.REPLACE_EXISTING;
import static java.nio.file.LinkOption.NOFOLLOW_LINKS;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.InvalidPathException;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.Set;
import java.util.concurrent.TimeUnit;
import java.util.stream.Collectors;
import java.util.stream.Stream;
import tools.jackson.databind.ObjectMapper;

/** 通过独立 C++ CLI 提供阻塞式 Java 17 客户端。 */
public final class KiCadToolkitClient {
  private static final String SCHEMA_VERSION = "1.0";
  private static final ObjectMapper JSON = new ObjectMapper();

  private final ToolkitConfig config;
  private final List<String> executablePrefix;

  public KiCadToolkitClient(ToolkitConfig config) {
    this(config, List.of(config.executable().toString()));
  }

  KiCadToolkitClient(ToolkitConfig config, List<String> executablePrefix) {
    this.config = Objects.requireNonNull(config, "config");
    this.executablePrefix = List.copyOf(executablePrefix);
    if (this.executablePrefix.isEmpty()) {
      throw new IllegalArgumentException("executablePrefix 不能为空");
    }
  }

  public ToolkitResult version() throws ToolkitException {
    return execute(List.of("--version"));
  }

  public ToolkitResult inspect(Path input, InputFormat format) throws ToolkitException {
    return execute(inputArguments("inspect", input, format));
  }

  public ToolkitResult validate(Path input, InputFormat format) throws ToolkitException {
    return execute(inputArguments("validate", input, format));
  }

  public ToolkitResult convertToFile(
      Path input, InputFormat inputFormat, OutputFormat outputFormat, Path outputFile)
      throws ToolkitException {
    Objects.requireNonNull(outputFormat, "outputFormat");
    Path target = absolute(outputFile, "outputFile");
    Path parent = requireParent(target);
    Path workspace = createWorkspace(parent);
    Path stagedFile = workspace.resolve(target.getFileName());
    try {
      ToolkitResult result = execute(convertArguments(
          input, inputFormat, List.of(outputFormat), stagedFile));
      if (!result.ok()) return result;
      List<Path> staged = validateStagedOutputs(result.outputFiles(), workspace);
      if (staged.size() != 1 || !staged.get(0).equals(stagedFile)
          || !Files.isRegularFile(stagedFile, NOFOLLOW_LINKS)) {
        throw outputError("CLI 未返回预期的单文件暂存结果", null);
      }
      atomicMove(stagedFile, target, true);
      return result.withOutputFiles(List.of(target));
    } finally {
      deleteTreeQuietly(workspace);
    }
  }

  public ToolkitResult convertToDirectory(
      Path input, InputFormat inputFormat, List<OutputFormat> outputFormats, Path outputDirectory)
      throws ToolkitException {
    Objects.requireNonNull(outputFormats, "outputFormats");
    if (outputFormats.isEmpty() || outputFormats.stream().anyMatch(Objects::isNull)) {
      throw new IllegalArgumentException("outputFormats 不能为空且不能包含 null");
    }
    List<OutputFormat> formats = List.copyOf(outputFormats);
    Path target = absolute(outputDirectory, "outputDirectory");
    if (Files.exists(target, NOFOLLOW_LINKS)) {
      throw new IllegalArgumentException("输出目录必须尚不存在: " + target);
    }
    Path parent = requireParent(target);
    Path workspace = createWorkspace(parent);
    Path stagedDirectory = workspace.resolve(target.getFileName());
    try {
      try {
        Files.createDirectory(stagedDirectory);
      } catch (IOException error) {
        throw outputError("无法创建暂存输出目录: " + stagedDirectory, error);
      }
      ToolkitResult result = execute(convertArguments(input, inputFormat, formats, stagedDirectory));
      if (!result.ok()) return result;
      List<Path> staged = validateStagedOutputs(result.outputFiles(), stagedDirectory);
      if (staged.isEmpty()) throw outputError("CLI 未返回目录输出文件", null);
      validateDirectoryContents(stagedDirectory, staged);
      List<Path> published = staged.stream()
          .map(path -> target.resolve(stagedDirectory.relativize(path)))
          .toList();
      atomicMove(stagedDirectory, target, false);
      return result.withOutputFiles(published);
    } finally {
      deleteTreeQuietly(workspace);
    }
  }

  private List<String> inputArguments(String command, Path input, InputFormat format) {
    return List.of(command, "--input", absolute(input, "input").toString(),
        "--input-format", Objects.requireNonNull(format, "format").cliId(),
        "--max-bytes", Long.toString(config.maxBytes()));
  }

  private List<String> convertArguments(
      Path input, InputFormat inputFormat, List<OutputFormat> formats, Path output) {
    List<String> arguments = new ArrayList<>(inputArguments("convert", input, inputFormat));
    arguments.add("--format");
    arguments.add(formats.stream().map(OutputFormat::cliId).collect(Collectors.joining(",")));
    arguments.add("--output");
    arguments.add(output.toAbsolutePath().normalize().toString());
    return arguments;
  }

  private ToolkitResult execute(List<String> arguments) throws ToolkitException {
    Path ioDirectory;
    try {
      ioDirectory = Files.createTempDirectory("kicad-toolkit-process-");
    } catch (IOException error) {
      throw outputError("无法创建进程临时目录", error);
    }
    Path stdout = ioDirectory.resolve("stdout.json");
    Path stderr = ioDirectory.resolve("stderr.txt");
    try {
      List<String> command = new ArrayList<>(executablePrefix);
      command.addAll(arguments);
      Process process;
      try {
        process = new ProcessBuilder(command)
            .redirectOutput(stdout.toFile())
            .redirectError(stderr.toFile())
            .redirectErrorStream(false)
            .start();
      } catch (IOException error) {
        throw new ToolkitException(ToolkitException.Kind.LAUNCH,
            "无法启动 KiCad Toolkit CLI: " + command.get(0), error);
      }
      try {
        process.getOutputStream().close();
      } catch (IOException error) {
        terminate(process);
        throw new ToolkitException(ToolkitException.Kind.LAUNCH,
            "无法关闭 KiCad Toolkit CLI 标准输入", error);
      }

      int exitCode;
      try {
        if (!process.waitFor(config.timeout().toMillis(), TimeUnit.MILLISECONDS)) {
          terminate(process);
          throw new ToolkitException(ToolkitException.Kind.TIMEOUT,
              "KiCad Toolkit CLI 执行超时: " + config.timeout());
        }
        exitCode = process.exitValue();
      } catch (InterruptedException error) {
        terminate(process);
        Thread.currentThread().interrupt();
        throw new ToolkitException(ToolkitException.Kind.INTERRUPTED,
            "等待 KiCad Toolkit CLI 时线程被中断", error);
      }

      try {
        return parseResult(Files.readString(stdout, StandardCharsets.UTF_8),
            Files.readString(stderr, StandardCharsets.UTF_8), exitCode);
      } catch (IOException error) {
        throw new ToolkitException(ToolkitException.Kind.PROTOCOL,
            "无法读取 KiCad Toolkit CLI 输出", error);
      }
    } finally {
      deleteTreeQuietly(ioDirectory);
    }
  }

  private static void terminate(Process process) {
    process.destroy();
    try {
      if (!process.waitFor(1, TimeUnit.SECONDS)) {
        process.destroyForcibly();
        process.waitFor(1, TimeUnit.SECONDS);
      }
    } catch (InterruptedException error) {
      process.destroyForcibly();
      Thread.currentThread().interrupt();
    }
  }

  private static ToolkitResult parseResult(String stdout, String stderr, int processExit)
      throws ToolkitException {
    Map<String, Object> root;
    try {
      Object parsed = JSON.readValue(stdout, Object.class);
      root = map(parsed, "root");
    } catch (Exception error) {
      throw new ToolkitException(ToolkitException.Kind.PROTOCOL,
          "stdout 不是有效的合同 JSON", error);
    }
    String schema = string(root, "schemaVersion");
    int exitCode = integer(root, "exitCode");
    boolean ok = bool(root, "ok");
    if (!SCHEMA_VERSION.equals(schema)) protocol("不支持的 schemaVersion: " + schema);
    if (exitCode < 0 || exitCode > 3) protocol("exitCode 超出合同范围: " + exitCode);
    if (processExit != exitCode) protocol("进程退出码与 JSON exitCode 不一致");
    if (ok != (exitCode == 0)) protocol("ok 与 exitCode 不一致");

    Map<String, Object> metrics = map(required(root, "metrics"), "metrics");
    ToolkitResult.Metrics mappedMetrics = new ToolkitResult.Metrics(
        string(metrics, "kind"), nonNegative(metrics, "sourceBytes"),
        nonNegative(metrics, "symbolDefinitionCount"),
        nonNegative(metrics, "schematicSymbolInstanceCount"),
        nonNegative(metrics, "connectionNodeCount"), nonNegative(metrics, "footprintCount"),
        nonNegative(metrics, "footprintPadCount"), nonNegative(metrics, "footprintGraphicCount"),
        nonNegative(metrics, "diagnosticCount"), nonNegative(metrics, "blockingDiagnosticCount"));

    List<ToolkitResult.Diagnostic> diagnostics = new ArrayList<>();
    for (Object item : list(root, "diagnostics")) {
      Map<String, Object> value = map(item, "diagnostic");
      diagnostics.add(new ToolkitResult.Diagnostic(string(value, "severity"), string(value, "code"),
          string(value, "message"), string(value, "category")));
    }
    List<ToolkitResult.Artifact> artifacts = new ArrayList<>();
    for (Object item : list(root, "artifacts")) {
      Map<String, Object> value = map(item, "artifact");
      artifacts.add(new ToolkitResult.Artifact(string(value, "filename"), string(value, "formatId"),
          string(value, "kind"), optionalString(value, "content")));
    }
    List<Path> outputFiles = new ArrayList<>();
    for (Object value : list(root, "outputFiles")) {
      if (!(value instanceof String path)) protocol("outputFiles 必须只包含字符串");
      try {
        outputFiles.add(Path.of((String) value).toAbsolutePath().normalize());
      } catch (InvalidPathException error) {
        throw new ToolkitException(ToolkitException.Kind.PROTOCOL,
            "outputFiles 包含无效路径", error);
      }
    }
    return new ToolkitResult(schema, string(root, "command"), ok, exitCode,
        optionalString(root, "formatId"), optionalString(root, "kind"), mappedMetrics,
        diagnostics, root.get("document"), artifacts, outputFiles, stderr);
  }

  private static List<Path> validateStagedOutputs(List<Path> outputs, Path root)
      throws ToolkitException {
    Path boundary = root.toAbsolutePath().normalize();
    List<Path> normalized = outputs.stream().map(path -> path.toAbsolutePath().normalize()).toList();
    if (normalized.stream().anyMatch(path -> !path.startsWith(boundary))) {
      throw outputError("CLI outputFiles 越过暂存目录边界", null);
    }
    try {
      Path realBoundary = boundary.toRealPath();
      for (Path path : normalized) {
        if (!path.toRealPath().startsWith(realBoundary)) {
          throw outputError("CLI outputFiles 经符号链接越过暂存目录边界", null);
        }
      }
    } catch (IOException error) {
      throw outputError("无法校验 CLI 暂存输出路径", error);
    }
    return normalized;
  }

  private static void atomicMove(Path source, Path target, boolean replace) throws ToolkitException {
    try {
      if (replace) Files.move(source, target, ATOMIC_MOVE, REPLACE_EXISTING);
      else Files.move(source, target, ATOMIC_MOVE);
    } catch (AtomicMoveNotSupportedException error) {
      throw outputError("当前文件系统不支持同卷原子发布", error);
    } catch (IOException error) {
      throw outputError("无法发布输出到: " + target, error);
    }
  }

  private static void validateDirectoryContents(Path directory, List<Path> declared)
      throws ToolkitException {
    try (Stream<Path> entries = Files.list(directory)) {
      List<Path> actual = entries.map(path -> path.toAbsolutePath().normalize()).toList();
      if (actual.stream().anyMatch(path -> !Files.isRegularFile(path, NOFOLLOW_LINKS))) {
        throw outputError("暂存目录包含未声明的目录或符号链接", null);
      }
      Set<Path> declaredSet = Set.copyOf(declared);
      if (declaredSet.size() != declared.size() || !declaredSet.equals(Set.copyOf(actual))) {
        throw outputError("暂存目录文件与 CLI outputFiles 不一致", null);
      }
    } catch (IOException error) {
      throw outputError("无法校验暂存目录内容", error);
    }
  }

  private static Path createWorkspace(Path parent) throws ToolkitException {
    try {
      Files.createDirectories(parent);
      return Files.createTempDirectory(parent, ".kicad-toolkit-");
    } catch (IOException error) {
      throw outputError("无法在目标同级创建暂存目录: " + parent, error);
    }
  }

  private static Path absolute(Path path, String name) {
    return Objects.requireNonNull(path, name).toAbsolutePath().normalize();
  }

  private static Path requireParent(Path path) {
    Path parent = path.getParent();
    if (parent == null || path.getFileName() == null) {
      throw new IllegalArgumentException("输出路径必须包含文件名: " + path);
    }
    return parent;
  }

  private static void deleteTreeQuietly(Path root) {
    if (root == null || !Files.exists(root, NOFOLLOW_LINKS)) return;
    try (Stream<Path> paths = Files.walk(root)) {
      for (Path path : paths.sorted((left, right) -> right.getNameCount() - left.getNameCount()).toList()) {
        Files.deleteIfExists(path);
      }
    } catch (IOException ignored) {
      // 临时清理失败不能覆盖已确定的 CLI/协议结果，操作系统仍可在后续清理该目录。
    }
  }

  @SuppressWarnings("unchecked")
  private static Map<String, Object> map(Object value, String field) throws ToolkitException {
    if (!(value instanceof Map<?, ?>)) protocol(field + " 必须是对象");
    return (Map<String, Object>) value;
  }

  private static List<?> list(Map<String, Object> map, String field) throws ToolkitException {
    Object value = required(map, field);
    if (!(value instanceof List<?> result)) protocol(field + " 必须是数组");
    return (List<?>) value;
  }

  private static Object required(Map<String, Object> map, String field) throws ToolkitException {
    if (!map.containsKey(field)) protocol("缺少合同字段: " + field);
    return map.get(field);
  }

  private static String string(Map<String, Object> map, String field) throws ToolkitException {
    Object value = required(map, field);
    if (!(value instanceof String)) protocol(field + " 必须是字符串");
    return (String) value;
  }

  private static String optionalString(Map<String, Object> map, String field) throws ToolkitException {
    Object value = map.get(field);
    if (value != null && !(value instanceof String)) protocol(field + " 必须是字符串或 null");
    return (String) value;
  }

  private static int integer(Map<String, Object> map, String field) throws ToolkitException {
    Object value = required(map, field);
    if (!(value instanceof Byte || value instanceof Short || value instanceof Integer || value instanceof Long)
        || ((Number) value).longValue() != ((Number) value).intValue()) {
      protocol(field + " 必须是整数");
    }
    return ((Number) value).intValue();
  }

  private static long nonNegative(Map<String, Object> map, String field) throws ToolkitException {
    Object value = required(map, field);
    if (!(value instanceof Byte || value instanceof Short || value instanceof Integer || value instanceof Long)
        || ((Number) value).longValue() < 0) {
      protocol(field + " 必须是非负整数");
    }
    return ((Number) value).longValue();
  }

  private static boolean bool(Map<String, Object> map, String field) throws ToolkitException {
    Object value = required(map, field);
    if (!(value instanceof Boolean)) protocol(field + " 必须是布尔值");
    return (Boolean) value;
  }

  private static void protocol(String message) throws ToolkitException {
    throw new ToolkitException(ToolkitException.Kind.PROTOCOL, message);
  }

  private static ToolkitException outputError(String message, Throwable cause) {
    return new ToolkitException(ToolkitException.Kind.OUTPUT, message, cause);
  }
}
