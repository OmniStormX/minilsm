#include "epoch_manager.h"
#include "ebr_test_support.h"
#include <barrier>
#include <cstdio>
#include <cstdlib>
#include <latch>
#include <string_view>
#include <thread>

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "line %d failed: %s\n", __LINE__, #expr); \
    std::abort(); \
} } while (false)

using namespace minilsm::ebr;
struct Node {
    static inline std::atomic<unsigned> made{}, freed{};
    const unsigned value;
    const unsigned inverse;
    bool reenter;
    explicit Node(unsigned v, bool nested = false)
        : value(v), inverse(~v), reenter(nested) { ++made; }
    ~Node();
};
using M = epoch_manager<Node>;

Node::~Node() {
    ++freed;
    if (reenter) {
        CHECK(M::try_advance_epoch());
        M::guard nested;
        M::retire(new Node(42));
    }
}

template<class T> concept PublicCollect = requires { T::collect(); };
template<class T> concept PublicShutdown = requires { T::shutdown(); };
static_assert(!PublicCollect<M> && !PublicShutdown<M>);

static_assert(calculate_interval(0) == 128 && calculate_interval(8) == 1024);
static_assert(calculate_interval(32) == 4096 && calculate_interval(UINT32_MAX) == 4096);

static void interval() {
    auto* ctx = M::local().ctx;
    for (unsigned i = 0; i < 512; ++i) { M::guard g; }
    CHECK(M::current_epoch() == 0 && ctx->local.operation_count == 0);
    std::latch registered(1), release(1);
    std::thread worker([&] {
        { M::guard g; CHECK(g.ctx->local.collect_interval == 256); }
        registered.count_down();
        release.wait();
    });
    registered.wait();
    CHECK(M::collect_interval() == 256);
    M::retire(new Node(1));
    for (unsigned i = 0; i < 128; ++i) { M::guard g; }
    CHECK(M::current_epoch() == 1 && ctx->local.collect_interval == 256);
    release.count_down();
    worker.join();
    CHECK(M::collect_interval() == 128);
    for (unsigned i = 0; i < 255; ++i) { M::guard g; }
    CHECK(M::current_epoch() == 1 && Node::freed == 0);
    { M::guard g; }
    CHECK(M::current_epoch() == 2 && ctx->local.collect_interval == 128);
    CHECK(Node::freed == 1);
}

static void basic() {
    auto* ctx = M::local().ctx;
    CHECK(ctx->shared.state == State::INACTIVE);
    {
        M::guard outer;
        CHECK(ctx->shared.state == State::ACTIVE);
        CHECK(ctx->shared.epoch == M::current_epoch());
        try {
            M::guard inner;
            CHECK(ctx->local.pin_count == 2);
            throw 1;
        } catch (int) {}
        CHECK(ctx->local.pin_count == 1 && ctx->local.operation_count == 0);
        CHECK(ctx->shared.state == State::ACTIVE);
        M::retire(new Node(1));
    }
    CHECK(ctx->shared.state == State::INACTIVE && ctx->local.pin_count == 0);
    for (unsigned i = 1; i < kBaseInterval; ++i) { M::guard g; }
    CHECK(M::current_epoch() == 1 && Node::freed == 0);
    for (unsigned i = 0; i < kBaseInterval; ++i) { M::guard g; }
    CHECK(M::current_epoch() == 2 && Node::freed == 1);
    CHECK(ctx->local.operation_count == 0);
    CHECK(ctx->local.retired.empty());
}

static void reader() {
    std::atomic<Node*> head{new Node(7)};
    std::latch pinned(1), release(1);
    std::thread t([&] {
        M::guard g;
        auto* p = head.load();
        pinned.count_down();
        release.wait();
        CHECK(p->value == 7);
    });
    pinned.wait();
    M::retire(head.exchange(nullptr));
    CHECK(M::try_advance_epoch());
    CHECK(!M::try_advance_epoch());
    ebr_test::maintenance_round<M>();
    CHECK(Node::freed == 0);
    release.count_down();
    t.join();
    CHECK(M::try_advance_epoch());
    ebr_test::maintenance_round<M>();
    CHECK(Node::freed == 1);
}

static void reentry() {
    M::retire(new Node(1, true));
    ebr_test::maintenance_round<M>();
    ebr_test::maintenance_round<M>();
    // The child retired by the destructor must survive the parent's collection.
    std::fprintf(stderr, "reentry: epoch=%llu made=%u freed=%u (expected 3, 2, 1)\n",
                 static_cast<unsigned long long>(M::current_epoch()),
                 Node::made.load(), Node::freed.load());
    CHECK(M::current_epoch() == 3);
    CHECK(Node::made == 2 && Node::freed == 1);
    ebr_test::maintenance_round<M>();
    ebr_test::maintenance_round<M>();
    CHECK(Node::freed == 2);
}

static void churn() {
    decltype(M::local().ctx) first = nullptr;
    for (int i = 0; i < 256; ++i) {
        std::thread([&] {
            M::guard g;
            if (!first) first = g.ctx;
            CHECK(first == g.ctx);
            M::retire(new Node(i));
        }).join();
    }
    CHECK(first->shared.state == State::UNREGISTERED);
    CHECK(first->local.retired.empty());
    CHECK(first->local.operation_count == 0);
    std::thread([] {
        ebr_test::maintenance_round<M>();
        CHECK(Node::freed == 0);
        ebr_test::maintenance_round<M>();
        CHECK(Node::freed == 256);
    }).join();
    ebr_test::drain_after_join<M>(1);
}

static void stress() {
    for (unsigned n : {1, 2, 4, 8, 16}) {
        const unsigned interval = 64 / n;
        const unsigned before = Node::made;
        std::atomic<Node*> head{new Node(0)};
        std::barrier start(n);
        std::vector<std::thread> group;
        for (unsigned id = 0; id < n; ++id) {
            group.emplace_back([&, id] {
                start.arrive_and_wait();
                for (unsigned i = 0; i < 200000; ++i) {
                    M::guard g;
                    auto* p = head.load();
                    if ((i + id) % interval == 0)
                        M::retire(head.exchange(new Node(i)));
                    if (i % 1024 == 0) std::this_thread::yield();
                    CHECK(p->inverse == ~p->value);
                }
            });
        }
        for (auto& t : group) t.join();
        delete head.load();
        unsigned pending = Node::made - Node::freed;
        ebr_test::drain_after_join<M>(n);
        CHECK(Node::made == Node::freed);
        std::printf("threads=%u interval=%u created=%u pending_before_drain=%u\n",
                    n, interval, Node::made - before, pending);
    }
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    std::string_view name = argv[1];
    if (name == "interval") std::thread(interval).join();
    else if (name == "basic") basic();
    else if (name == "reader") reader();
    else if (name == "reentry") reentry();
    else if (name == "churn") churn();
    else if (name == "stress") stress();
    else return 2;
    CHECK(Node::made == Node::freed);
    std::printf("created=%u freed=%u\n", Node::made.load(), Node::freed.load());
}
