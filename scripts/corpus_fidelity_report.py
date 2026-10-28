"""语料统计以文件、源对象与独立回读产物分别计数，拒绝不计成功。"""
import json
import re
from collections import Counter, defaultdict
from pathlib import Path
from verify_disa_semantics import children, read_tree, xml_root


FACT_KEYS = ("files", "objects", "symbols", "footprints", "footprintsWithPads", "pads", "padStacks", "drills", "regions", "artifacts")


def source_facts(source):
    root = xml_root(source)
    objects = {node.findtext("ID"): node for node in root if node.findtext("ID")}
    symbols, footprints = root.findall("Symbol"), root.findall("Footprint")
    pads = [objects[(ref.text or "").strip()] for footprint in footprints for ref in footprint.findall("Pad")]
    stacks = {pad.findtext("PadStack", "").strip() for pad in pads}
    regions = [objects[(ref.text or "").strip()] for footprint in footprints for ref in footprint.findall("Shapes")
               if ref.text and objects[ref.text.strip()].tag == "FootprintRegion"]
    drills = sum(len(drill.findall("DrillArray")) for pad in pads for drill in objects[pad.findtext("PadStack", "").strip()].findall("Drill"))
    return dict(files=1, objects=len(symbols) + len(footprints), symbols=len(symbols), footprints=len(footprints),
                footprintsWithPads=sum(bool(fp.findall("Pad")) for fp in footprints), pads=len(pads),
                padStacks=len(stacks), drills=drills, regions=len(regions), artifacts=1 if symbols else len(footprints))


def verified_facts(outputs, expected):
    facts = dict.fromkeys(FACT_KEYS, 0)
    facts["files"], facts["artifacts"] = 1, len(outputs)
    parts = 0
    for output in outputs:
        tree = read_tree(Path(output))
        if tree[0] == "gsch_symbol_lib":
            facts["symbols"] += len(children(tree, "symbol"))
            continue
        pads, stacks = children(tree, "pad"), children(tree, "gpadstack")
        named = {children(stack, "name")[0][1]: stack for stack in stacks}
        facts["footprints"] += 1
        facts["footprintsWithPads"] += bool(pads)
        facts["pads"] += len(pads)
        facts["padStacks"] += len(stacks)
        facts["drills"] += sum(bool(children(named[children(pad, "padstack_name")[0][1]], "drill")) for pad in pads)
        regions = [prop for prop in children(tree, "property") if len(prop) >= 3 and re.search(r"/FootprintRegion/[^/]+/Target$", prop[1])]
        facts["regions"] += len(regions)
        parts += sum(len(prop[2].split(" ")) for prop in regions)
    facts["objects"] = facts["symbols"] + facts["footprints"]
    # check_outputs已经逐产物完成独立回读，此处仍核对统计，防把对象数误当文件数。
    for key in ("objects", "symbols", "footprints", "footprintsWithPads", "pads", "drills", "regions", "artifacts"):
        if facts[key] != expected[key]:
            raise ValueError("语料源/独立回读统计不一致: " + key)
    facts["nativeRegionParts"] = parts
    return facts


def sum_facts(records, field):
    keys = set(FACT_KEYS)
    if field == "verifiedFacts":
        keys.add("nativeRegionParts")
    return {key: sum(record.get(field, {}).get(key, 0) for record in records
                     if field != "verifiedFacts" or record.get("ok", record.get("converted", False))) for key in sorted(keys)}


def remaining_issues(records):
    codes, reasons, examples = Counter(), Counter(), defaultdict(list)
    for record in records:
        if record.get("ok", record.get("converted", False)):
            continue
        seen_codes, seen_reasons = set(), set()
        for diagnostic in record.get("blocking", []):
            if diagnostic.get("severity") != "blocking":
                continue
            code, message = diagnostic["code"], diagnostic["message"]
            reason = re.sub(r"\s*\(\$.*\)$", "", message)
            reason = re.sub(r"^对象 [^:]+:\s*", "", reason)
            key = code, reason
            seen_codes.add(code)
            seen_reasons.add(key)
            example = {"source": record["source"], "diagnostic": diagnostic}
            if len(examples[key]) < 3 and all(item["source"] != record["source"] for item in examples[key]):
                examples[key].append(example)
        codes.update(seen_codes)
        reasons.update(seen_reasons)
    return {"fileCount": sum(not record.get("ok", record.get("converted", False)) for record in records),
            "filesByCode": dict(codes),
            "issues": [{"code": code, "reason": reason, "files": count, "examples": examples[code, reason]}
                       for (code, reason), count in reasons.most_common()],
            "note": "同一文件可命中多个问题；源验证提前失败可能遮蔽后续缺口，分类数不可相加当总失败数"}


def baseline_records(path):
    if path is None:
        return None
    source = path / "results.json" if path.is_dir() else path
    values = json.loads(source.read_text(encoding="utf-8-sig"))
    if not isinstance(values, list):
        raise ValueError("逐文件基线必须是results.json数组")
    result = {}
    for value in values:
        key = value["source"].replace("\\", "/")
        if key in result:
            raise ValueError("逐文件基线source重复")
        result[key] = value
    return result


def compare_baseline(records, baseline):
    if baseline is None:
        return None
    groups = {key: [] for key in ("newlyConverted", "regressed", "unchangedConverted", "unchangedRejected", "newFiles", "removedFiles")}
    seen = set()
    for record in records:
        key = record["source"].replace("\\", "/")
        seen.add(key)
        previous = baseline.get(key)
        if previous is None:
            groups["newFiles"].append(key)
            continue
        if previous.get("sourceSha256") != record.get("sourceSha256"):
            raise ValueError("真实语料源摘要与逐文件基线不同: " + key)
        before, after = bool(previous.get("ok")), bool(record.get("ok"))
        change = "newlyConverted" if after and not before else "regressed" if before and not after else "unchangedConverted" if after else "unchangedRejected"
        groups[change].append(key)
        record["baselineConverted"], record["conversionChange"] = before, change
    groups["removedFiles"] = sorted(set(baseline) - seen)
    return {"counts": {key: len(values) for key, values in groups.items()}, "files": dict(groups)}
