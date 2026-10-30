"""从原始引脚名独立计算目标文本，不使用转换器解析结果。"""
import re


def expected_pin_name(value):
    # 只有完整、非空且不混入花括号的历史区间可转换；其他输入整串保留。
    if not re.fullmatch(r'(?:[^~{}]|~[^~{}]+~)*', value):
        return value
    return re.sub(r'~([^~{}]+)~', lambda match: '~{' + match[1] + '}', value)
