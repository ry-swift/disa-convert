package com.xpeedic.kicad.toolkit;

/** Java 适配层错误；CLI 的业务退出码 1/2/3 不属于此异常。 */
public final class ToolkitException extends Exception {
  public enum Kind {
    LAUNCH,
    TIMEOUT,
    INTERRUPTED,
    PROTOCOL,
    OUTPUT
  }

  private final Kind kind;

  public ToolkitException(Kind kind, String message) {
    super(message);
    this.kind = kind;
  }

  public ToolkitException(Kind kind, String message, Throwable cause) {
    super(message, cause);
    this.kind = kind;
  }

  public Kind kind() {
    return kind;
  }
}
