#include "epoch_manager.h"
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
        M::retire(new Node(42));
        M::collect();
    }
}

static void basic() {
    M::shutdown();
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
    for (int i = 1; i < kPinningsBetweenCollect; ++i) { M::guard g; }
    CHECK(M::current_epoch() == 1 && Node::freed == 0);
    for (int i = 0; i < kPinningsBetweenCollect; ++i) { M::guard g; }
    CHECK(M::current_epoch() == 2 && Node::freed == 1);
    CHECK(ctx->local.operation_count == 0);
    M::shutdown();
    M::shutdown();
    M::guard rebound;
    M::retire(new Node(2));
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
    M::collect();
    CHECK(Node::freed == 0);
    release.count_down();
    t.join();
    CHECK(M::try_advance_epoch());
    M::collect();
    CHECK(Node::freed == 1);
}

static void reentry() {
    M::retire(new Node(1, true));
    CHECK(M::try_advance_epoch() && M::try_advance_epoch());
    M::collect();
    CHECK(Node::freed == 1 && M::current_epoch() == 3);
    CHECK(M::try_advance_epoch() && M::try_advance_epoch());
    M::collect();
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
    CHECK(M::current_epoch() == 2 && Node::freed == 128);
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
        M::shutdown();
        CHECK(Node::made == Node::freed);
        std::printf("threads=%u interval=%u created=%u pending_before_shutdown=%u\n",
                    n, interval, Node::made - before, pending);
    }
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    std::string_view name = argv[1];
    if (name == "basic") basic();
    else if (name == "reader") reader();
    else if (name == "reentry") reentry();
    else if (name == "churn") churn();
    else if (name == "stress") stress();
    else return 2;
    M::shutdown();
    CHECK(Node::made == Node::freed);
    std::printf("created=%u freed=%u\n", Node::made.load(), Node::freed.load());
}
