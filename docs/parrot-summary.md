# Customizing What The Parrot Says

After a caller stops talking the parrot says something about the recording and
then plays the recording back. All of that can be changed with a small JSON file:
the words, the order, where the recording goes, and a list of phrases to pick
from at random so that it sounds less like a machine. The file is named in
`AMP_PARROT_SUMMARY_FILE` (`/etc/asl-parrot.env`). It is read again whenever it 
is saved, so you can try things without restarting the parrot. If there is a 
mistake in it the parrot logs what it is, and keeps using the last good version 
(or the built-in wording). `etc/parrot-summary.example.json` is a full example.

Without a file the parrot says, for example, "Peak is minus 12db, Average is
minus 17db. Level is good." and plays the recording back. (It no longer says
"Playback" first, unless you ask for it as shown below.)

## The file

    {
      "gapMs": 0,
      "summary": "{measurements} {level} {tone} {audio}",
      "blocks": {
        "level.high": [ "Your audio level is a little high.", "Yeah, that's definitely high." ],
        "level.veryHigh": [ "OOF! That's way too loud." ],
        "hello": "Okay, let's take a look."
      }
    }

* `summary` is what is said, in order. This is the one to change to rearrange 
  things. It can also be a list, and one of them is picked each time.
* `blocks` are the pieces that the summary is made of. Each is a phrase, or a list
  of phrases to pick one from (never the same one twice in a row). A phrase can 
  use other blocks and the values below. You can change the built-in blocks or add
  your own.
* `gapMs` is the pause between the speech and the recording (default 0: none). The speech itself has no quiet at its ends: that is cut off
  (`AMP_TTS_TRIM`).

## What can go in a phrase

Anything in `{braces}` is replaced:

| Name | What it is |
|---|---|
| `{audio}` | **The caller's recording is played here.** If the summary doesn't have it, it's played at the end. It starts where the sound starts (anything above -46 dBFS), except at level 1 (very low), where all of the transmission is played: what there is may be too quiet to count as sound, noise with nothing on it, and the caller hears that. |
| `{pause}`, `{pause:1500}` | A pause: `gapMs`, or that many milliseconds. |
| `{level}` | A phrase for how loud it was. With six thresholds (the default for `AMP_PARROT_LEVEL_MEASURE=DBFS_AVERAGE`: -16,-19,-22,-30,-39,-59) from the blocks `level.wayTooHigh`, `level.criticallyHigh`, `level.high`, `level.good`, `level.low` and `level.veryLow`; below the last threshold only `level.nothing` ("Sorry, I didn't hear anything.") is said, instead of the whole summary, and the recording isn't played. With four thresholds (the default for `DBFS_PEAK`: -2,-5,-9,-12) from `level.veryHigh`, `level.high`, `level.good`, `level.low` and `level.veryLow`. |
| `{level_audio}` | A sound file for the level, picked at random from `AMP_PARROT_LEVEL_AUDIO_DIR/<n>/*.s48` (n: 0 nothing heard, 1 very low, 2 low, 3 good, 4 high, 5 critically high (and very high on the five-level scale), 6 way, way too high). Without the setting, or with no files for that level, it says `{level}` instead. When nothing was heard, a level 0 file is played instead of `level.nothing`. |
| `{measurements}` | "Peak is minus 12db, Average is minus 17db." Made of `{peak}` and `{average}`, which can be used alone. |
| `{tone}` | The PL tone and DCS code report, if there was one. Made of `{pl}` and `{dcs}`. |
| any block | The block of that name. |
| `{peak_db}`, `{average_db}` | "minus 12db", "less than minus 40db", "0db" |
| `{level_name}` | "very high", "high", "good", "low", "very low" |
| `{pl_hz}`, `{pl_db}` | The PL tone's frequency ("100 point 0") and level |
| `{dcs_code}`, `{dcs_inverted}`, `{dcs_db}` | The DCS code ("0 2 3"), ", inverted" or nothing, and its level |
| `{node}` | The caller's node number, a digit at a time ("6 1 0 5 7") |
| `{app}` | The software that the caller's node runs: "ASL3", "HamVoIP", "Ampersand" (see [What the node runs](#what-the-node-runs)) |
| `{app_version}` | The version that the node reports, as it reports it ("3.10.9", "hamvoip 1.7.1 01/22/2022") |
| `{{` and `}}` | A `{` or `}` in the text |

