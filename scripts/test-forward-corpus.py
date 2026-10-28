"""真实 CLI 回归多根语料计数、拆分产物与缺省部件独立回读。"""
from __future__ import annotations

import contextlib
import copy
import importlib.util
import io
import json
import re
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
from verify_disa_semantics import children, read_tree, verify
from corpus_fidelity_report import compare_baseline, remaining_issues


def main() -> None:
    cli = Path(sys.argv[1]).resolve()
    repo = Path(__file__).resolve().parents[1]
    spec = importlib.util.spec_from_file_location("corpus", Path(__file__).with_name("verify-forward-corpus.py"))
    corpus = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(corpus)
    symbol = (repo / "cpp/tests/fixtures/standard-symbol.dsym").read_text(encoding="utf-8")
    footprint = (repo / "cpp/tests/fixtures/standard-smd.dfoo").read_text(encoding="utf-8")
    dual_symbol = symbol.replace("</root>", "<Symbol><ID>s2</ID><Name>second</Name><SubPart>"
        "<Name>1</Name><Shapes>p</Shapes><Shapes>sh</Shapes></SubPart></Symbol></root>")
    dual_footprint = footprint.replace("</root>", "<Footprint><ID>fp2</ID><Name>second</Name>"
        "<Pad>p</Pad></Footprint></root>")

    with tempfile.TemporaryDirectory(prefix="disa-corpus-contract-") as temporary:
        work = Path(temporary)
        sources, baseline = work / "sources", work / "baseline"
        sources.mkdir()
        for name, text in (("a.xml.dsym", dual_symbol), ("b.dsym", symbol),
                           ("c.xml.dfoo", dual_footprint), ("d.dfoo", footprint)):
            source = sources / name
            source.write_text(text, encoding="utf-8")
            suffix = ".gsym" if source.suffix == ".dsym" else ".gftp"
            output = baseline / re.sub(r"(\.xml)?\.(dsym|dfoo)$", suffix, name)
            doc = corpus.convert(cli, source, output)
            bad = copy.deepcopy(doc)
            bad["metrics"]["symbolCount" if suffix == ".gsym" else "footprintCount"] = 1
            if name.startswith(("a.", "c.")):
                try:
                    corpus.check_outputs(bad, [source], output)
                except AssertionError:
                    pass
                else:
                    raise AssertionError("对象数误用文件数未被拒绝")
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            corpus.verify_recursive(cli, sources, baseline)
        summary = json.loads(printed.getvalue())
        assert summary["total"] == summary["success"] == 4 and summary["sourceUnchanged"]
        assert summary["sourceFacts"]["objects"] == summary["verifiedFacts"]["objects"] == 6
        assert summary["verifiedFacts"]["artifacts"] == 5
        assert summary["verifiedFacts"]["footprintsWithPads"] == summary["verifiedFacts"]["pads"] == 3
        records = json.loads((Path(summary["outputRoot"]) / "results.json").read_text(encoding="utf-8"))
        previous = {record["source"]: copy.deepcopy(record) for record in records}
        previous[records[0]["source"]]["ok"] = False
        comparison = compare_baseline(records, previous)
        assert comparison["counts"]["newlyConverted"] == 1 and comparison["counts"]["unchangedConverted"] == 3
        diagnostic = {"severity": "blocking", "code": "TARGET_SEMANTICS_UNCONFIRMED", "message": "缺少制造语义 ($.PadStack.a)"}
        issues = remaining_issues([{"source": "one", "ok": False, "blocking": [diagnostic, diagnostic]}])
        assert issues["fileCount"] == issues["filesByCode"][diagnostic["code"]] == issues["issues"][0]["files"] == 1
        batches = {item["family"]: item for item in summary["batches"]}
        assert batches["disa-xml-dsym"]["objects"] == batches["disa-xml-dfoo"]["objects"] == 3
        assert batches["disa-xml-dsym"]["artifacts"] == 1 and batches["disa-xml-dfoo"]["artifacts"] == 3

        source, output = work / "fallback.dsym", work / "fallback.gsym"
        source.write_text(re.sub(r"<SubPart>.*?</SubPart>", "", symbol, flags=re.S), encoding="utf-8")
        corpus.convert(cli, source, output)
        tree = read_tree(output)
        for unit in children(children(tree, "symbol")[0], "symbol"):
            unit[:] = [item for item in unit if not (isinstance(item, list) and item and item[0] == "pin")]

        def dump(value):
            return "(" + " ".join(dump(item) for item in value) + ")" if isinstance(value, list) else json.dumps(value)

        tampered = work / "missing-pin.gsym"
        tampered.write_text(dump(tree), encoding="utf-8")
        try:
            verify(tampered, [source])
        except ValueError:
            pass
        else:
            raise AssertionError("缺省部件引脚删除未被拒绝")
        print(f"forward corpus contract passed: multi-root=4; batches=2; fallback=1; sourceUnchanged=true; report={summary['outputRoot']}")


if __name__ == "__main__":
    main()
