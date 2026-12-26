#include "epoch_manager.h"
#include "ebr_test_support.h"
#include <barrier>
#include <chrono>
#include <cstdio>
#include <thread>

extern "C" {
void mixed_init(std::size_t, unsigned);
void mixed_register(unsigned);
unsigned mixed_loop(unsigned, unsigned, unsigned, unsigned);
void mixed_drain(unsigned, unsigned);
}

using Clock = std::chrono::steady_clock;
// Match the allocation size of a CK entry plus the same payload.
struct Node { void* padding[2]; unsigned payload; };
using M = minilsm::ebr::epoch_manager<Node>;

static void mini_loop(unsigned count, unsigned stride) {
    for (unsigned i = 0; i < count; ++i) {
        M::guard g;
        if (stride && i % stride == 0) {
            auto* node = new Node;
            node->payload = i;
            M::retire(node);
        }
    }
}

static void run(unsigned n, unsigned stride, unsigned trial, unsigned mode) {
    constexpr unsigned warm = 16384, count = 1048576;
    constexpr const char* names[] = {"MiniLSM", "CK_matched", "CK_128"};
    const unsigned interval = mode == 2 ? 128 : minilsm::ebr::calculate_interval(n);
    if (mode) mixed_init(sizeof(Node), n);
    Clock::time_point start, stop;
    std::barrier registered(n);
    std::barrier ready(n, [&]() noexcept { start = Clock::now(); });
    std::barrier done(n, [&]() noexcept { stop = Clock::now(); });
    std::vector<unsigned> pending(n);
    std::vector<std::thread> workers;
    for (unsigned id = 0; id < n; ++id) {
        workers.emplace_back([&, id] {
            if (mode) {
                mixed_register(id);
                registered.arrive_and_wait();
                mixed_loop(id, warm, stride, interval);
                ready.arrive_and_wait();
                auto total = mixed_loop(id, count, stride, interval);
                done.arrive_and_wait();
                pending[id] = total;
            } else {
                auto* ctx = M::local().ctx;
                registered.arrive_and_wait();
                mini_loop(warm, stride);
                ready.arrive_and_wait();
                mini_loop(count, stride);
                done.arrive_and_wait();
                pending[id] = ctx->local.retired.size();
            }
        });
    }
    for (auto& worker : workers) worker.join();
    unsigned total = 0;
    for (auto size : pending) total += size;
    if (mode) {
        for (unsigned id = 0; id < n; ++id)
            mixed_drain(id, stride ? (count + warm) / stride : 0);
    } else if (total) ebr_test::drain_after_join<M>(n);
    double seconds = std::chrono::duration<double>(stop - start).count();
    std::printf("%s,%u,%u,%u,%u,%u,%.9f,%.3f,%u\n", names[mode], trial, n,
                stride, interval, count, seconds, n * count / seconds / 1e6, total);
}

int main() {
    std::puts("engine,trial,threads,stride,interval,pairs_per_thread,seconds,Mpairs_per_s,pending");
    for (unsigned n : {1, 2, 4, 8, 16})
        for (unsigned stride : {0, 64, 8})
            for (unsigned r = 0; r < 9; ++r)
                for (unsigned m = 0; m < 3; ++m)
                    run(n, stride, r + 1, (m + r) % 3);
}