The words in these values are blocks too, so they can be changed (or translated:
see [parrot-languages.md](parrot-languages.md)). Only the first phrase of each is used:

| Block | Built-in | Used for |
|---|---|---|
| `value.db.negative` | "minus {n}db" | the levels (`{n}`: 12) |
| `value.db.zero` | "0db" | |
| `value.db.below` | "less than minus {n}db" | a level below -40 dB |
| `value.hz` | "{whole} point {tenth}" | `{pl_hz}` |
| `value.dcsInverted` | ", inverted" | `{dcs_inverted}` |
| `value.level.veryHigh` ... `value.level.nothing` | "very high" ... | `{level_name}` |
| `value.codec.slin16`, `.ulaw`, `.slin8`, `.slin48`, `.g722`, `.g726`, `.gsm`, `.opus` | "16K linear", "8K mew law"... | `{codec}` |

A phrase that uses something there isn't (like `{pl_hz}` when there was no PL
tone) says nothing at all, so a block can be left out when it doesn't apply. 
With a `?` (`{app?}`, `{node?}`) a value that isn't there is just left out, and 
the rest of the phrase is still said: "Your {app?} node is registered." is "Your
ASL3 node is registered." or "Your node is registered." A 
block that isn't in the summary is never said: that's how the word "playback" can 
be put back if you want it:

    { "blocks": { "playback": "Here's what you sounded like." },
      "summary": "{measurements} {level} {tone} {playback} {audio}" }

## Examples

The level report first, then the recording, then the numbers, and a tone report 
before anything:

    { "summary": "{tone} {level} {audio} {measurements}" }

The recording first, a second of quiet, then everything else:

    { "summary": "{audio}{pause:1000}{level} {measurements} {tone}" }

Different ways of saying how loud it was:

    { "blocks": {
        "level.veryHigh": [ "OOF! That's way too loud.", "Whoa, way too hot." ],
        "level.high": [ "Your audio level is a little high.", "Yeah, that's definitely high." ],
        "level.good": [ "That sounds about right.", "Nice. Good level." ],
        "level.low": [ "A little quiet. Maybe turn it up a bit." ],
        "level.veryLow": [ "I can barely hear you. That's very low." ] } }

## The greeting

What the parrot says when a call comes up is in the same file. These are the
built-in blocks:

