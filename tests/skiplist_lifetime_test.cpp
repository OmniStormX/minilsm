#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <thread>
#include <vector>
#include "skiplist.h"

using List = skiplist<int, std::shared_ptr<int>>;
using Manager = minilsm::ebr::epoch_manager<skip_node<int, std::shared_ptr<int>>>;

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

int main() {
    constexpr int count = 1024;
    auto list = std::make_shared<List>();
    std::vector<std::weak_ptr<int>> values(count);

    std::thread worker([list, &values] {
        // 外层 guard 阻止中途回收，使偶数键在线程退出时一起进入全局队列。
        Manager::guard guard;
        for (int i = 0; i < count; ++i) {
            auto value = std::make_shared<int>(i);
            values[i] = value;
            check(list->insert(i, std::move(value)), "insert failed");
        }
        for (int i = 0; i < count; i += 2)
            check(list->erase(i), "erase failed");
    });
    worker.join();

    // 此进程只有一个可复用的 context，检查线程退出后本地队列已清空。
    check(Manager::local().ctx->local.retired.empty(), "local retired queue not empty");
    for (const auto& value : values)
        check(!value.expired(), "premature reclamation");

    list.reset();
    for (int i = 0; i < count; ++i) {
        if (values[i].expired() != (i % 2 == 1)) {
            std::fprintf(stderr, "unexpected lifetime after list destruction for key %d\n", i);
            return EXIT_FAILURE;
        }
    }

    // 触发两轮正常收集，确认全局队列中的节点也最终释放。
    for (unsigned i = 0; i < 2 * Manager::collect_interval(); ++i) {
        Manager::guard guard;
    }
    for (const auto& value : values)
        check(value.expired(), "value survived two collection cycles");
}
