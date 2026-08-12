import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.math.BigDecimal;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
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
        Map<String, Object> versionDocument = requireObject(
                requireField(version.json, "document"), "document");
        requireEquals(requireString(versionDocument, "os"), expectedOs, "document.os");
        requireEquals(requireString(versionDocument, "arch"), expectedArch, "document.arch");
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
            return parseResult(process.exitValue(), stdoutCapture.text);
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
        if (result.exitCode != 0 || !result.ok) {
            throw new IOException(command + " 进程退出码为 " + result.exitCode);
        }
    }
    private static Result parseResult(int processExitCode, String stdout) throws IOException {
        Map<String, Object> root = requireObject(new JsonParser(stdout).parseDocument(), "stdout root");
        requireEquals(requireString(root, "schemaVersion"), "1.0", "schemaVersion");
        boolean ok = requireBoolean(root, "ok");
        int jsonExitCode = requireInteger(root, "exitCode");
        if (processExitCode != jsonExitCode) {
            throw new IOException("进程退出码与 stdout JSON exitCode 不一致: "
                    + processExitCode + " != " + jsonExitCode);
        }
        return new Result(processExitCode, ok, root);
    }

    private static Object requireField(Map<String, Object> object, String name) throws IOException {
        if (!object.containsKey(name)) throw new IOException("stdout JSON 缺少字段: " + name);
        return object.get(name);
    }

    @SuppressWarnings("unchecked")
    private static Map<String, Object> requireObject(Object value, String name) throws IOException {
        if (!(value instanceof Map)) throw new IOException(name + " 必须是 JSON object");
        return (Map<String, Object>) value;
    }

    private static String requireString(Map<String, Object> object, String name) throws IOException {
        Object value = requireField(object, name);
        if (!(value instanceof String)) throw new IOException(name + " 必须是 JSON string");
        return (String) value;
    }

    private static boolean requireBoolean(Map<String, Object> object, String name) throws IOException {
        Object value = requireField(object, name);
        if (!(value instanceof Boolean)) throw new IOException(name + " 必须是 JSON boolean");
        return ((Boolean) value).booleanValue();
    }

    private static int requireInteger(Map<String, Object> object, String name) throws IOException {
        Object value = requireField(object, name);
        if (!(value instanceof BigDecimal)) throw new IOException(name + " 必须是 JSON number");
        try {
            return ((BigDecimal) value).intValueExact();
        } catch (ArithmeticException exception) {
            throw new IOException(name + " 必须是 32 位整数", exception);
        }
    }

    private static void requireEquals(String actual, String expected, String name) throws IOException {
        if (!expected.equals(actual)) {
            throw new IOException(name + " 不匹配: expected=" + expected + ", actual=" + actual);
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
        if (value.indexOf("windows") >= 0) return "windows";
        if (value.indexOf("linux") >= 0) return "linux";
        if (value.indexOf("mac") >= 0) return "macos";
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
        private final boolean ok;
        private final Map<String, Object> json;

        private Result(int exitCode, boolean ok, Map<String, Object> json) {
            this.exitCode = exitCode;
            this.ok = ok;
            this.json = json;
        }
    }

    /** 只实现 JSON 语法，不做宽松 token 搜索；parseDocument 会拒绝尾随第二个文档。 */
    private static final class JsonParser {
        private final String text;
        private int offset;
        private JsonParser(String text) { this.text = text; }
        private Object parseDocument() throws IOException {
            skipWhitespace();
            Object value = parseValue();
            skipWhitespace();
            if (offset != text.length()) throw error("JSON document 后存在多余内容");
            return value;
        }
        private Object parseValue() throws IOException {
            if (offset >= text.length()) throw error("缺少 JSON value");
            char current = text.charAt(offset);
            if (current == '{') return parseObject();
            if (current == '[') return parseArray();
            if (current == '"') return parseString();
            if (current == 't') return parseLiteral("true", Boolean.TRUE);
            if (current == 'f') return parseLiteral("false", Boolean.FALSE);
            if (current == 'n') return parseLiteral("null", null);
            if (current == '-' || isDigit(current)) return parseNumber();
            throw error("非法 JSON value");
        }
        private Map<String, Object> parseObject() throws IOException {
            LinkedHashMap<String, Object> result = new LinkedHashMap<String, Object>();
            offset++;
            skipWhitespace();
            if (consume('}')) return result;
            while (true) {
                if (offset >= text.length() || text.charAt(offset) != '"') {
                    throw error("JSON object key 必须是 string");
                }
                String key = parseString();
                skipWhitespace();
                expect(':');
                skipWhitespace();
                result.put(key, parseValue());
                skipWhitespace();
                if (consume('}')) return result;
                expect(',');
                skipWhitespace();
            }
        }
        private List<Object> parseArray() throws IOException {
            ArrayList<Object> result = new ArrayList<Object>();
            offset++;
            skipWhitespace();
            if (consume(']')) return result;
            while (true) {
                result.add(parseValue());
                skipWhitespace();
                if (consume(']')) return result;
                expect(',');
                skipWhitespace();
            }
        }
        private String parseString() throws IOException {
            expect('"');
            StringBuilder result = new StringBuilder();
            while (offset < text.length()) {
                char current = text.charAt(offset++);
                if (current == '"') return result.toString();
                if (current < 0x20) throw error("JSON string 含未转义控制字符");
                if (current != '\\') {
                    result.append(current);
                    continue;
                }
                if (offset >= text.length()) throw error("JSON string 转义不完整");
                char escaped = text.charAt(offset++);
                if (escaped == '"' || escaped == '\\' || escaped == '/') result.append(escaped);
                else result.append(escapedCharacter(escaped));
            }
            throw error("JSON string 未闭合");
        }
        private char escapedCharacter(char escaped) throws IOException {
            if (escaped == 'b') return '\b';
            if (escaped == 'f') return '\f';
            if (escaped == 'n') return '\n';
            if (escaped == 'r') return '\r';
            if (escaped == 't') return '\t';
            if (escaped == 'u') return parseUnicodeEscape();
            throw error("非法 JSON string 转义");
        }
        private char parseUnicodeEscape() throws IOException {
            if (offset + 4 > text.length()) throw error("JSON Unicode 转义不完整");
            int value = 0;
            for (int index = 0; index < 4; index++) {
                int digit = Character.digit(text.charAt(offset++), 16);
                if (digit < 0) throw error("JSON Unicode 转义不是十六进制");
                value = value * 16 + digit;
            }
            return (char) value;
        }
        private BigDecimal parseNumber() throws IOException {
            int start = offset;
            consume('-');
            if (consume('0')) {
                if (offset < text.length() && isDigit(text.charAt(offset))) throw error("JSON number 前导零非法");
            } else {
                requireDigits();
            }
            if (consume('.')) requireDigits();
            if (offset < text.length() && (text.charAt(offset) == 'e' || text.charAt(offset) == 'E')) {
                offset++;
                if (offset < text.length() && (text.charAt(offset) == '+' || text.charAt(offset) == '-')) offset++;
                requireDigits();
            }
            try {
                return new BigDecimal(text.substring(start, offset));
            } catch (NumberFormatException exception) {
                throw error("JSON number 非法");
            }
        }
        private void requireDigits() throws IOException {
            int start = offset;
            while (offset < text.length() && isDigit(text.charAt(offset))) offset++;
            if (start == offset) throw error("JSON number 缺少数字");
        }
        private Object parseLiteral(String literal, Object value) throws IOException {
            if (!text.regionMatches(offset, literal, 0, literal.length())) throw error("JSON literal 非法");
            offset += literal.length();
            return value;
        }
        private boolean consume(char expected) {
            if (offset < text.length() && text.charAt(offset) == expected) { offset++; return true; }
            return false;
        }
        private void expect(char expected) throws IOException {
            if (!consume(expected)) throw error("期望 '" + expected + "'");
        }
        private void skipWhitespace() {
            while (offset < text.length()) {
                char current = text.charAt(offset);
                if (current != ' ' && current != '\n' && current != '\r' && current != '\t') return;
                offset++;
            }
        }
        private static boolean isDigit(char value) { return value >= '0' && value <= '9'; }
        private IOException error(String message) { return new IOException(message + "，offset=" + offset); }
    }
}
