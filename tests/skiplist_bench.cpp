#include "ebr_test_support.h"
#include "skiplist.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <string>
#include <string_view>
#include <cstdint>

namespace {
using List = skiplist<int, int>;
using Manager = minilsm::ebr::epoch_manager<skip_node<int, int>>;
using Clock = std::chrono::steady_clock;
constexpr int count = 1 << 16;
std::string_view selected;
bool reported = false;

bool enabled(std::string_view name) {
    return selected.empty() || selected == name;
}

// Same xorshift64 stream and Fisher-Yates permutation as contention.rs.
unsigned draw(uint64_t& state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return static_cast<unsigned>(state);
}

struct Stats {
    int inserts = 0;
    int erases = 0;
    int hits = 0;
};

void check(bool ok, const char* phase) {
    if (!ok) {
        std::fprintf(stderr, "skiplist check failed in %s\n", phase);
        std::abort();
    }
}

template<class Work>
Stats measure(const char* name, int threads, Work work) {
    std::vector<Clock::time_point> start(threads), stop(threads);
    std::barrier ready(threads), done(threads);
    std::vector<Stats> results(threads);
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([&, t] {
            Manager::local();
            ready.arrive_and_wait();
            start[t] = Clock::now();
            results[t] = work(t);
            stop[t] = Clock::now();
            done.arrive_and_wait();
        });
    }
    for (auto& worker : workers) worker.join();
    Stats total;
    for (auto s : results) {
        total.inserts += s.inserts;
        total.erases += s.erases;
        total.hits += s.hits;
    }
    // Shared-key cases still need the initial population and final cleanup.
    if (!enabled(name)) return total;
    reported = true;
    double seconds = std::chrono::duration<double>(*std::max_element(stop.begin(), stop.end()) -
                                                   *std::min_element(start.begin(), start.end())).count();
    int ops = count * threads;
    std::printf("%s,%d,%d,%.9f,%.4f,%d,%d,%d\n", name, threads, ops,
                seconds, ops / seconds / 1e6, total.inserts, total.erases, total.hits);
    return total;
}

// Every worker visits the same permutation once. Only one writer can win per key.
void shared_keys(int threads, const std::vector<int>& keys) {
    List list;
    auto insert = [&](int t) {
        Stats s;
        for (int k : keys) s.inserts += list.insert(2 * k, t);
        return s;
    };
    auto erase = [&](int offset) {
        return [&, offset](int) {
            Stats s;
            for (int k : keys) s.erases += list.erase(2 * k + offset);
            return s;
        };
    };
    auto lookup = [&](int offset) {
        return [&, offset](int) {
            Stats s;
            for (int k : keys) s.hits += list.contains(2 * k + offset);
            return s;
        };
    };
    check(measure("insert", threads, insert).inserts == count, "insert");
    if (enabled("insert_duplicate"))
        check(measure("insert_duplicate", threads, insert).inserts == 0, "duplicate");
    if (enabled("contains_hit"))
        check(measure("contains_hit", threads, lookup(0)).hits == count * threads, "hit");
    if (enabled("contains_miss"))
        check(measure("contains_miss", threads, lookup(1)).hits == 0, "miss");
    if (enabled("erase_missing"))
        check(measure("erase_missing", threads, erase(1)).erases == 0, "missing");
    check(measure("erase", threads, erase(0)).erases == count, "erase");
    std::thread([&] { check(lookup(0)(0).hits == 0, "after erase"); }).join();
    ebr_test::drain_after_join<Manager>(threads);
}

void mixed(int threads, int range, unsigned reads, unsigned seed) {
    auto label = "read" + std::to_string(reads) + "_keys" + std::to_string(range);
    if (!enabled(label)) return;
    const char* name = label.c_str();
    List list;
    std::vector<std::vector<unsigned>> requests(threads, std::vector<unsigned>(count));
    uint64_t state = seed;
    for (auto& batch : requests)
        for (auto& request : batch) request = draw(state);

    auto total = measure(name, threads, [&](int t) {
        Stats s;
        int id = t * count;
        for (unsigned request : requests[t]) {
            int k = 1 + (request >> 16) % range;
            unsigned op = (request & 0xffff) % 100;
            if (op < reads) s.hits += list.contains(k);
            else if (op < reads + (100 - reads) / 2) s.inserts += list.insert(k, ++id);
            else s.erases += list.erase(k);
        }
        return s;
    });
    // Keep the caller unregistered for drain_after_join.
    std::thread([&] {
        int remaining = 0;
        for (int k = 1; k <= range; ++k) {
            bool present = list.contains(k);
            check(list.erase(k) == present && !list.contains(k), name);
            remaining += present;
        }
        check(total.inserts - total.erases == remaining, name);
    }).join();
    ebr_test::drain_after_join<Manager>(threads);
}
}

int main(int argc, char** argv) {
    if (argc > 2) selected = argv[2];
    unsigned seed = 42 + (argc > 1 ? std::stoul(argv[1]) : 0);
    std::vector<int> keys(count);
    std::iota(keys.begin(), keys.end(), 1);
    uint64_t state = seed;
    for (int i = count - 1; i > 0; --i)
        std::swap(keys[i], keys[draw(state) % (i + 1)]);
    std::puts("operation,threads,operations,seconds,Mops_s,inserts,erases,hits");
    for (int threads : {1, 2, 4, 8, 16}) {
        if (!selected.starts_with("read")) shared_keys(threads, keys);
        for (unsigned reads : {90, 50, 10})
            for (int range : {1, 64, 4096})
                mixed(threads, range, reads, seed);
        std::fflush(stdout);
    }
    check(reported, "unknown workload");
}
