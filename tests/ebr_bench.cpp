#include "epoch_manager.h"
#include <barrier>
#include <chrono>
#include <cstdio>
#include <thread>

#ifdef EBR_COMPARE_CK
extern "C" {
void ck_setup();
void ck_prepare(unsigned);
void ck_run(unsigned, unsigned);
void ck_finish(unsigned);
}
#endif

using M = minilsm::ebr::epoch_manager<int>;
using Clock = std::chrono::steady_clock;

static void run(unsigned threads, unsigned trial, bool ck) {
    constexpr unsigned count = 2'000'000;
    Clock::time_point start, stop;
    std::barrier ready(threads, [&]() noexcept { start = Clock::now(); });
    std::barrier done(threads, [&]() noexcept { stop = Clock::now(); });
#ifdef EBR_COMPARE_CK
    if (ck) ck_setup();
#endif
    std::vector<std::thread> workers;
    for (unsigned id = 0; id < threads; ++id) {
        workers.emplace_back([&, id] {
#ifdef EBR_COMPARE_CK
            if (ck) {
                ck_prepare(id);
                ck_run(id, 16384);
                ready.arrive_and_wait();
                ck_run(id, count);
                done.arrive_and_wait();
                ck_finish(id);
                return;
            }
#endif
            for (unsigned i = 0; i < 16384; ++i) { M::guard g; }
            ready.arrive_and_wait();
            for (unsigned i = 0; i < count; ++i) { M::guard g; }
            done.arrive_and_wait();
        });
    }
    for (auto& w : workers) w.join();
    if (!ck) M::shutdown();
    double seconds = std::chrono::duration<double>(stop - start).count();
    std::printf("%s,%u,%u,%u,%.9f,%.3f\n", ck ? "CK" : "MiniLSM", threads,
                trial, count, seconds, count * threads / seconds / 1e6);
}

int main() {
    std::puts("engine,threads,trial,pairs_per_thread,seconds,Mpairs_per_s");
    for (unsigned n : {1, 2, 4, 8}) {
        for (unsigned r = 1; r <= 7; ++r) {
#ifdef EBR_COMPARE_CK
            run(n, r, r % 2 == 0);
            run(n, r, r % 2 != 0);
#else
            run(n, r, false);
#endif
        }
    }
}
