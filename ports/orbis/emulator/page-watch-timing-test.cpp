// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the supplied diagnostic helper, including its actual signal context.
#include <cassert>
#include <csignal>
#include "common/page_watch_timing.h"
namespace T=Common::PageWatchTiming;
static void handler(int) { T::Scope s{T::Write};s.Handled(true); }
int main() {
    unsetenv("CORDIAL_PAGE_WATCH_TIMING");T::Configure();
    std::signal(SIGUSR1,handler);std::raise(SIGUSR1);
    assert(T::calls[T::Write]==0 && T::handled[T::Write]==0);
    setenv("CORDIAL_PAGE_WATCH_TIMING","1",1);T::Configure();
    for (unsigned i=0;i<1000;++i)std::raise(SIGUSR1);
    assert(T::calls[T::Write]==1000 && T::handled[T::Write]==1000);
    assert(T::nanos[T::Write]>0 && T::calls[T::Read]==0);
    { T::Scope outer{T::Protect};T::Scope inner{T::Permission}; }
    assert(T::calls[T::Protect]==1 && T::calls[T::Permission]==1);
    assert(T::nanos[T::Protect]>=T::nanos[T::Permission]);
    for(unsigned i=0;i<30;++i)T::Report(i);
    unsetenv("CORDIAL_PAGE_WATCH_TIMING");T::Configure();
    std::raise(SIGUSR1);assert(T::calls[T::Write]==1000);
    std::puts("PASS disabled/enabled signal counters, nested timing, reporting and disable");
}
