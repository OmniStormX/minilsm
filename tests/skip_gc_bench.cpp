#include "ebr_test_support.h"
#include "skiplist.h"
#include <chrono>
#include <cstdio>
#include <numeric>
#include <random>

using Clock = std::chrono::steady_clock;
using List = skiplist<int, int>;
using SM = minilsm::ebr::epoch_manager<skip_node<int, int>>;
struct Item {
    unsigned owner;
    struct alignas(64) Counter {
        std::atomic<unsigned> freed{0};
    };
    static Counter counters[17];
    ~Item() { counters[owner].freed.fetch_add(1, std::memory_order_relaxed); }
};
Item::Counter Item::counters[17]{};
using GC = minilsm::ebr::epoch_manager<Item>;
constexpr unsigned N = 1 << 18;

void check(bool ok) {
    if (!ok)
        std::abort();
}

template <class F>
void measure(const char *op, unsigned n, int trial, unsigned count, F run) {
    std::vector<Clock::time_point> start(n), stop(n);
    std::barrier ready(n), done(n);
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < n; ++t) {
        threads.emplace_back([&, t] {
            ready.arrive_and_wait();
            start[t] = Clock::now();
            run(t);
            stop[t] = Clock::now();
            done.arrive_and_wait();
        });
    }
    for (auto &t : threads)
        t.join();
    double s = std::chrono::duration<double>(
                   *std::max_element(stop.begin(), stop.end()) -
                   *std::min_element(start.begin(), start.end()))
                   .count();
    std::printf("MiniLSM,%s,%u,%d,%u,%.9f,%.4f\n", op, n, trial, count, s,
                count / s / 1e6);
}

int main(int argc, char **argv) {
    check(argc == 2);
    int r = std::atoi(argv[1]);
    std::vector<int> keys(N);
    std::iota(keys.begin(), keys.end(), 1);
    uint64_t seed = 42 + r;
    auto shuffle = [&] {
        for (unsigned i = N - 1; i > 0; --i) {
            seed ^= seed << 13;
            seed ^= seed >> 7;
            seed ^= seed << 17;
            std::swap(keys[i], keys[seed % (i + 1)]);
        }
    };
    for (unsigned n : {1, 2, 4, 8, 16}) {
        List list;
        shuffle();
        measure("insert", n, r, N, [&](unsigned t) {
            for (unsigned i = t; i < N; i += n)
                check(list.insert(keys[i], keys[i]));
        });
        auto lookup = [&](unsigned t, bool present) {
            for (unsigned i = t; i < N; i += n) {
                check(list.contains(keys[i]) == present);
            }
        };
        shuffle();
        measure("find", n, r, N, [&](unsigned t) { lookup(t, true); });
        shuffle();
        measure("erase", n, r, N, [&](unsigned t) {
            for (unsigned i = t; i < N; i += n)
                check(list.erase(keys[i]));
        });
        std::thread([&] {
            for (unsigned t = 0; t < n; ++t)
                lookup(t, false);
        }).join();
        ebr_test::drain_after_join<SM>(1);

        measure("pin", n, r, 16 * N, [&](unsigned t) {
            for (unsigned i = t; i < 16 * N; i += n) {
                GC::guard g;
            }
        });
        for (auto &c : Item::counters)
            c.freed = 0;
        measure("retire", n, r, 4 * N, [&](unsigned t) {
            for (unsigned i = t; i < 4 * N; i += n) {
                GC::guard g;
                GC::retire(new Item{t});
            }
        });
        ebr_test::drain_after_join<GC>(1);
        unsigned freed = 0;
        for (auto &c : Item::counters)
            freed += c.freed;
        check(freed == 4 * N);
        std::fflush(stdout);
    }
}
