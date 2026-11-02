"""独立构造逐对象语义 property 的字段集合与规范化标量期望。"""
import math
import re
from verify_structure_semantics import structure_fields


DEPTH_OWNERS = {"SymbolShape", "SymbolAttribute", "SymbolText", "Pin", "FootprintLine",
                "FootprintRegion", "FootprintText", "FootprintAttribute", "FootprintImage", "SymbolAttachment"}
TOLERANCE_OWNERS = {"Symbol", "Footprint", "PadShape", "PadStack"}
TOLERANCE_TYPES = {"AngleTolerance", "OffsetTolerance", "IntersectionTolerance", "UserDefined", "DistanceTolerance"}


def _scalar(node, field):
    found = node.findall(field)
    if len(found) != 1 or len(found[0]):
        raise ValueError("源语义标量缺失、重复或含子对象: " + field)
    return (found[0].text or "").strip()


def _number(value):
    if not re.fullmatch(r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?", value):
        raise ValueError("语义数值编码非法")
    result = float(value)
    if not math.isfinite(result):
        raise ValueError("语义数值必须有限")
    return result


def _boolean(value):
    if value not in ("true", "false", "1", "0"):
        raise ValueError("源语义布尔值非法")
    return "true" if value in ("true", "1") else "false"


def _expected_fields(active, objects=None):
    result, owners = {}, {}
    from verify_embedded_fonts import embedded_fields
    from verify_symbol_fill import patterned
    glyph_scope = objects is not None and any(embedded_fields(n, objects) or patterned(n) for n in active.values())
    for identity, node in active.items():
        stem = node.tag + "/" + identity.replace("~", "~0").replace("/", "~1")
        fields = structure_fields(node, _boolean)
        if patterned(node):
            fields['FillStyle'] = ('string', node.findtext('FillStyle'))
        if objects is not None:
            fields.update(embedded_fields(node, objects))
        if (node.tag == "Symbol" and node.findtext("Purpose") in ("Drawing", "Netflag", "Netport", "NoneElectric") or
                node.tag == "Footprint" and node.findtext("Purpose") == "Mechanical"):
            fields["Purpose"] = ("string", _scalar(node, "Purpose"))
        for field in ("Depth", "PinColor", "FillLineWidth"):
            applies = field == "Depth" and node.tag in DEPTH_OWNERS or field == "PinColor" and node.tag == "Pin" or field == "FillLineWidth" and node.tag == "SymbolShape"
            if not applies or not node.findall(field):
                continue
            value = _scalar(node, field)
            if field == "PinColor":
                if not re.fullmatch("[0-9a-fA-F]{8}", value):
                    raise ValueError("源引脚颜色必须为八位 RGBA")
                fields[field] = ("string", value.upper())
            else:
                fields[field] = ("number", _number(value))
        if node.tag in ("FootprintAttribute", "SymbolAttribute"):
            if node.tag == "FootprintAttribute" and node.findall("FillColor"):
                value = _scalar(node, "FillColor").upper()
                if value != "000000FF":
                    raise ValueError("非标准封装属性颜色仅兼容不透明黑色")
                fields["FillColor"] = ("string", value)
            for field in ("Key", "Value"):
                values = node.findall(field)
                if len(values) > 1 or (values and len(values[0])):
                    raise ValueError("源属性键值不是唯一字符串标量")
                fields[field] = ("string", (values[0].text or "") if values else "")
            for field in ("KeyVisible", "ValueVisible"):
                if node.findall(field):
                    fields[field] = ("string", _boolean(_scalar(node, field)))
        if node.tag == "PadStack":
            if node.findall("PadStackType"):
                _scalar(node, "PadStackType")
                fields["PadStackType"] = ("string", node.findtext("PadStackType", ""))
            drill = node.find("Drill")
            if drill is not None:
                tolerance = drill.find("HoleTolerance")
                if tolerance is not None:
                    for axis in ("X", "Y"):
                        fields["Drill/HoleTolerance/" + axis] = ("number", _number(_scalar(tolerance, axis)))
                figure = drill.find("DrillFigure")
                if figure is not None:
                    fields["Drill/Figure/Type"] = ("string", figure.findtext("DrillFigureType", ""))
                    fields["Drill/Figure/Characters"] = ("string", figure.findtext("Characters", ""))
                    for field in ("Width", "Height"):
                        if figure.findall(field):
                            fields["Drill/Figure/" + field] = ("number", _number(_scalar(figure, field)))
        if node.tag == "FootprintImage":
            fields["Layer"] = ("string", node.findtext("Layer", ""))
            for field in ("Mirror", "KeepRatio"):
                if node.findall(field):
                    fields[field] = ("string", _boolean(_scalar(node, field)))
        if node.tag == "FootprintRegion":
            for field in ("RegionType", "Layer"):
                fields[field] = ("string", node.findtext(field, ""))
            for index, option in enumerate(node.findall("ProhibitedOption")):
                if len(option):
                    raise ValueError("禁止项不是标量")
                fields[f"ProhibitedOption/{index}"] = ("string", option.text or "")
        if node.tag in TOLERANCE_OWNERS:
            for index, tolerance in enumerate(node.findall("Tolerance")):
                kind = _scalar(tolerance, "ToleranceType")
                if kind not in TOLERANCE_TYPES:
                    raise ValueError("源容差类型非法")
                fields[f"Tolerance/{index}/Type"] = ("string", kind)
                fields[f"Tolerance/{index}/IsZero"] = ("string", _boolean(_scalar(tolerance, "IsZero")))
                fields[f"Tolerance/{index}/Limit"] = ("number", _number(_scalar(tolerance, "LimitsValue")))
        if fields or glyph_scope and node.tag in ('SymbolShape', 'SymbolText', 'SymbolAttachment', 'FootprintLine', 'FootprintRegion', 'FootprintImage', 'FootprintText'):
            owners[stem] = node
            result.update({stem + "/" + key: value for key, value in fields.items()})
    return result, owners
