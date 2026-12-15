# The Caller's Language

The parrot can speak to a caller in their own language, with their accent, from
their call sign: French for F6ABC, English with an Australian accent for VK2ABC,
French with a Quebec accent for VE2ABC. It takes three things:

1. `AMP_PARROT_LANGUAGES_FILE`, so that it knows each caller's language (below);
2. ElevenLabs (`AMP_TTS_ENGINE=ELEVENLABS`), which speaks the languages, with the
   same voice; Piper speaks only English;
3. a translation of your summary file for each language
   (`parrot-summary.fr.json` next to `parrot-summary.json`), which
   `asl-parrot-translate` makes for you (see [Translations](#translations)).

A caller whose language is missing any of them gets English. English speakers
(Australian, Scottish, Irish, Canadian...) get the English summary with the accent
tag in front of everything, and your level sound files (`AMP_PARROT_LEVEL_AUDIO_DIR`,
which are in English); callers in other languages hear the level in words instead.

Turn it on in `/etc/asl-parrot.env`:

    AMP_PARROT_LANGUAGES_FILE=/usr/share/ampersand/asl-parrot/parrot-languages.json

Each call then logs a line like these when it comes up:

    Caller language: 61057: N2DYI, United States (K): en, by its country
    Caller language: 1003: HS1ABC, Thailand (HS): th, by its country
    Caller language: 1003 gets en (ElevenLabs (eleven_v4_turbo) doesn't speak th)

You can also ask about any node or call sign without a call:

    $ asl-parrot-rx language 2000
    2000: F6ABC, France (F): fr, by its country
    $ asl-parrot-rx language VE2XYZ
    VE2XYZ: Canada (VE): fr [Quebec French accent], by prefix VE2

Without the setting nothing is looked up or fetched.

## What the speech can say

A caller is only spoken to in a language that the speech can say. Anyone else gets
English (without the accent tag):

* **ElevenLabs** (`AMP_TTS_ENGINE=ELEVENLABS`): the parrot asks ElevenLabs which
  languages `AMP_ELEVENLABS_MODEL` speaks when it starts, and again once a day. 
  Until it has an answer (or if ElevenLabs can't be reached, or refuses the key) 
  everyone gets English; it asks again every 10 minutes. The log says what it got:

      Speech languages: ElevenLabs (eleven_v4_turbo) speaks 32 (ar, bg, cs, da, de, ...)

* **Piper**: English only, and the accent tags are left out (Piper would read them
  out).

`asl-parrot-rx language` (with nothing after it) shows the list, and a caller that
falls back says why:

    $ asl-parrot-rx language HS1ABC
    HS1ABC: Thailand (HS): th, by its country; spoken to in en (ElevenLabs (eleven_v4_turbo) doesn't speak th)

## Where it comes from

1. **The node's call sign** is in AllStarLink's list of nodes. The parrot fetches it
   once a day and keeps it in `AMP_ASTDB_FILE` (default `/var/lib/asl-parrot/astdb.txt`)
   from `AMP_ASTDB_URL` (default `https://allmondb.allstarlink.org/`). App users give
   their call sign themselves.
2. **The call sign's country** is in AD1C's country file (`cty.dat`,
   https://www.country-files.com/), the one that contest loggers use. It knows the
   prefixes (W, K, N and AA-AL are the US; KP4 is Puerto Rico; 2E, G and M are England;
   GM, MM and 2M are Scotland; 9H is Malta) and the call signs that don't go by their
   prefix. Portable calls are understood: F/N2DYI is France, N2DYI/KH6 is Hawaii, and
   N2DYI/P and N2DYI/4 are the US. The parrot fetches it once a week and keeps it in
   `AMP_CTY_FILE` (default `/var/lib/asl-parrot/cty.dat`) from `AMP_CTY_URL` (default
   `https://www.country-files.com/cty/cty.dat`).
3. **The language** is from the table, `parrot-languages.json`.

A URL of `OFF` means the file isn't fetched, and the one that is there is used. Until
a file has been fetched (a few seconds after the start), callers get the default.

A download that fails is tried again after a minute, then twice as long each time
(up to an hour for the node list, six hours for the country file), and the log says
why. A download that isn't the file never replaces the one that's there.

**country-files.com turns some servers away** (data-center addresses, ex: Linode),
sending a web page instead of the file. The log then says:

    Country file not fetched: not a country file (text/html: <!DOCTYPE html> ...); again in 1 min

Download it on another computer and copy it to the parrot; it changes about once a
month, so a copy is good for a long time:

    curl -fsSL -o cty.dat https://www.country-files.com/cty/cty.dat
    scp cty.dat root@<parrot>:/var/lib/asl-parrot/cty.dat
    # on the parrot: chown asl-parrot: /var/lib/asl-parrot/cty.dat; systemctl restart asl-parrot

and set `AMP_CTY_URL=OFF` so that it stops trying (or point it at a copy you keep
somewhere it can reach). A saved file that isn't a country file is in the log when
the parrot starts (`Country file: /var/lib/asl-parrot/cty.dat isn't a country file`).

## The table

    {
      "default": "en",
      "countries": { "France": "fr", "Australia": "en [Australian accent]", ... },
      "prefixes": { "VE2": "fr [Quebec French accent]", ... },
      "calls": { "N2DYI": "en" },
      "nodes": { "506320": "en" }
    }

A setting is a language (ISO 639-1: `en`, `fr`, `de`, `es`...), then, if wanted, a tag
that goes in front of everything said to that caller (an accent, in square brackets as
ElevenLabs takes it). What decides, first to last:

| | |
|---|---|
| `nodes` | A node number. |
| `calls` | A call sign (with or without /P and the like). |
| `prefixes` | The longest one that the call sign starts with. The table has Quebec's (VE2, VA2...): Canada is one country in the country file. |
| `countries` | The country's name as the country file has it ("United States", "Scotland", "Puerto Rico", "Fed. Rep. of Germany"), or its main prefix there ("K", "GM", "KP4", "DL"). |
| `default` | Anyone else, and callers whose call sign or country isn't known. |

The table that comes with the parrot has every country in the country file. Where a
country has several official languages it has the one that most of its callers would
expect, which you may want to change: Belgium is Dutch (`nl`), Switzerland German,
Luxembourg French, and the countries where English is official (India, Malta, the
Philippines, Kenya...) are English with their accent.

The installer puts it in `/usr/share/ampersand/asl-parrot/`, where an update replaces
it. To change it, copy it to `/etc/parrot-languages.json`, edit that, and set
`AMP_PARROT_LANGUAGES_FILE` to it. It is read again whenever it is saved. If there is a
mistake in it the parrot logs what it is, and keeps using the last good version.

## Translations

What the parrot says comes from the summary file (`AMP_PARROT_SUMMARY_FILE`, see
[parrot-summary.md](parrot-summary.md)). For another language it uses the file of
the same name with the language in it: `/etc/parrot-summary.fr.json` for French
when the summary file is `/etc/parrot-summary.json`. A translation has to have
every block that the English has, the built-in ones too (the greeting, the levels,
and the words inside the numbers: `value.db.negative` is "minus {n}db"); one that
doesn't isn't used, and the log says what's missing:

    Parrot summary (de): parrot-summary.de.json doesn't have greeting.ready, value.hz
    Parrot summary (de): callers who speak it get English

`asl-parrot-rx summary translations` shows the translations and whether each one
is whole.

### Making them

`asl-parrot-translate` translates everything the parrot says (your summary file and
the built-in wording, as `asl-parrot-rx summary json` prints it) with Claude, and
writes the translations next to the summary file:

    $ sudo asl-parrot-translate fr de es
    fr: /etc/parrot-summary.fr.json (... phrases translated)
    de: /etc/parrot-summary.de.json (... phrases translated)
    es: /etc/parrot-summary.es.json (... phrases translated)

It needs the Anthropic Python SDK and an API key (`ANTHROPIC_API_KEY`, or an
`ant auth login` profile). Debian won't let pip install into the system's Python,
so use a virtual environment:

    python3 -m venv ~/anthropic && ~/anthropic/bin/pip install anthropic
    sudo ANTHROPIC_API_KEY=... ~/anthropic/bin/python /usr/bin/asl-parrot-translate fr

Or make them on another computer: save what `asl-parrot-rx summary json` prints,
and run it there with `--source` that file and `--summary` where to put them
(`--summary ./parrot-summary.json` writes `./parrot-summary.fr.json`), then copy
them to the parrot.

After an update that adds wording to the parrot (new blocks), or after you change
your summary file, the translations aren't whole until they are made again
(callers who speak them get English until then). `--existing` does every language
that already has a translation, in one go, and only the blocks that are new or
changed are sent to Claude:

    $ sudo asl-parrot-translate --existing
    Translations there are: de, es, fr, ja
    de: /etc/parrot-summary.de.json (5 phrases translated)
    ...

Languages can be named with it too (`--existing it` adds Italian). If one of them 
fails, the others are still done, and it says which to run again.

Each phrase keeps its `{placeholders}` and `[tags]` (checked: a translation that
loses one is asked for again, and then refused), and the variations of a block
stay variations. **Read what it wrote** before you use it; change anything you
like. The translation remembers what each block was translated from: run it
again after you change the English, and only the blocks that changed are
translated again, keeping your changes to the others (`--all` does them all).
The parrot reads a translation again when it is saved, like the summary file.

### What is sent

Speech in another language goes to ElevenLabs with `language_code` (ex: `fr`),
in the same voice. A model that doesn't take `language_code` gets the text
without it (it is in the language anyway), and the log says so once. If
ElevenLabs can't be reached, Piper says the English instead.

Only the parrot's greeting, the summary of a recording and the blocks of the
summary file (DTMF 5's version, DTMF 6's echo and "Back to the parrot.") are
translated; other announcements (the listen channel's prompt, the session limit's
goodbye) are in English.
