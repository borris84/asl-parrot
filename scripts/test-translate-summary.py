#!/usr/bin/env python3
"""Tests for translate-summary.py, with a stand-in for Claude (no API key needed).

    test-translate-summary.py
"""
import importlib.util
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("ts", os.path.join(here, "translate-summary.py"))
ts = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ts)

fails = 0
def check(cond, what):
    global fails
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        fails += 1

calls = []
def fake(items, language):
    """"FR(...)" around the words, the {placeholders} and [tags] kept."""
    calls.append([i["id"] for i in items])
    return {i["id"]: "FR(" + i["text"] + ")" for i in items}

source = {
    "gapMs": 250,
    "summary": "{measurements} {level} {audio}",
    "blocks": {
        "greeting.connected": ["Parrot connected.", "[excited] Hello, {node}!"],
        "measurements": "{peak}, {average}.",
        "value.hz": "{whole} point {tenth}",
        "braces": "a {{ b }}",
    },
}
doc, n = ts.translate_doc(source, None, "fr", fake)
check(n == 6, "every phrase translated (%d)" % n)
check(doc["summary"] == "FR({measurements} {level} {audio})", "the summary")
check(doc["blocks"]["greeting.connected"] == ["FR(Parrot connected.)", "FR([excited] Hello, {node}!)"], "a list stays a list")
check(doc["gapMs"] == 250 and doc["_language"] == "fr", "gapMs and the language")
check(doc["_translatedFrom"]["measurements"] == "{peak}, {average}.", "what it was translated from")

# Again, with one block changed and a hand edit to another: only the changed one goes
calls.clear()
doc["blocks"]["measurements"] = "Mesures : {peak}, {average}."
source2 = dict(source, blocks=dict(source["blocks"], **{"value.hz": "{whole} dot {tenth}"}))
doc2, n2 = ts.translate_doc(source2, doc, "fr", fake)
check(n2 == 1 and calls == [["value.hz#0"]], "only the changed block is translated again (%s)" % calls)
check(doc2["blocks"]["measurements"] == "Mesures : {peak}, {average}.", "the hand edit is kept")
check(doc2["blocks"]["value.hz"] == "FR({whole} dot {tenth})", "the changed block")
# A block that's gone from the English goes from the translation
source3 = dict(source2, blocks={k: v for k, v in source2["blocks"].items() if k != "braces"})
doc3, _ = ts.translate_doc(source3, doc2, "fr", fake)
check("braces" not in doc3["blocks"], "a block that's gone goes")
# --all
calls.clear()
_, n4 = ts.translate_doc(source3, doc3, "fr", fake, everything=True)
check(n4 == 5, "--all translates everything again (%d)" % n4)

# A translation that loses a placeholder or a tag is asked for again, then refused
tries = []
def lossy(items, language):
    tries.append(len(items))
    return {i["id"]: i["text"].replace("{node}", "").replace("[excited]", "") for i in items}
try:
    ts.translate_doc(source, None, "fr", lossy)
    check(False, "a lost placeholder is refused")
except ValueError as e:
    check("greeting.connected#1" in str(e) and tries == [6, 1], "a lost placeholder is asked for again, then refused (%s)" % e)
def fixed_second_time(items, language):
    tries.append(len(items))
    return {i["id"]: ("oops" if len(tries) == 1 and i["id"] == "measurements#0" else "FR(" + i["text"] + ")") for i in items}
tries.clear()
doc5, _ = ts.translate_doc(source, None, "fr", fixed_second_time)
check(tries == [6, 1] and doc5["blocks"]["measurements"] == "FR({peak}, {average}.)", "a bad answer the first time is asked for again")

check(ts.placeholders("a {{ {b} }} {pause:500}") == ["{b}", "{pause:500}"], "{{ and }} aren't placeholders")
check(ts.translation_path("/etc/parrot-summary.json", "fr") == "/etc/parrot-summary.fr.json", "where it goes")

check(ts.placeholders("Your {app?} node, {app_version}") == ["{app?}", "{app_version}"], "{app?} is a placeholder")
check(ts.check("Your {app?} node.", "Votre nœud {app}.") is not None, "losing the ? is refused")

# --existing: the translations next to the summary file
import tempfile
d = tempfile.mkdtemp()
for n in ("parrot-summary.json", "parrot-summary.fr.json", "parrot-summary.de.json",
          "parrot-summary.en.json", "parrot-summary.fr.json.tmp", "other.es.json", "parrot-summary.pt-br.json"):
    open(os.path.join(d, n), "w").close()
check(ts.existing_languages(os.path.join(d, "parrot-summary.json")) == ["de", "fr"],
      "--existing finds fr and de (%s)" % ts.existing_languages(os.path.join(d, "parrot-summary.json")))
check(ts.existing_languages(os.path.join(d, "none", "parrot-summary.json")) == [], "no folder: none")

print("translate-summary tests: %s" % ("all passed" if fails == 0 else "%d failed" % fails))
sys.exit(1 if fails else 0)
