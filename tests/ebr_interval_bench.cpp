#include "epoch_manager.h"
#include "ebr_test_support.h"
#include <barrier>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

using Clock = std::chrono::steady_clock;
struct Node {
    unsigned payload;
};
using Manager = minilsm::ebr::epoch_manager<Node>;

static void run(unsigned n, unsigned stride) {
    constexpr unsigned count = 524288;
    Clock::time_point start, stop;
    std::barrier registered(n);
    std::barrier ready(n, [&]() noexcept { start = Clock::now(); });
    std::barrier done(n, [&]() noexcept { stop = Clock::now(); });
    std::vector<std::thread> workers;
    std::vector<std::size_t> pending(n);
    const auto initial = Manager::current_epoch();
    for (unsigned id = 0; id < n; ++id) {
        workers.emplace_back([&, id] {
            auto* ctx = Manager::local().ctx;
            registered.arrive_and_wait();
            // 所有线程注册完毕后预热。计时段仅使用正常 guard 接口。
            for (unsigned i = 0; i < 16384; ++i) {
                Manager::guard g;
                if (stride && i % stride == 0) Manager::retire(new Node{i});
            }
            ready.arrive_and_wait();
            for (unsigned i = 0; i < count; ++i) {
                Manager::guard g;
                if (stride && i % stride == 0) Manager::retire(new Node{i});
            }
            done.arrive_and_wait();
            pending[id] = ctx->local.retired.size();
        });
    }
    for (auto& worker : workers) worker.join();
    const auto advances = Manager::current_epoch() - initial;
    const auto cleanup = Clock::now();
    ebr_test::drain_after_join<Manager>(n);
    const double us = std::chrono::duration<double, std::micro>(Clock::now() - cleanup).count();
    const double seconds = std::chrono::duration<double>(stop - start).count();
    std::size_t total = 0;
    for (auto size : pending) total += size;
    std::printf("%u,%u,%u,%.9f,%.3f,%llu,%zu,%.2f\n", n, stride, count, seconds,
                n * count / seconds / 1e6, static_cast<unsigned long long>(advances), total, us);
}

int main() {
    for (unsigned n : {1, 2, 4, 8, 16})
        for (unsigned stride : {0, 64, 8})
            run(n, stride);
}
