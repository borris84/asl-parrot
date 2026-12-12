#!/usr/bin/env python3
"""Makes the parrot's summary file in other languages, with Claude.

    asl-parrot-translate [options] <language> [<language> ...]
    asl-parrot-translate [options] --existing


(translate-summary.py in the source; the release installs it as asl-parrot-translate.)

<language> is ISO 639-1 (fr, de, es, ja...). For each one it writes
parrot-summary.<language>.json next to the summary file (/etc/parrot-summary.json
by default; --summary), which the parrot uses for callers who speak it (see
docs/parrot-languages.md).

What is translated is everything the parrot says in English: the built-in wording
with your summary file on top, as "asl-parrot-rx summary json" prints it (run here
by default, or --source a file of it). Every block is translated, so that the
translation is whole (the parrot doesn't use one that isn't).

A translation remembers what each block was translated from ("_translatedFrom"):
run it again after changing the English and only the blocks that changed are
translated again. Your own changes to the other blocks are kept. Check what it
wrote before you use it.

Needs the Anthropic Python SDK (pip install anthropic) and an API key
(ANTHROPIC_API_KEY, or an "ant auth login" profile).

Options:
    --existing         Every language that has a translation already (the
                       parrot-summary.<language>.json files next to the summary
                       file), and any others named: after changing the English
                       (or an update that adds wording), this brings them all
                       up to date in one go
    --summary <file>   The English summary file (default /etc/parrot-summary.json):
                       the translations go next to it
    --source <file>    What "summary json" printed (default: asl-parrot-rx summary json)
    --model <id>       Claude model (default claude-opus-5-5)
    --all              Translate every block again, not only the ones that changed
"""
import json
import os
import re
import subprocess
import sys

MODEL = "claude-opus-5-5"

LANGUAGE_NAMES = {
    "ar": "Arabic", "bg": "Bulgarian", "bn": "Bengali", "bs": "Bosnian", "ca": "Catalan",
    "cs": "Czech", "da": "Danish", "de": "German", "el": "Greek", "en": "English",
    "es": "Spanish", "et": "Estonian", "fa": "Persian", "fi": "Finnish", "fil": "Filipino",
    "fr": "French", "he": "Hebrew", "hi": "Hindi", "hr": "Croatian", "hu": "Hungarian",
    "hy": "Armenian", "id": "Indonesian", "is": "Icelandic", "it": "Italian", "ja": "Japanese",
    "ka": "Georgian", "kk": "Kazakh", "ko": "Korean", "lt": "Lithuanian", "lv": "Latvian",
    "mk": "Macedonian", "ms": "Malay", "nl": "Dutch", "no": "Norwegian", "pl": "Polish",
    "pt": "Portuguese", "ro": "Romanian", "ru": "Russian", "sk": "Slovak", "sl": "Slovenian",
    "sq": "Albanian", "sr": "Serbian", "sv": "Swedish", "sw": "Swahili", "ta": "Tamil",
    "th": "Thai", "tr": "Turkish", "uk": "Ukrainian", "ur": "Urdu", "vi": "Vietnamese",
    "zh": "Chinese (Mandarin)",
}

INSTRUCTIONS = """You translate the phrases of an amateur radio "parrot": a test service \
that ham radio operators call over AllStarLink. It greets them, records what they say, \
tells them how their audio sounded and plays it back. Everything is spoken aloud by a \
text-to-speech voice to a radio operator, so write natural, short, spoken {language}, \
the way a friendly operator who speaks it would say it on the air.

Rules:
- Keep every {{placeholder}} in curly braces exactly as it is (same spelling, not \
translated), the same number of times; move it to where it belongs in the sentence. \
{{audio}} is where the recording plays, {{pause:500}} is a pause, {{node}} is a node number \
read a digit at a time, {{app}} is the name of the software a node runs ("ASL3", \
"HamVoIP") and {{app_version}} its version, other names are blocks or values filled in \
later. A name ending in ? ({{app?}}) is one that may be left out: keep the ?, and write \
the sentence so that it reads well with or without it ("Your {{app?}} node" is "Your \
ASL3 node" or "Your node").
- Keep every [tag] in square brackets exactly as it is, in English, in the same place \
in the phrase (they tell the voice how to speak: [excited], [Australian accent]...).
- "{{{{" and "}}}}" are literal braces: keep them.
- Blocks named value.* are the words inside numbers: {{n}} is a number, {{whole}} and \
{{tenth}} are the two parts of a decimal number ("{{whole}} point {{tenth}}" is 141.3, read \
aloud). "db" is decibels: write it the way it should be said in {language}.
- Use the terms that radio amateurs who speak {language} use: many keep the English \
"PL tone", "DCS", "CODEC", "node" or "AllStarLink"; keep a term in English if they do.
- A phrase may be empty or only a placeholder: translate what there is.
- Keep the meaning and the tone (jokes, a warning, encouragement); don't add anything.

The phrases are in JSON, each with an id and the block it belongs to. Answer with the \
translation of every phrase, by its id."""