| Block | Built-in wording |
|---|---|
| `greeting.connected` | "Parrot connected. Stand by." (said first, as soon as the call is up) |
| `greeting` | `{greeting.status} {greeting.codec} {greeting.ready}` (said once the network test is done) |
| `greeting.unregistered` | "Node is unregistered." |
| `greeting.ping` | "Network test succeeded. Ping time {ping_ms} milliseconds." (or `AMP_PARROT_PING_TEXT`) |
| `greeting.unreachable` | "Your node is unreachable." |
| `greeting.testFailed` | "Network test could not be completed." (the node's address couldn't be looked up in ASL's DNS, or the test took more than 5 seconds) |
| `greeting.appAuthenticated` | "App user authenticated." |
| `greeting.appNotAuthenticated` | "App user not authenticated." |
| `greeting.codec` | "CODEC is {codec}." (`{codec}`: "16K linear", "8K mew law", "G 722", "Opus", ...) |
| `greeting.ready` | "Ready to record." |
| `version` | "Your {app?} node reports version {app_version}." (DTMF 5) |
| `version.unknown` | "Your node isn't reporting its version to AllStarLink." (DTMF 5, when it isn't) |
| `echo` | "Real time echo mode." (DTMF 6: then the echo starts) |
| `parrot.back` | "Back to the parrot." (DTMF 6 again, or DTMF 0 out of the listen channel when `AMP_PARROT_LISTEN_EXIT_PROMPT` isn't set) |

`{greeting.status}` is whichever one of `greeting.unregistered`, `greeting.ping`,
`greeting.unreachable`, `greeting.testFailed`, `greeting.appAuthenticated` or 
`greeting.appNotAuthenticated` applies to the caller (or nothing, when there is no
network test: without `AMP_NET_TEST_BIND_ADDR4`). The network test pokes the node 
up to three times, so one lost packet doesn't make it unreachable. `{node}` 
works here too. A block set to `""` says nothing, and if `greeting.connected` 
or `greeting` says nothing the parrot goes straight on (and if `echo` says
nothing, the echo starts at once). (Pauses and
`{audio}` don't do anything in the greeting.)

Some ways to vary it:

    { "blocks": {
        "greeting.connected": [ "Parrot connected. Stand by.", "Hello! One moment.",
                                "You've reached the parrot. Hang on a second." ],
        "greeting.unregistered": [ "Node is unregistered.",
                                   "Heads up: your node isn't registered.",
                                   "Node {node} is not registered with AllStarLink." ],
        "greeting.ping": [ "Ping from Dallas, Texas is {ping_ms} milliseconds.",
                           "Round trip to Dallas: {ping_ms} milliseconds." ],
        "greeting.ready": [ "Ready to record.", "Go ahead.", "Whenever you're ready." ] } }

Keys that start with `_` are ignored, so a file can carry a comment
(`"_comment": "..."`). `asl-parrot-rx summary json` prints everything the parrot
says: the built-in wording with your file on top.

Your own blocks can go in it too, and the order can change. This one says hello
with the caller's node number, then the result, and leaves out the CODEC:

    { "blocks": {
        "greeting": "{hi} {greeting.status} {greeting.ready}",
        "hi": [ "Hi, {node}.", "Welcome, {node}." ] } }

(`{node}` is said a digit at a time. When it isn't known, "Hi, {node}." says 
nothing, so the greeting still works for app users.)

A block with several phrases picks one at random each time, never the same one
twice in a row, so a list of two alternates. Phrases can use other blocks that 
are themselves lists, so the variations multiply:

    { "blocks": {
        "greeting.ready": "{go} {when}",
        "go": [ "Go ahead.", "Okay.", "All set." ],
        "when": [ "Talk when you're ready.", "I'm listening.", "" ] } }

## What the node runs

With the network test (`AMP_NET_TEST_BIND_ADDR4`), the parrot also asks the 
AllStarLink stats what a registered caller's node reports (never for app users: 
an app has no stats, and DTMF 5 does nothing for them): the version of the 
software that it runs. `{app}` is its name and `{app_version}` the version, in 
the greeting and in what DTMF 5 says (`version`). When the node isn't registered,
isn't reporting to the stats (nothing in the last 15 minutes), sends no version, 
or the stats don't answer in 2.5 seconds, they aren't there: a phrase with `{app}`
says nothing, and `{app?}` is left out. Each call logs what it got:

    Node 506314 reports version 3.10.9 to the stats server
    Node 506320 version not known: its stats are 4000 min old

For example, so that the name is said when it is known and nothing is made of it
when it isn't:

    { "blocks": {
        "greeting.ping": [ "Your {app?} node is registered. Ping time {ping_ms} milliseconds.",
                           "Your {app?} node {node} is registered and reachable." ],
        "greeting.unreachable": "Your {app?} node is registered, but unreachable.",
        "version": "Your {app?} node reports version {app_version}." } }

Or a phrase of its own that is only said when the name is known:

    { "blocks": {
        "greeting": "{greeting.status} {app.said} {greeting.codec} {greeting.ready}",
        "app.said": [ "Running {app}, I see.", "Nice, an {app} node." ] } }

Which software a version is comes from rules, tried in order: a regular expression
for the version, and the name to say. These are built in:

| Version | `{app}` |
|---|---|
| starts with `hamvoip` ("hamvoip-1.7.1-01/22/2022") | HamVoIP |
| starts with `amp-hub-`, `amp-server-`, `amp-win-`, `amp-mac-` or `asl-parrot-` ("amp-server-2026.12.28"), or only a release, like 2026.12.16 | Ampersand |
| 3.x.y ("3.10.9": app_rpt's version in ASL3) | ASL3 |

Others go in the file, under `apps`, and are tried first (so they can also change
how a built-in one is said):

    { "apps": [
        { "match": "^qso1", "name": "QSO1" },
        { "match": "^hamvoip", "name": "Ham VoIP" } ] }

A version that no rule knows has no `{app}`, but `{app_version}` is still there 
(DTMF 5 says it). The log line above shows what each node sends. The rules aren't
translated: the names are said as they are, in every language.

To turn the question off: `AMP_PARROT_STATS_API_URL=OFF` (it is 
`https://api.allstarlink.org/v1/stats/` by default; the node number goes at the
end).

## How long it waits before it speaks

Some radios need a moment to key up and lose the first words of whatever is 
sent. The parrot waits `AMP_PARROT_SPEAK_DELAY_MS` milliseconds (default 500) 
after it starts transmitting before it says (or plays) anything. This applies to 
the greeting and the summary alike. If the first words of the parrot's reply 
are being cut off, make it longer.

Everything that is said after a recording is made before any of it is played, so
the transmission is one continuous stretch even when speech and the recording
are mixed in any order (a radio would unkey in a gap).

## A sound for the level, then the recording, then the numbers

With `AMP_PARROT_LEVEL_AUDIO_DIR` set and this summary:

    { "summary": "{level_audio} {audio} {measurements} {tone}" }

the parrot plays one of the level's sound files, the caller's recording straight
after it, and then the peak, the average and the tone report. Each piece goes out
as soon as it is ready: the speech is asked for when the sound file starts, so it
is made (by ElevenLabs or Piper) while the sound file and the recording play, and
it follows the recording with no gap. (If the speech were ever slower than that,
the parrot keeps transmitting quietly until it comes.) The speech has the quiet
at its ends cut off (`AMP_TTS_TRIM`).

For a half-second pause between the recording and the numbers:

    { "summary": "{level_audio} {audio}{pause:500} {measurements} {tone}" }

ElevenLabs' voice can be made faster or slower with `AMP_ELEVENLABS_SPEED`
(0.7 to 1.2, in `/etc/asl-parrot.env`).

## What ElevenLabs is paid for

Speech from ElevenLabs is kept on disk (`/var/cache/asl-parrot`, up to 1 GB), so the
same words are paid for only once, also after a restart. It is asked for a sentence or
a clause (up to a comma) at a time, and the pieces are joined with a short pause:
"Peak is minus 8db," and "Average is minus 23db." are each paid for once, whatever
numbers they come with, and so are the greeting's sentences ("Parrot connected.",
"CODEC is Opus.", "I'm listening."). In two days of a busy parrot this would have
cut what was paid for by about 89%. The log says where each phrase came from:

    TTS from ElevenLabs (3 pieces, 2 said before): -27.1 LUFS, +4.1 dB to -23.0 LUFS

`AMP_TTS_PIECES=SENTENCES` cuts only at the end of sentences, and `OFF` asks for the
whole text at once (the voice flows best across it, but each new combination of
numbers is paid for). `AMP_TTS_CACHE_DIR` and `AMP_TTS_CACHE_MB` set where the speech
is kept and the most it may take (see `/etc/asl-parrot.env`). Changing the voice, the
model or the speed asks for everything again; the old pieces are deleted as room is
needed.
