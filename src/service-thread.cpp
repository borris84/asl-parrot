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
#include <sched.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h> 

#include <execinfo.h>
#include <signal.h>
#include <pthread.h>

#include <iostream>
#include <cmath> 
#include <queue>

#include "kc1fsz-tools/Log.h"
#include "kc1fsz-tools/linux/StdClock.h"

#include "RegisterTask.h"
#include "StatsTask.h"
#include "EventLoop.h"
#include "ThreadUtil.h"

using namespace std;
using namespace kc1fsz;

void service_thread(Log* l, const char* version, amp::StatsCounters* counters) {

    amp::setThreadName("SVC");

    Log& log = *l;
    log.info("Start service_thread");
    StdClock clock;

    RegisterTask registerTask(log, clock);
    registerTask.configure(getenv("AMP_ASL_REG_URL"), getenv("AMP_NODE0_NUMBER"), 
        getenv("AMP_NODE0_PASSWORD"), atoi(getenv("AMP_IAX_PORT")));

    // (the stats say which program it is too: "asl-parrot-2026.12.28")
    StatsTask statsTask(log, clock, (std::string("asl-parrot-") + version).c_str());
    statsTask.configure(getenv("AMP_ASL_STAT_URL"), getenv("AMP_NODE0_NUMBER"));
    statsTask.setCounters(counters);
    // How often the full report goes out (ASL: 60 by default, 30 at the least)
    if (getenv("AMP_ASL_STAT_INTERVAL_SEC") != 0 && atoi(getenv("AMP_ASL_STAT_INTERVAL_SEC")) >= 5)
        statsTask.setIntervalMs(atoi(getenv("AMP_ASL_STAT_INTERVAL_SEC")) * 1000);

    // Sleep waiting to change real-time status
    sleep(10);
    
    // All of this stuff lowers the priority of the service thread
    amp::lowerThreadPriority();

    // Main loop        
    Runnable2* tasks2[] = { &registerTask, &statsTask };
    EventLoop::run(log, clock, 0, 0, tasks2, std::size(tasks2));
}