def placeholders(text):
    """The {names} in a phrase (not {{ or }}), sorted."""
    t = text.replace("{{", "").replace("}}", "")
    return sorted(re.findall(r"\{[^{}]*\}", t))


def tags(text):
    return sorted(re.findall(r"\[[^\[\]]*\]", text))


def phrases(value):
    return value if isinstance(value, list) else [value]


def blocks_of(doc):
    """The summary and the blocks of a summary file, as {name: value}."""
    b = dict(doc.get("blocks", {}))
    if "summary" in doc:
        b["summary"] = doc["summary"]
    return b


def check(src, dst):
    """Why a translation of a phrase can't be used, or None."""
    if placeholders(src) != placeholders(dst):
        return "the {placeholders} aren't the same: %s, %s" % (placeholders(src), placeholders(dst))
    if tags(src) != tags(dst):
        return "the [tags] aren't the same: %s, %s" % (tags(src), tags(dst))
    if src.strip() and not dst.strip():
        return "it's empty"
    return None


def translate_doc(source, old, language, translate, everything=False):
    """The translation of a summary file (source, as "summary json" prints it).

    old: the translation there is (or None): blocks whose English hasn't changed
    are kept from it. translate(items, language) -> {id: text}, for items
    [{"id", "block", "text"}]. Returns (the new translation, how many phrases
    were translated).
    """
    src = blocks_of(source)
    old_blocks = blocks_of(old) if old else {}
    old_from = (old or {}).get("_translatedFrom", {})
    out = {}
    todo = []
    for name, value in src.items():
        if not everything and name in old_blocks and old_from.get(name) == value:
            out[name] = old_blocks[name]
            continue
        for i, p in enumerate(phrases(value)):
            todo.append({"id": "%s#%d" % (name, i), "block": name, "text": p})
    done = {}
    for attempt in range(2):
        need = [t for t in todo if t["id"] not in done]
        if not need:
            break
        got = translate(need, language) if need else {}
        for t in need:
            text = got.get(t["id"])
            if text is not None and check(t["text"], text) is None:
                done[t["id"]] = text
    bad = [t for t in todo if t["id"] not in done]
    if bad:
        raise ValueError("these weren't translated right: " + "; ".join(
            "%s (%s)" % (t["id"], "no answer" if t["id"] not in got else check(t["text"], got[t["id"]]))
            for t in bad))
    for name, value in src.items():
        if name in out:
            continue
        tr = [done["%s#%d" % (name, i)] for i in range(len(phrases(value)))]
        out[name] = tr if isinstance(value, list) else tr[0]
    doc = {
        "_comment": "The parrot's summary in %s, translated from the English by "
                    "asl-parrot-translate: check it. Run it again after changing the English; "
                    "your own changes to blocks whose English hasn't changed are kept."
                    % LANGUAGE_NAMES.get(language, language),
        "_language": language,
        "_translatedFrom": src,
        "gapMs": source.get("gapMs", 0),
        "summary": out.pop("summary"),
        "blocks": dict(sorted(out.items())),
    }
    return doc, len(todo)


