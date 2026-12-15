This repo builds the ASL Parrot which is based on 
the [Ampersand Linking Project](https://github.com/Ampersand-ASL)
by [Bruce MacKinnon KC1FSZ](https://www.qrz.com/db/KC1FSZ).

This parrot was inspired
by the famous [Texas 55553 Parrot](https://mackinnon.info/ampersand/parrot-55553-notes) created by Patrick N2DYI.

> [!IMPORTANT]
> **To install this fork** (with the features in its CHANGELOG), on Debian 13 (amd64 or
> arm64) run:
>
>     curl -fsSL https://borris84.github.io/ampersand/install.sh | sudo bash
>
> It asks what to install and the few settings needed, and installs it as a service.
> Run it again to upgrade. See <https://borris84.github.io/ampersand/>.

> [!Important]
>
> If you are looking for install instructions [start here](docs/parrot-deploy.md).

# Capabilities

* Basic record/playback.
* Announces the peak and average audio level in dB.
* Does not require authentication/registration to use.
* Will make an announcement if the calling node is not 
registered in the ASL database (inferred from result of DNS lookup
to nnnnn.nodes.allstarlink.org)
* Will make an announcement if the calling node is unreachable
from the public internet (i.e. if your firewall isn't configured
properly).
* Supports a network testing API (ASL internal use only) that can 
provide the results of the network test for an arbitrary node.
* DTMF 1 generates an audio sweep pattern that is used for 
testing/characterizing audio hardware. The sweep is preceded 
by an FSK signal for synchronizing test devices. It steps 100 Hz 
every 100ms up to 4 kHz (8K CODECs), 8 kHz (16K CODECs) or 20 kHz 
(48K CODECs such as Opus).
* DTMF 2 generates a fixed 440 Hz tone, 0.5 amplitude, 5 seconds. 
* DTMF 3 generate 5 seconds of white noise.
* DTMF 4 starts a calibration tone: a steady 1 kHz sine at -16 dBFS (its peak), for
setting the deviation of a radio's transmitter, or checking a receiver. DTMF 4 again
stops it, and it stops by itself after a minute. It fades in and out over 10 ms, so
it starts and stops without a click. `AMP_PARROT_CAL_TONE_HZ`, `AMP_PARROT_CAL_TONE_DBFS`
and `AMP_PARROT_CAL_TONE_SEC` change it (for example 1004 Hz, the telephone test
frequency, which doesn't line up with the 8 kHz samples the way 1000 Hz does).
Any other DTMF command stops it.
* DTMF 5 says the version of the software that your node runs, as it reports it to
the AllStarLink stats ("Your ASL3 node reports version 3.10.9."), or that it isn't 
reporting one. The parrot asks the stats for it with the network test, for registered
nodes only (`AMP_PARROT_STATS_API_URL`, `OFF` not to ask). The greeting can say it 
too: see `{app}` in [docs/parrot-summary.md](docs/parrot-summary.md).
* DTMF 6 is a real time echo: the parrot says "Real time echo mode." and then sends
back whatever you send it, as it arrives, with nothing recorded and nothing said
about it. It comes back about 80 ms later (a 60 ms jitter buffer, 
`AMP_PARROT_ECHO_JITTER_MS`, and up to 20 ms more). DTMF 6 again says "Back to the
parrot." and the parrot records and plays back again. The words are the `echo` and
`parrot.back` blocks of the summary file. `AMP_PARROT_ECHO=OFF` turns it off. The
session limit goes on counting in the echo.
* DTMF 0 joins the listen channel (when `AMP_PARROT_LISTEN=ON`): you hear every
parrot session (the parrot's output and each caller's live audio) and the other
listeners, and can talk to the other listeners but not to the parrot callers. 
A new caller is heard there only once the parrot has greeted them (as in the
Icecast stream, below). 
The parrot audio is ducked (`AMP_PARROT_LISTEN_DUCK_DB`, default 20 dB) while 
a listener talks. A caller joining hears only the prompt
(`AMP_PARROT_LISTEN_PROMPT`) and joins the channel when it ends, so the prompt
isn't lost under the activity. There is no session limit on the listen channel. DTMF 0 again
goes back to the parrot (the `parrot.back` block is said, "Back to the parrot.",
or `AMP_PARROT_LISTEN_EXIT_PROMPT` if it's set), and the session limit starts again. Listeners aren't in the Icecast
stream unless `AMP_PARROT_LISTEN_STREAM=ON`, which adds what they say (not what
they hear: the parrot sessions are in the stream already).
* Says how the level is from the average (the loudest second's RMS,
`AMP_PARROT_LEVEL_MEASURE=DBFS_AVERAGE`, the default in `/etc/asl-parrot.env`) on 
seven levels: way, way too high (-16 dB and up), critically high (-19), high (-22), 
good (-30), low (-39), very low (-59), and below that "Sorry, I didn't hear 
anything." with no playback. Or from the peak (`DBFS_PEAK`) on five levels. 
`AMP_PARROT_LEVEL_THRESHOLDS` changes the bounds; the words are in the summary file.
A transmission with under a second of audio (a kerchunk) gets no reply at all
(`AMP_PARROT_MIN_RECORD_MS`, default 1000; 0 replies to everything). One under 
1.6 seconds is judged on the average of what there is.
* Can play a sound file for the level instead of saying it (`AMP_PARROT_LEVEL_AUDIO_DIR`,
one directory of `*.s48` files for each level, one picked at random), ex: the
level's sound, the recording straight after, then the numbers
(`docs/parrot-summary.md`).
* After a successful network test the parrot says "Network test succeeded. Ping
time N milliseconds." `AMP_PARROT_PING_TEXT` changes it, with `{ms}` for the ping
time, ex: `AMP_PARROT_PING_TEXT="Ping from Dallas, Texas is {ms} milliseconds."`
All of the greeting ("Parrot connected. Stand by.", "Node is unregistered.", the
CODEC, "Ready to record." and the rest) can be changed in the summary file, with
phrases picked at random (`docs/parrot-summary.md`).
* Parrot sessions end after `AMP_PARROT_SESSION_LIMIT_SEC` (default 120 seconds, 
0 = no limit).
* Streams all parrot sessions to one or more Icecast servers (`AMP_ICECAST_<n>_*` 
in `/etc/asl-parrot.env`). The stream is every session mixed together: what each 
caller says and what the parrot plays back to them, from the first recording on
(the greeting and the goodbye at the session limit, and what the caller says
meanwhile, are left out, unless 
`AMP_PARROT_STREAM_GREETINGS=ON`). MP3, mono or stereo, at 
48, 16 or 8 kHz and any bit rate, so you can send 16 kbps/8 kHz mono to 
Broadcastify and 128 kbps stereo to your own server at the same time. In 
stereo the first caller is in the centre, the second is 100% left, the third 
100% right, the fourth 50% left, the fifth 50% right, then 33% left and right,
and so on: the more callers, the closer to the centre. A limiter at -0.1 dBFS 
keeps the sum from clipping. Each stream stays connected: if the server goes 
away it is retried quietly until it is back. Building needs `libmp3lame-dev` 
and `libshout3-dev` (without them streaming is just left out).
* Answers questions from scripts on the same machine, in the format of 
`asterisk -rx` with app_rpt. `asl-parrot-rx "rpt show variables 61057"` prints the 
`RPT_RXKEYED`, `RPT_TXKEYED`, `RPT_ETXKEYED`, `RPT_AUTOPATCHUP`, `RPT_LINKS`, 
`RPT_NUMLINKS`, `RPT_ALINKS` and `RPT_NUMALINKS` variables (`RPT_RXKEYED` is 1 while any
connection is transmitting to the node, `RPT_TXKEYED` while the node is sending audio 
to any connection) and `asl-parrot-rx "rpt stats 61057"` prints the statistics 
(key-ups, TX time, kerchunks, time outs, commands, connected nodes). Ex: 
`asl-parrot-rx "rpt show variables 61057" | grep -q RPT_RXKEYED=1 && echo busy`. 
It's a Unix socket (`AMP_CONTROL_SOCKET`, default `/run/asl-parrot/control.sock`).
* Reports the same statistics to the ASL stats server as an ASL node does: 
connected nodes, uptime, total key-ups, TX time, kerchunks, time outs, commands 
run and the keyed state (`AMP_ASL_STAT_INTERVAL_SEC`, default 180). Each caller is 
counted separately, so two callers who each talk for 10 seconds at the same time 
add 20 seconds of TX time and two key-ups. A kerchunk is a transmission under half 
a second, a time out is a session that hit the session limit, and the commands are 
the DTMF commands that were carried out.
* Tells the caller when their audio has a PL tone (CTCSS) or a DCS code under it, and
which one. A tone or code that leaks through is often the loudest thing in the 
recording and makes the peak and average levels read high, so the parrot says, 
for example, "PL tone detected, 100 point 0 hertz, at minus 25db" or "DCS code 
detected, 0 2 3, at minus 25db" after the levels (and logs it). It finds any of 
the 50 standard PL tones (to about 0.1 Hz) and the 83 standard DCS codes. 
Notes: DCS is only there to be found if the audio path lets sub-300 Hz audio 
through; a DCS code that is sent with the opposite polarity is reported as the code
it looks like (023 inverted is the same signal as 047); a PL tone has to be within 
roughly 10 dB of the voice peak to be found under it; and mains hum isn't reported 
as a tone. `AMP_PARROT_TONE_DETECT=OFF` turns it off.
* What the parrot says after a recording can be changed completely: the words, the order 
(the level report, the recording, the dB measurements, the tone report, in any order), 
lists of phrases to pick from at random ("Your audio level is a little high.", 
"Yeah, that's definitely high."...) and where the recording is played. It no longer says 
"Playback" first. It also waits a configurable time after it starts transmitting 
before it speaks (`AMP_PARROT_SPEAK_DELAY_MS`, default 500 ms) for radios that need a 
moment to key up. See [docs/parrot-summary.md](docs/parrot-summary.md).
* Can archive the audio that callers send to the parrot (not what the parrot plays
back): a WAV file for each transmission, at the sampling rate of the caller's CODEC (8, 16 
or 48 kHz), named `YYYY-MM-DD-HH-MM-SS-NODE.wav` where NODE is the node number, or 
the call sign for an app. Off by default: `AMP_PARROT_ARCHIVE=ON`, and 
`AMP_PARROT_ARCHIVE_DIR` (default `/var/lib/asl-parrot/archive`). The files are 
never deleted, so keep an eye on the disk.
* Supports a pre-recorded program mode.
* Accepts connections from apps (RepeaterPhone, DVSwitch Mobile, etc.) that use 
[AllStarLink App Authentication](https://github.com/AllStarLink/Standards/blob/main/ASL002-App_Authentication.md)
(the `allstar-public` IAX user). Controlled by `AMP_IAX_APPAUTH` in `/etc/asl-parrot.env`. 
Apps whose token can't be validated are always rejected, as are app calls when 
`AMP_IAX_APPAUTH` is off. Unregistered nodes are still answered when 
`AMP_IAX_AUTHMODE=OPEN`.
* CODECs: 16K linear (slin16), 8K linear (slin), G.711 μ-law, G.726 and optionally 
G.722 (`AMP_CODEC_G722=ON`), Opus (`AMP_CODEC_OPUS=ON`) and 48K linear 
(`AMP_CODEC_SLIN48=ON`, Ampersand peers only).

# Sweep Specifics

* Amplitude 0.5 peak.
* Intro marker: FSK between 400 and 800 Hz, 40ms each, x8.
* Sweep from DC to 4kHz or 8kHz (depending on CODEC) in 100 Hz
increments. 100ms at each frequency.

# Network Test API

Ping:

    curl asl-parrot:8080/ping

Example request:
    
    curl asl-parrot:8080/network-test?node=2002

Example response (good case):

    {"ipv4":{"addr":"18.226.187.225","pingms":49,"port":4569,"rc":0,"status":"ok"}}

Example response (bad case):

    {"ipv4":{"rc":-9,"status":"unreachable"}}

# Building ASL Parrot With Install

This is the procedure used when you want to build directly from source. This is 
slower than installing the pre-packaged system, but it allows you to use the 
latest source code.

    # Make sure you have all the packages needed to build
    sudo apt install -y cmake build-essential git xxd libasound2-dev libcurl4-gnutls-dev Libusb-1.0-0-dev libopus-dev libgsm1-dev libmp3lame-dev libshout3-dev emacs-nox
    git clone https://github.com/Ampersand-ASL/asl-parrot.git
    cd asl-parrot
    git submodule update --init
    # Move the version number forward in src/main-parrot.cpp
    cmake -DCMAKE_INSTALL_PREFIX=/tmp -B build
    cmake --build build --target asl-parrot
    cmake --install build --component asl-parrot

# Debian Package Notes

Making the package for the asl-parrot:

    # Requirements for build
    sudo apt install debmake debhelper cmake build-essential git xxd libasound2-dev libcurl4-gnutls-dev Libusb-1.0-0-dev libopus-dev libgsm1-dev libmp3lame-dev libshout3-dev
    export ASL_PARROT_VERSION=1.14
    # Pull the source
    git clone https://github.com/Ampersand-ASL/asl-parrot.git
    cd asl-parrot
    git submodule update --init
    # IMPORTANT!! 
    # Update debian/changelog for new version.
    # IMPORTANT!! 
    # Move the source down to /tmp for production of the tarball. This
    # script also makes some tweaks to the source tree.
    scripts/make-source-tar-parrot.sh
    cd /tmp
    tar -xzmf asl-parrot-$ASL_PARROT_VERSION.tar.gz
    cd asl-parrot-$ASL_PARROT_VERSION
    debmake
    debuild
    # Move the package to the distribution area
    scp bruce@pi5:/tmp/asl-parrot_${ASL_PARROT_VERSION}-1_arm64.deb (distribution area)

Looking at the contents:

    dpkg -c asl-parrot_${ASL_PARROT_VERSION}-1_arm64.deb 

Installing from a .deb file:

    wget https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/asl-parrot_${ASL_PARROT_VERSION}-1_arm64.deb
    sudo apt install ./asl-parrot_${ASL_PARROT_VERSION}-1_arm64.deb

Or:

    wget https://ampersand-asl.s3.us-west-1.amazonaws.com/releases/asl-parrot_${ASL_PARROT_VERSION}-1_amd64.deb
    sudo apt install ./asl-parrot_${ASL_PARROT_VERSION}-1_amd64.deb

_(There may be a "Notice" displayed during the install related to a permission issue. This
can safely be ignored.)_

Uninstall:

    sudo apt remove asl-parrot

Service Commands:

    sudo systemctl enable asl-parrot
    sudo systemctl start asl-parrot
    journalctl -u asl-parrot -f

# Environment Variables Used At Runtime

    export AMP_NODE0_NUMBER=61057
    export AMP_NODE0_PASSWORD=
    export AMP_IAX_PROTO=IPV4
    export AMP_IAX_PORT=4569
    export AMP_HTTP_PORT=8080
    export AMP_ASL_REG_URL=https://register.allstarlink.org
    export AMP_ASL_STAT_URL=http://stats.allstarlink.org/uhandler
    export AMP_ASL_DNS_BASE=nodes.allstarlink.org
    # Pointer to Piper TTS files (voice and the espeak runtime files)
    export AMP_PIPER_DIR=/usr/etc
    # Network interface (IPv4) that is used to initiate network tests.
    # Needs to be different from the interface accepting IAX connections
    # for the test to be fully effective
    export AMP_NET_TEST_BIND_ADDR4=0.0.0.0
    # These parameter is used to set the parrot thresholds.
    AMP_PARROT_LEVEL_MEASURE=DBFS_AVERAGE
    # The lower bounds of "way, way too high", "critically high", "high", "good",
    # "low" and "very low"; below that, "Sorry, I didn't hear anything."
    AMP_PARROT_LEVEL_THRESHOLDS=-16,-19,-22,-30,-39,-59
    # Uncomment this variable to turn on "program mode." This points to the root of the 
    # program directory.
    #export AMP_PROGRAM_ROOT=/home/bruce/program
    # Uncomment this to join the parrot into the conference so that everyone
    # can hear the recording/playback
    #export AMP_PARROT_MODE=CONFERENCE

# A Useful AWS Command

This command could be used to determine the private IP address of the 
diagnostic interface:

    aws ec2 describe-network-interfaces