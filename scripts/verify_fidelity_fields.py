"""独立回读入口；制造几何、区域集合与语义属性各按领域核对。"""
from collections import Counter
from verify_pin_names import expected_pin_name
from verify_pad_fields import children, one, close, verify_padstack_fields, verify_pad_shape
from verify_region_fields import verify_keepout_fields, _source_outline
from verify_semantic_properties import semantic_property_prefix, verify_semantic_properties
from verify_text_styles import verify_symbol_font_thickness, verify_footprint_text_styles


def verify_pin_types(source_pins, target_pins, objects):
    electrical = {"Input": "input", "Output": "output", "Bidirectional": "bidirectional",
                  "ThreeState": "tri_state", "Passive": "passive", "Undefined": "unspecified",
                  "Power": "power_in", "Ground": "power_in",
                  "OpenCollector": "open_collector", "OpenEmitter": "open_emitter"}
    def source_key(pin):
        expected = electrical.get(pin.findtext("ElectricalType"))
        if expected is None:
            raise ValueError("尚无已验证的引脚电气类型表达")
        def label(field):
            identity = pin.findtext(field, "")
            attribute = objects.get(identity)
            value = attribute.findtext("Value", "") if attribute is not None else identity
            return expected_pin_name(value) if field == "PinName" else value
        return label("PinName"), label("PinNumber"), expected, pin.findtext("PinVisible", "true").strip() in ("false", "0")
    if Counter(source_key(p) for p in source_pins) != Counter(
            (one(p, "name")[1], one(p, "number")[1], p[1], "hide" in p) for p in target_pins):
        raise ValueError("引脚电气类型或可见性被改变")
