#pragma once

#include <barrier>
#include <cstdlib>
#include <thread>
#include <vector>

namespace ebr_test {
// Exercise the real maintenance path, including the cached interval.
template<class Manager>
void maintenance_round() {
    const auto& state = Manager::local().ctx->local;
    // A read-only thread can also drain batches left by exiting threads.
    const auto remaining = state.operation_count >= state.collect_interval
        ? 1u : state.collect_interval - state.operation_count;
    for (unsigned i = 0; i < remaining; ++i) {
        typename Manager::guard guard;
    }
}

// After joining the producers, reacquire their contexts concurrently so
// one context cannot be reused twice while another remains undrained.
// The caller must be unregistered; width covers the peak worker count.
template<class Manager>
void drain_after_join(unsigned width) {
    if (!Manager::try_advance_epoch() || !Manager::try_advance_epoch())
        std::abort();
    std::barrier registered(width);
    std::vector<std::thread> owners;
    for (unsigned i = 0; i < width; ++i) {
        owners.emplace_back([&] {
            auto* ctx = Manager::local().ctx;
            registered.arrive_and_wait();
            maintenance_round<Manager>();
            if (!ctx->local.retired.empty()) std::abort();
        });
    }
    for (auto& owner : owners) owner.join();
}
}
