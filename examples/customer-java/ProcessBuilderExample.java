import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.Callable;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;

/** 仅用 Java 8 标准库演示客户 JAR 如何安全调用外置 CLI。 */
public final class ProcessBuilderExample {
    private static final long TIMEOUT_SECONDS = 30;
    private static final int CAPTURE_LIMIT = 1024 * 1024;

    private ProcessBuilderExample() {}

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            throw new IllegalArgumentException(
                    "用法: ProcessBuilderExample <绝对CLI路径> <绝对输入路径> <绝对输出路径>");
        }

        Path cli = requireAbsolute(args[0], "CLI");
        Path input = requireAbsolute(args[1], "输入");
        Path output = requireAbsolute(args[2], "输出");
        if (!Files.isRegularFile(cli) || !Files.isRegularFile(input)) {
            throw new IOException("CLI 或输入文件不存在");
        }

        String expectedOs = hostOs();
        String expectedArch = hostArch();
        if ("linux".equals(expectedOs) && !Files.isExecutable(cli)) {
            throw new IOException("Linux CLI 没有执行权限，请先执行 chmod +x");
        }

        Result version = run(Arrays.asList(cli.toString(), "--version"));
        requireSuccess(version, "version");
        requireToken(version.stdout, "\"os\":\"" + expectedOs + "\"");
        requireToken(version.stdout, "\"arch\":\"" + expectedArch + "\"");

        Path outputParent = output.getParent();
        if (outputParent == null || !Files.isDirectory(outputParent)) {
            throw new IOException("输出目录不存在: " + outputParent);
        }
        Path temporaryOutput = Files.createTempFile(outputParent, "kicad-toolkit-", ".tmp");
        try {
            List<String> command = new ArrayList<String>();
            command.add(cli.toString());
            command.addAll(Arrays.asList(
                    "convert",
                    "--input", input.toString(),
                    "--input-format", "auto",
                    "--format", "symbol-ir-json",
                    "--output", temporaryOutput.toString(),
                    "--max-bytes", "10485760"));

            Result conversion = run(command);
            requireSuccess(conversion, "convert");
            if (!Files.isRegularFile(temporaryOutput) || Files.size(temporaryOutput) == 0) {
                throw new IOException("CLI 成功但没有生成非空临时输出");
            }
            publish(temporaryOutput, output);
            System.out.println("published: " + output);
        } finally {
            Files.deleteIfExists(temporaryOutput);
        }
    }

    private static Result run(List<String> command) throws Exception {
        ProcessBuilder builder = new ProcessBuilder(command);
        builder.redirectErrorStream(false);
        Process process = builder.start();
        process.getOutputStream().close();

        ExecutorService readers = Executors.newFixedThreadPool(2);
        Future<Capture> stdout = readers.submit(capture(process.getInputStream()));
        Future<Capture> stderr = readers.submit(capture(process.getErrorStream()));
        boolean timedOut = false;
        try {
            if (!process.waitFor(TIMEOUT_SECONDS, TimeUnit.SECONDS)) {
                timedOut = true;
                process.destroy();
                if (!process.waitFor(2, TimeUnit.SECONDS)) {
                    process.destroyForcibly();
                    process.waitFor();
                }
            }
            Capture stdoutCapture = get(stdout);
            Capture stderrCapture = get(stderr);
            if (!stderrCapture.text.isEmpty()) {
                System.err.println("[kicad-toolkit stderr]" + (stderrCapture.truncated ? " [truncated]" : ""));
                System.err.print(stderrCapture.text);
            }
            if (timedOut) {
                throw new IOException("CLI 超过 " + TIMEOUT_SECONDS + " 秒，已终止");
            }
            if (stdoutCapture.truncated) {
                throw new IOException("CLI stdout 超过 " + CAPTURE_LIMIT + " 字符上限");
            }
            return new Result(process.exitValue(), stdoutCapture.text);
        } catch (InterruptedException exception) {
            process.destroyForcibly();
            Thread.currentThread().interrupt();
            throw exception;
        } finally {
            readers.shutdownNow();
        }
    }

    private static Callable<Capture> capture(final InputStream stream) {
        return new Callable<Capture>() {
            @Override
            public Capture call() throws IOException {
                StringBuilder kept = new StringBuilder();
                char[] buffer = new char[4096];
                boolean truncated = false;
                try (Reader reader = new InputStreamReader(stream, StandardCharsets.UTF_8)) {
                    for (int count; (count = reader.read(buffer)) != -1;) {
                        int remaining = CAPTURE_LIMIT - kept.length();
                        if (remaining > 0) {
                            kept.append(buffer, 0, Math.min(count, remaining));
                        }
                        truncated |= count > remaining;
                    }
                }
                return new Capture(kept.toString(), truncated);
            }
        };
    }

    private static Capture get(Future<Capture> future) throws Exception {
        try {
            return future.get();
        } catch (ExecutionException exception) {
            Throwable cause = exception.getCause();
            if (cause instanceof Exception) {
                throw (Exception) cause;
            }
            throw exception;
        }
    }

    private static void requireSuccess(Result result, String command) throws IOException {
        requireToken(result.stdout, "\"schemaVersion\":\"1.0\"");
        requireToken(result.stdout, "\"ok\":true");
        requireToken(result.stdout, "\"exitCode\":0");
        if (result.exitCode != 0) {
            throw new IOException(command + " 进程退出码为 " + result.exitCode);
        }
    }

    private static void requireToken(String json, String token) throws IOException {
        if (!json.contains(token)) {
            throw new IOException("stdout JSON 合同不匹配，缺少: " + token);
        }
    }

    private static Path requireAbsolute(String value, String label) {
        Path path = Paths.get(value);
        if (!path.isAbsolute()) {
            throw new IllegalArgumentException(label + "路径必须是绝对路径: " + value);
        }
        return path.normalize();
    }

    private static String hostOs() {
        String value = System.getProperty("os.name", "").toLowerCase(Locale.ROOT);
        if (value.contains("windows")) return "windows";
        if (value.contains("linux")) return "linux";
        if (value.contains("mac")) return "macos";
        throw new IllegalStateException("不支持的操作系统: " + value);
    }

    private static String hostArch() {
        String value = System.getProperty("os.arch", "").toLowerCase(Locale.ROOT);
        if (value.equals("amd64") || value.equals("x86_64")) return "x86_64";
        if (value.equals("aarch64") || value.equals("arm64")) return "arm64";
        throw new IllegalStateException("不支持的 CPU 架构: " + value);
    }

    private static void publish(Path temporaryOutput, Path output) throws IOException {
        try {
            Files.move(temporaryOutput, output,
                    StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } catch (AtomicMoveNotSupportedException exception) {
            Files.move(temporaryOutput, output, StandardCopyOption.REPLACE_EXISTING);
        }
    }

    private static final class Capture {
        private final String text;
        private final boolean truncated;

        private Capture(String text, boolean truncated) {
            this.text = text;
            this.truncated = truncated;
        }
    }

    private static final class Result {
        private final int exitCode;
        private final String stdout;

        private Result(int exitCode, String stdout) {
            this.exitCode = exitCode;
            this.stdout = stdout;
        }
    }
}
