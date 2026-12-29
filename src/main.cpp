/**
 * Copyright (C) 2025, Bruce MacKinnon KC1FSZ
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#ifdef _WIN32
#else
#include <execinfo.h>
#include <signal.h>
#include <pthread.h>
#include <sys/syscall.h> 
#endif 

#include <iostream>
#include <cmath> 
#include <queue>
#include <thread>
#include <sstream>
#include <memory>

// 3rd party
#include <curl/curl.h>

// KC1FSZ
#include "kc1fsz-tools/Log.h"
#include "kc1fsz-tools/linux/StdClock.h"
#include "kc1fsz-tools/fixedqueue.h"
#include "kc1fsz-tools/threadsafequeue.h"
#include "kc1fsz-tools/threadsafequeue2.h"
#ifdef _WIN32
#include "kc1fsz-tools/win32/Win32MTLog.h"
#else
#include "kc1fsz-tools/linux/MTLog.h"
#endif

// amp-core
#include "NullLog.h"
#include "LineIAX2.h"
#include "ManagerTask.h"
#include "EventLoop.h"
#include "Transcoder_Opus.h"
#include "Bridge.h"
#include "NodeControl.h"
#ifdef AMP_ICECAST
#include "StreamService.h"
#endif
#include "MultiRouter.h"
#include "ThreadUtil.h"
#include "MultiRouter.h"
#include "Poker.h"
#include "TTSService.h"
#include "QueueConsumer.h"
#include "LineParrot.h"
#include "IAX2Util.h"
#include "AppAuthValidatorCurl.h"
#include "NodeDatabase.h"
#include "CallCountries.h"
#include "CallerLanguages.h"
#include "ElevenLabsTTS.h"
#include "ParrotSummary.h"
#include <dirent.h>
#include <algorithm>

// asl-parrot
#include "service-thread.h"
#include "api-thread.h"

#define MAX_CALLS (64)
#define LINE_ID_IAX (1)
#define LINE_ID_TTS (7)
#define LINE_ID_BRIDGE (10)
#define LINE_ID_STATS (12)
#define LINE_ID_PARROT (34)

using namespace std;
using namespace kc1fsz;

// A release build is given its version (cmake -DAMP_RELEASE_VERSION=...)
#ifdef AMP_RELEASE_VERSION
static const char* VERSION = AMP_RELEASE_VERSION;
#else
static const char* VERSION = "20260609.0";
#endif
// What is reported to the ASL stats server (shared with the service thread)
static amp::StatsCounters statsCounters;
static const char* PUBLIC_USER = "radio";

static void sigHandler(int sig);

// Keep these large structures off the stack
static amp::BridgeCall bridgeCallSpace[MAX_CALLS];
static LineIAX2::Call iaxCallSpace[MAX_CALLS];

int main(int argc, const char** argv) {

    amp::setThreadName("Parrot");

#ifndef _WIN32    
    signal(SIGSEGV, sigHandler);
    MTLog log;
#else
    Win32MTLog log;
#endif

    log.info("KC1FSZ ASL Parrot");
    log.info("Powered by the Ampersand ASL Project https://github.com/Ampersand-ASL");
    log.info("Version %s", VERSION);

    // Opus encoders: complexity (CPU) and bitrate, for every call
    {
        std::string err;
        if (!kc1fsz::Transcoder_Opus::configureFromEnv(err))
            log.error("%s (Opus keeps complexity %d, %d bps)", err.c_str(),
                kc1fsz::Transcoder_Opus::getDefaultComplexity(), kc1fsz::Transcoder_Opus::getDefaultBitrate());
        else
            log.info("Opus encoding: complexity %d, %d bps", kc1fsz::Transcoder_Opus::getDefaultComplexity(),
                kc1fsz::Transcoder_Opus::getDefaultBitrate());
    }
    if (getenv("AMP_NET_TEST_BIND_ADDR4") != 0)
        log.info("Bind interface for network tests: %s", getenv("AMP_NET_TEST_BIND_ADDR4"));

    StdClock clock;
    NullLog traceLog;

    CURLcode res = curl_global_init(CURL_GLOBAL_ALL);
    if (res) {
        log.error("curl_global_init() failed");
        return -1;
    }

    // Get the service thread running. This handles registration,
    // status, and the monitor.
    std::thread serviceThread(service_thread, &log, VERSION, &statsCounters);

    // Setup the message router
    threadsafequeue2<MessageCarrier> respQueue;
    MultiRouter router(respQueue);

    // Setup a background thread to do TTS. 
    // There are queues in/out to handle requests/response.
    // This is hard-coded as line #7.
    threadsafequeue2<MessageCarrier> ttsReqQueue;
    QueueConsumer ttsConsumer7(ttsReqQueue);
    router.addRoute(&ttsConsumer7, LINE_ID_TTS);
    std::atomic<bool> ttsRun(true);
    std::thread ttsThread(amp::ttsLoop, &log, &ttsReqQueue, &respQueue, &ttsRun);

    // Setup a background thread that can perform network testing functions.
    // There are queues in/out to handle requests/response.
    // This is hard-coded as line #8.
    threadsafequeue2<MessageCarrier> networkTestReqQueue;
    QueueConsumer networkTestConsumer8(networkTestReqQueue);
    router.addRoute(&networkTestConsumer8, 8);
    std::atomic<bool> netTestRun(true);
    std::thread netTestThread(Poker::loop, &log, &clock, 
        &networkTestReqQueue, &respQueue, &netTestRun);

    // Setup the conference budget in Parrot mode
    const amp::BridgeCall::Mode mode = (getenv("AMP_PROGRAM_ROOT") == 0) ? 
        amp::BridgeCall::Mode::PARROT : amp::BridgeCall::Mode::PROGRAM;
    const bool parrotConference = getenv("AMP_PARROT_MODE") != 0 &&
        strcmp("CONFERENCE", getenv("AMP_PARROT_MODE")) == 0;

    amp::Bridge bridge10(log, traceLog, clock, router, mode,
        LINE_ID_BRIDGE, LINE_ID_TTS, 
        8, getenv("AMP_NET_TEST_BIND_ADDR4"), LINE_ID_IAX, LINE_ID_STATS, 
        // Not using simple TTS
        0,
        bridgeCallSpace, MAX_CALLS, parrotConference);
    router.addRoute(&bridge10, LINE_ID_BRIDGE);
    amp::BridgeCall::initializeWhiteNoise();
    bridge10.setLocalNodeNumber(getenv("AMP_NODE0_NUMBER"));
    bridge10.setStats(&statsCounters);

    // What the parrot says after a recording, and how long it waits before it 
    // speaks. The file is read again when it changes.
    if (getenv("AMP_PARROT_SPEAK_DELAY_MS") != 0 && getenv("AMP_PARROT_SPEAK_DELAY_MS")[0] != 0) {
        const int ms = atoi(getenv("AMP_PARROT_SPEAK_DELAY_MS"));
        bridge10.setParrotSpeakDelayMs(ms < 0 ? 0 : (unsigned)ms);
        log.info("Parrot waits %d ms before it speaks", ms < 0 ? 0 : ms);
    }
    bridge10.setParrotSummaryFile(getenv("AMP_PARROT_SUMMARY_FILE"));

    // What software a caller's node runs, from what it reports to the stats
    // server (asked with the network test)
    {
        const char* url = getenv("AMP_PARROT_STATS_API_URL");
        const std::string u = url != 0 && url[0] != 0 ? url : "https://api.allstarlink.org/v1/stats/";
        if (u != "OFF") {
            bridge10.setParrotStatsApiUrl(u.c_str());
            log.info("Caller's software from the stats: %s<node>", u.c_str());
        }
    }

    // The language each caller is spoken to in, from their call sign: a node's
    // call sign is in AllStarLink's list of nodes, and a call sign's country in
    // AD1C's country file (both fetched now and then). Nothing is fetched
    // unless AMP_PARROT_LANGUAGES_FILE is set.
    amp::NodeDatabase nodeDb(log);
    amp::CallCountries callCountries(log);
    amp::CallerLanguages callerLanguages(log, &nodeDb, &callCountries);
    const char* languagesFile = getenv("AMP_PARROT_LANGUAGES_FILE");
    const bool languagesOn = languagesFile != 0 && languagesFile[0] != 0 && strcmp(languagesFile, "OFF") != 0;
    if (languagesOn) {
        // (a URL of OFF: never fetched, the file that is there is used)
        auto setting = [](const char* name, const char* def) {
            const char* v = getenv(name);
            const std::string s = v != 0 && v[0] != 0 ? v : def;
            return s == "OFF" ? std::string() : s;
        };
        nodeDb.start(setting("AMP_ASTDB_FILE", "/var/lib/asl-parrot/astdb.txt"),
            setting("AMP_ASTDB_URL", "https://allmondb.allstarlink.org/"));
        callCountries.start(setting("AMP_CTY_FILE", "/var/lib/asl-parrot/cty.dat"),
            setting("AMP_CTY_URL", "https://www.country-files.com/cty/cty.dat"));
        callerLanguages.setFile(languagesFile);
        // What the speech can say: the ElevenLabs model's languages (asked for
        // now and once a day), or English only (Piper, without the accent tags)
        const amp::ElevenLabsTTS::Config ec = amp::ElevenLabsTTS::configFromEnv();
        const char* engine = getenv("AMP_TTS_ENGINE");
        if (engine != 0 && strcmp(engine, "ELEVENLABS") == 0 && !ec.apiKey.empty() && !ec.voiceId.empty())
            callerLanguages.startSpeechLanguages("ElevenLabs (" + ec.model + ")",
                [ec](std::set<std::string>& languages, std::string& err) {
                    return amp::ElevenLabsTTS::fetchModelLanguages(ec, languages, err);
                });
        else
            callerLanguages.setSpeechLanguages("Piper", { "en" }, false);
        bridge10.setCallerLanguages(&callerLanguages);
    }

    // Archive of the audio that callers send to the parrot (off unless this is on)
    if (getenv("AMP_PARROT_ARCHIVE") != 0 && strcmp(getenv("AMP_PARROT_ARCHIVE"), "ON") == 0) {
        bridge10.setParrotArchive(getenv("AMP_PARROT_ARCHIVE_DIR") != 0 && getenv("AMP_PARROT_ARCHIVE_DIR")[0] != 0 ?
            getenv("AMP_PARROT_ARCHIVE_DIR") : "/var/lib/asl-parrot/archive");
    }

    // Saying when there is a PL tone or DCS code in a recording (on by default)
    if (getenv("AMP_PARROT_TONE_DETECT") != 0 && strcmp(getenv("AMP_PARROT_TONE_DETECT"), "OFF") == 0) {
        bridge10.setParrotToneDetect(false);
        log.info("PL tone / DCS detection is off");
    }

    // The socket that scripts use to ask this node questions (amp-rx)
    amp::NodeControl control(log, getenv("AMP_NODE0_NUMBER") ? getenv("AMP_NODE0_NUMBER") : "", 
        statsCounters);
    // "language <node or call sign>": what a caller would be spoken to in, and why
    control.commands().addExtension("language",
        "language                        The languages that the speech can say\n"
        "language <node or call sign>    The language a caller is spoken to in, and why\n",
        [&callerLanguages, languagesOn](const std::vector<std::string>& w, bool) -> std::string {
            if (!languagesOn)
                return "Caller languages are off (AMP_PARROT_LANGUAGES_FILE)";
            if (w.empty())
                return callerLanguages.speechSummary();
            if (w.size() != 1)
                return "Usage: language [<node number or call sign>]";
            return callerLanguages.describe(w[0]);
        });
    // "summary json": everything the parrot says in English (the built-in 
    // wording with the summary file on top), what translations are made from;
    // "summary translations": the translations next to the summary file, and 
    // whether each one has everything. (Read here, apart from the parrot's own.)
    control.commands().addExtension("summary",
        "summary json                    Everything the parrot says (to translate)\n"
        "summary translations            The summary's translations, and if they're whole\n",
        [](const std::vector<std::string>& w, bool) -> std::string {
            const char* file = getenv("AMP_PARROT_SUMMARY_FILE");
            amp::ParrotSummary english;
            std::string err;
            const char* ping = getenv("AMP_PARROT_PING_TEXT");
            if (ping != 0 && ping[0] != 0) {
                std::string t = ping;
                size_t at;
                while ((at = t.find("{ms}")) != std::string::npos)
                    t.replace(at, 4, "{ping_ms}");
                english.setDefaultBlock("greeting.ping", t, err);
            }
            if (file != 0 && file[0] != 0 && !english.loadFile(file, err))
                return std::string(file) + ": " + err;
            if (w.size() == 1 && w[0] == "json")
                return english.toJson();
            if (w.size() == 1 && w[0] == "translations") {
                if (file == 0 || file[0] == 0)
                    return "No AMP_PARROT_SUMMARY_FILE: the translations go next to it";
                // parrot-summary.json -> parrot-summary.<language>.json
                const std::string path = file;
                const size_t slash = path.find_last_of('/');
                const std::string dir = slash == std::string::npos ? "." : path.substr(0, slash);
                const std::string name = path.substr(slash == std::string::npos ? 0 : slash + 1);
                const size_t dot = name.find_last_of('.');
                const std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
                const std::string ext = dot == std::string::npos ? "" : name.substr(dot);
                std::vector<std::string> found;
                if (DIR* d = opendir(dir.c_str())) {
                    while (dirent* e = readdir(d)) {
                        const std::string n = e->d_name;
                        if (n.size() > stem.size() + 1 + ext.size() && n.rfind(stem + ".", 0) == 0 &&
                            n.compare(n.size() - ext.size(), ext.size(), ext) == 0) {
                            const std::string lang = n.substr(stem.size() + 1, n.size() - stem.size() - 1 - ext.size());
                            if (lang.find('.') == std::string::npos)
                                found.push_back(lang);
                        }
                    }
                    closedir(d);
                }
                std::sort(found.begin(), found.end());
                if (found.empty())
                    return "No translations (" + dir + "/" + stem + ".<language>" + ext + ")";
                std::string out;
                for (const auto& lang : found) {
                    amp::ParrotSummary t;
                    std::string e;
                    out += lang + ": ";
                    if (!t.loadFile(dir + "/" + stem + "." + lang + ext, e))
                        out += e;
                    else {
                        const std::vector<std::string> missing = t.missingFrom(english);
                        if (missing.empty())
                            out += "whole";
                        else {
                            out += std::to_string(missing.size()) + " missing:";
                            for (const auto& m : missing)
                                out += " " + m;
                        }
                    }
                    out += "\n";
                }
                return out;
            }
            return "Usage: summary json|translations";
        });
    control.startFromEnv("/run/asl-parrot/control.sock");

    // Icecast streams (AMP_ICECAST_<n>_*), if any are configured
#ifdef AMP_ICECAST
    amp::StreamService streams(log);
    // The parrot's greetings and goodbyes are left out of the stream unless wanted
    bridge10.setParrotStreamGreetings(getenv("AMP_PARROT_STREAM_GREETINGS") != 0 &&
        strcmp(getenv("AMP_PARROT_STREAM_GREETINGS"), "ON") == 0);
    if (streams.configureFromEnv("Ampersand Parrot") > 0)
        bridge10.setTap(streams.tap());
#else
    if (getenv("AMP_ICECAST_1_HOST") != 0)
        log.warn("Icecast streaming is not available in this build (needs libmp3lame and libshout)");
#endif

    // Parrot session limit, in seconds (0 = no limit)
    if (getenv("AMP_PARROT_SESSION_LIMIT_SEC") != 0 && getenv("AMP_PARROT_SESSION_LIMIT_SEC")[0] != 0) {
        const unsigned sec = (unsigned)atoi(getenv("AMP_PARROT_SESSION_LIMIT_SEC"));
        bridge10.setParrotSessionLimitMs(sec * 1000);
        if (sec == 0)
            log.info("Parrot session limit: none");
        else
            log.info("Parrot session limit: %u seconds", sec);
    }

    // The real time echo (DTMF 6): on unless OFF, and its jitter buffer
    {
        const char* e = getenv("AMP_PARROT_ECHO");
        const bool on = !(e && strcmp(e, "OFF") == 0);
        const char* j = getenv("AMP_PARROT_ECHO_JITTER_MS");
        int ms = (j && j[0]) ? atoi(j) : 60;
        if (ms < 20 || ms > 1000) {
            log.error("AMP_PARROT_ECHO_JITTER_MS=%s isn't from 20 to 1000: 60 is used", j);
            ms = 60;
        }
        bridge10.setParrotEcho(on, (unsigned)ms);
        if (on)
            log.info("Parrot real time echo (DTMF 6): jitter buffer %d ms", ms);
        else
            log.info("Parrot real time echo (DTMF 6): off");
    }

    // The calibration tone (DTMF 4): frequency, peak level in dBFS, how long at most
    {
        const char* h = getenv("AMP_PARROT_CAL_TONE_HZ");
        const char* d = getenv("AMP_PARROT_CAL_TONE_DBFS");
        const char* s = getenv("AMP_PARROT_CAL_TONE_SEC");
        float hz = (h && h[0]) ? atof(h) : 1000;
        float dbfs = (d && d[0]) ? atof(d) : -16;
        unsigned sec = (s && s[0]) ? (unsigned)atoi(s) : 60;
        if (hz < 50 || hz > 3500) {
            log.error("AMP_PARROT_CAL_TONE_HZ=%s isn't from 50 to 3500: 1000 is used", h);
            hz = 1000;
        }
        if (dbfs < -60 || dbfs > 0) {
            log.error("AMP_PARROT_CAL_TONE_DBFS=%s isn't from -60 to 0: -16 is used", d);
            dbfs = -16;
        }
        if (sec < 1 || sec > 600) {
            log.error("AMP_PARROT_CAL_TONE_SEC=%s isn't from 1 to 600: 60 is used", s);
            sec = 60;
        }
        bridge10.setParrotCalTone(hz, dbfs, sec * 1000);
    }

    // The parrot listen channel (DTMF 0): hears all parrot sessions
    if (getenv("AMP_PARROT_LISTEN") != 0 && strcmp(getenv("AMP_PARROT_LISTEN"), "ON") == 0) {
        const char* prompt = getenv("AMP_PARROT_LISTEN_PROMPT");
        if (prompt == 0)
            prompt = "Listen channel. You will hear all parrot sessions. "
                "Other listeners can hear you.";
        float duckDb = 20.0f;
        if (getenv("AMP_PARROT_LISTEN_DUCK_DB") != 0)
            duckDb = (float)atof(getenv("AMP_PARROT_LISTEN_DUCK_DB"));
        bridge10.setParrotListen(true, prompt, duckDb);
        // Said to a listener who presses 0 again to go back to the parrot
        if (getenv("AMP_PARROT_LISTEN_EXIT_PROMPT") != 0)
            bridge10.setParrotListenExitPrompt(getenv("AMP_PARROT_LISTEN_EXIT_PROMPT"));
        // What the listeners say can go into the Icecast stream too
        const bool listenStream = getenv("AMP_PARROT_LISTEN_STREAM") != 0 &&
            strcmp(getenv("AMP_PARROT_LISTEN_STREAM"), "ON") == 0;
        bridge10.setParrotListenStream(listenStream);
        log.info("Parrot listen channel enabled (DTMF 0 in and out), duck %.1f dB, listeners %sstreamed",
            duckDb, listenStream ? "" : "not ");
    }

    // What is said after a successful network test ({ms}: the ping time)
    if (getenv("AMP_PARROT_PING_TEXT") != 0)
        bridge10.setParrotPingText(getenv("AMP_PARROT_PING_TEXT"));

    // Setup the IAX line
    // IMPORTANT: The directed POKE feature is turned on here!
    LineIAX2 iax2Channel1(log, traceLog, clock, LINE_ID_IAX, router, 0, 0, 
        // Not using LocalRegistry
        0, 
        // Not using LocalAuthenticator
        0, LINE_ID_BRIDGE, PUBLIC_USER,
        iaxCallSpace, MAX_CALLS);
    router.addRoute(&iax2Channel1, LINE_ID_IAX);
    // Callers who don't hear each other aren't told who else is here
    iax2Channel1.setLinkListAllowed([&bridge10](unsigned callId) { 
        return bridge10.isWithOthers(LINE_ID_IAX, callId); });
    //iax2Channel0.setTrace(true);
    iax2Channel1.setPrivateKey(getenv("AMP_PRIVATE_KEY"));
    iax2Channel1.setASLDNSRoot(getenv("AMP_ASL_DNS_ROOT"));
    if (getenv("AMP_IAX_AUTHMODE")) {
        if (strcmp(getenv("AMP_IAX_AUTHMODE"), "OPEN") == 0) {
            iax2Channel1.setAuthenticationRequired(false);
            iax2Channel1.setAuthenticationChecked(true);
        }
        else if (strcmp(getenv("AMP_IAX_AUTHMODE"), "REQUIRED") == 0) {
            iax2Channel1.setAuthenticationRequired(true);
            iax2Channel1.setAuthenticationChecked(true);
        }
    }

    if (getenv("AMP_IAX_CAPTURE") != 0)
        iax2Channel1.setCapture(true);

    // Optional G.722 (wideband) CODEC support
    if (getenv("AMP_CODEC_G722") != 0 && strcmp(getenv("AMP_CODEC_G722"), "ON") == 0) {
        log.info("G.722 CODEC enabled");
        setCodecEnabled(CODECType::IAX2_CODEC_G722, true);
    }
    // Optional 48K linear CODEC support (Ampersand peers only)
    if (getenv("AMP_CODEC_SLIN48") != 0 && strcmp(getenv("AMP_CODEC_SLIN48"), "ON") == 0) {
        log.info("SLIN48 CODEC enabled");
        setCodecEnabled(CODECType::IAX2_CODEC_SLIN_48K, true);
    }
    // Optional Opus (fullband) CODEC support
    if (getenv("AMP_CODEC_OPUS") != 0 && strcmp(getenv("AMP_CODEC_OPUS"), "ON") == 0) {
        log.info("Opus CODEC enabled");
        setCodecEnabled(CODECType::IAX2_CODEC_OPUS, true);
    }

    // AllStarLink App Authentication (ASL002) so that apps (RepeaterPhone, 
    // DVSwitch Mobile, etc.) can connect using the "allstar-public" user.
    std::unique_ptr<AppAuthValidatorCurl> appAuthValidator;
    if (getenv("AMP_IAX_APPAUTH") != 0 && strcmp(getenv("AMP_IAX_APPAUTH"), "ON") == 0) {
        appAuthValidator = std::make_unique<AppAuthValidatorCurl>(log, 
            getenv("AMP_APPAUTH_URL"));
        iax2Channel1.setAppAuthValidator(appAuthValidator.get());
        log.info("App authentication enabled");
    }

    // Determine the address family, defaulting to IPv4
    short addrFamily = getenv("AMP_IAX_PROTO") != 0 && 
        strcmp(getenv("AMP_IAX_PROTO"), "IPV6") == 0 ? AF_INET6 : AF_INET;
    // Open up the IAX2 network connection
    iax2Channel1.open(addrFamily, atoi(getenv("AMP_IAX_PORT")));

    // Setup the API thread
    int apiPort = 0;
    if (getenv("AMP_HTTP_PORT") != 0) {
        apiPort = atoi(getenv("AMP_HTTP_PORT"));
    }
    std::thread apiThread(amp::apiLoop, &log, &clock, apiPort,
        getenv("AMP_NET_TEST_BIND_ADDR4"), VERSION);

    // This is a special-purpose line that is used if the conference-parrot is 
    // enabled. Note that normally all parrot functionality is handled within 
    // a BridgeCall (i.e. never gets to the Bridge), but in some cases it may
    // be desired to have the parrot be a participant in the Bride conference.
    // #### TODO ENABLE VARIABLE
    amp::LineParrot parrot34(log, clock, LINE_ID_PARROT, router, LINE_ID_BRIDGE, LINE_ID_TTS);
    router.addRoute(&parrot34, LINE_ID_PARROT);
    if (parrotConference)
        parrot34.open(); 

    // How the level is judged: from the peak (DBFS_PEAK) or the average
    // (DBFS_AVERAGE: the loudest second's RMS), with four thresholds (five
    // levels) or six (seven levels, the lowest being "nothing heard")
    {
        const char* m = getenv("AMP_PARROT_LEVEL_MEASURE");
        const bool fromAverage = m != 0 && 
            (strcmp(m, "DBFS_AVERAGE") == 0 || strcmp(m, "DBFS_AVG") == 0);
        if (m != 0 && !fromAverage && strcmp(m, "DBFS_PEAK") != 0)
            log.error("AMP_PARROT_LEVEL_MEASURE %s isn't DBFS_PEAK or DBFS_AVERAGE: the peak is used", m);
        // The defaults: N2DYI's levels for the average, the old ones for the peak
        string s = fromAverage ? "-16,-19,-22,-30,-39,-59" : "-2,-5,-9,-12";
        if (getenv("AMP_PARROT_LEVEL_THRESHOLDS") && getenv("AMP_PARROT_LEVEL_THRESHOLDS")[0] != 0)
            s = getenv("AMP_PARROT_LEVEL_THRESHOLDS");
        std::vector<int> thresholdList;
        stringstream ss(s);
        string token;
        while (std::getline(ss, token, ',')) {
            trim(token);
            thresholdList.push_back(std::stoi(token));
        }
        if (thresholdList.size() != 4 && thresholdList.size() != 6)
            log.error("AMP_PARROT_LEVEL_THRESHOLDS [%s] should have 4 or 6 numbers: the level isn't said", s.c_str());
        log.info("Parrot level from the %s, thresholds [%s]", fromAverage ? "average" : "peak", s.c_str());
        bridge10.setParrotLevelThresholds(thresholdList);
        parrot34.setParrotLevelThresholds(thresholdList);
        bridge10.setParrotLevelFromAverage(fromAverage);
        parrot34.setParrotLevelFromAverage(fromAverage);
    }
    // Kerchunks: a recording with less audio than this gets no reply at all
    {
        const char* m = getenv("AMP_PARROT_MIN_RECORD_MS");
        const unsigned ms = (m && m[0]) ? (unsigned)atoi(m) : 1000;
        bridge10.setParrotMinRecordMs(ms);
        log.info("Parrot: recordings under %u ms (kerchunks) get no reply", ms);
    }
    // Sound files for the levels ({level_audio} in the summary)
    if (getenv("AMP_PARROT_LEVEL_AUDIO_DIR") && getenv("AMP_PARROT_LEVEL_AUDIO_DIR")[0] != 0)
        bridge10.setParrotLevelAudioDir(getenv("AMP_PARROT_LEVEL_AUDIO_DIR"));

    // Main loop        
    Runnable2* tasks2[] = { &iax2Channel1, &bridge10, &router, &parrot34 };
    EventLoop::run(log, clock, 0, 0, tasks2, std::size(tasks2), nullptr, false);

    return 0;
}

#ifndef _WIN32
// A crash signal handler that displays stack information
static void sigHandler(int sig) {
    void *array[32];
    // get void*'s for all entries on the stack
    size_t size = backtrace(array, 32);
    // print out all the frames to stderr
    fprintf(stderr, "Error: signal %d:\n", sig);
    backtrace_symbols_fd(array, size, STDERR_FILENO);
    // Now do the regular thing
    signal(sig, SIG_DFL); 
    raise(sig);
}
#endif