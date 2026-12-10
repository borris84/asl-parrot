# The Caller's Language

The parrot can tell which language to speak to a caller in, and with what accent,
from their call sign: French for F6ABC, English with an Australian accent for
VK2ABC, French with a Quebec accent for VE2ABC. **For now this is only worked out
and logged.** Nothing is said in another language yet: that comes later (translated
summary files and ElevenLabs speaking them).

Turn it on in `/etc/asl-parrot.env`:

    AMP_PARROT_LANGUAGES_FILE=/usr/share/ampersand/asl-parrot/parrot-languages.json

Each call then logs a line like this one when it comes up:

    Caller language: 61057: N2DYI, United States (K): en, by its country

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