def claude_translator(model):
    import anthropic
    client = anthropic.Anthropic()

    def translate(items, language):
        name = LANGUAGE_NAMES.get(language, "the language whose ISO 639-1 code is " + language)
        # (streamed: the answer for a whole summary can be long)
        with client.beta.messages.stream(
            model=model,
            max_tokens=64000,
            betas=["server-side-fallback-2026-07-01"],
            fallbacks="default",
            system=INSTRUCTIONS.format(language=name),
            messages=[{"role": "user", "content": json.dumps(items, ensure_ascii=False, indent=1)}],
            output_config={"format": {"type": "json_schema", "schema": {
                "type": "object",
                "properties": {"translations": {"type": "array", "items": {
                    "type": "object",
                    "properties": {"id": {"type": "string"}, "text": {"type": "string"}},
                    "required": ["id", "text"],
                    "additionalProperties": False}}},
                "required": ["translations"],
                "additionalProperties": False}}},
        ) as stream:
            response = stream.get_final_message()
        if response.stop_reason == "refusal":
            raise RuntimeError("Claude declined to translate this")
        if response.stop_reason == "max_tokens":
            raise RuntimeError("the answer was cut off (too many phrases at once)")
        text = next(b.text for b in response.content if b.type == "text")
        return {t["id"]: t["text"] for t in json.loads(text)["translations"]}

    return translate


def translation_path(summary, language):
    stem, ext = os.path.splitext(summary)
    return "%s.%s%s" % (stem, language, ext)


def existing_languages(summary):
    """The languages that have a translation next to the summary file, sorted."""
    stem, ext = os.path.splitext(summary)
    folder = os.path.dirname(stem) or "."
    base = os.path.basename(stem)
    found = []
    try:
        names = os.listdir(folder)
    except OSError:
        return []
    for n in names:
        m = re.fullmatch(re.escape(base) + r"\.([a-z]{2,3})" + re.escape(ext), n)
        if m and m.group(1) != "en":
            found.append(m.group(1))
    return sorted(found)


def main(argv):
    summary = "/etc/parrot-summary.json"
    source_file = None
    model = MODEL
    everything = False
    existing = False
    languages = []
    args = list(argv)
    while args:
        a = args.pop(0)
        if a in ("-h", "--help"):
            print(__doc__)
            return 0
        elif a == "--summary":
            summary = args.pop(0)
        elif a == "--source":
            source_file = args.pop(0)
        elif a == "--model":
            model = args.pop(0)
        elif a == "--all":
            everything = True
        elif a == "--existing":
            existing = True
        elif a.startswith("-"):
            print("Unknown option " + a, file=sys.stderr)
            return 2
        else:
            languages.append(a.lower())
    if existing:
        have = existing_languages(summary)
        if not have and not languages:
            print("There are no translations next to %s (parrot-summary.<language>.json)" % summary,
                  file=sys.stderr)
            return 1
        print("Translations there are: %s" % (", ".join(have) or "none"))
        languages = sorted(set(languages) | set(have))
    if not languages:
        print(__doc__)
        return 2
    bad = [l for l in languages if not re.fullmatch(r"[a-z]{2,3}", l) or l == "en"]
    if bad:
        print("Not a language to translate into (ISO 639-1, not en): " + ", ".join(bad), file=sys.stderr)
        return 2

    if source_file:
        with open(source_file) as f:
            source = json.load(f)
    else:
        try:
            out = subprocess.run(["asl-parrot-rx", "summary", "json"], capture_output=True,
                                 text=True, check=True).stdout
            source = json.loads(out)
        except (OSError, subprocess.CalledProcessError, ValueError) as e:
            print("Couldn't get the summary from the parrot (asl-parrot-rx summary json): %s\n"
                  "Use --source with a file of what it prints." % e, file=sys.stderr)
            return 1

    translate = claude_translator(model)
    failed = []
    for language in languages:
        path = translation_path(summary, language)
        old = None
        if os.path.exists(path):
            with open(path) as f:
                old = json.load(f)
        try:
            doc, n = translate_doc(source, old, language, translate, everything)
        except Exception as e:
            # (the others are still done)
            print("%s: %s" % (language, e), file=sys.stderr)
            failed.append(language)
            continue
        tmp = path + ".tmp"
        with open(tmp, "w") as f:
            json.dump(doc, f, ensure_ascii=False, indent=2)
            f.write("\n")
        os.replace(tmp, path)
        print("%s: %s (%d phrase%s translated)" % (language, path, n, "" if n == 1 else "s"))
    if failed:
        print("Not done: %s (run it again for them)" % ", ".join(failed), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
