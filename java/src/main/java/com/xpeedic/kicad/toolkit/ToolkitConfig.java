package com.xpeedic.kicad.toolkit;

import java.nio.file.Path;
import java.time.Duration;
import java.util.Objects;

/** Java 客户端运行配置。 */
public record ToolkitConfig(Path executable, Duration timeout, long maxBytes) {
  public static final Duration DEFAULT_TIMEOUT = Duration.ofSeconds(30);
  public static final long DEFAULT_MAX_BYTES = 10L * 1024 * 1024;

  public ToolkitConfig {
    executable = Objects.requireNonNull(executable, "executable").toAbsolutePath().normalize();
    timeout = Objects.requireNonNull(timeout, "timeout");
    if (timeout.isZero() || timeout.isNegative()) {
      throw new IllegalArgumentException("timeout 必须大于 0");
    }
    if (maxBytes <= 0) {
      throw new IllegalArgumentException("maxBytes 必须大于 0");
    }
  }

  public static ToolkitConfig defaults(Path executable) {
    return new ToolkitConfig(executable, DEFAULT_TIMEOUT, DEFAULT_MAX_BYTES);
  }
}
