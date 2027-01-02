#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string_view>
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

using Values = std::vector<std::weak_ptr<int>>;

static void populate(List& list, Values& values) {
    for (int i = 0; i < static_cast<int>(values.size()); ++i) {
        auto value = std::make_shared<int>(i);
        values[i] = value;
        check(list.insert(i, std::move(value)), "insert failed");
    }
}

static void destroy(std::shared_ptr<List>& list, const Values& values) {
    for (const auto& value : values)
        check(!value.expired(), "premature reclamation");

    std::weak_ptr<List> observer = list;
    list.reset();
    check(observer.expired(), "skiplist still alive after reset");
}

static void test_direct_destruction(int count) {
    auto list = std::make_shared<List>();
    Values values(count);
    populate(*list, values);
    destroy(list, values);
    // 未调用 erase，所有值都应在 reset 返回时释放。
    for (const auto& value : values)
        check(value.expired(), "value survived direct destruction");
}

static void test_with_erase(bool erase_all) {
    constexpr int count = 1024;
    auto list = std::make_shared<List>();
    Values values(count);
    const int stride = erase_all ? 1 : 2;

    std::thread worker([list, &values, stride] {
        // 外层 guard 阻止中途回收，已删除的节点在线程退出时一起进入全局队列。
        Manager::guard guard;
        populate(*list, values);
        for (int i = 0; i < count; i += stride)
            check(list->erase(i), "erase failed");
    });
    worker.join();

    // 此进程只有一个可复用的 context，检查线程退出后本地队列已清空。
    check(Manager::local().ctx->local.retired.empty(), "local retired queue not empty");
    destroy(list, values);
    for (int i = 0; i < count; ++i) {
        if (values[i].expired() != (i % stride != 0)) {
            std::fprintf(stderr, "unexpected lifetime after list destruction for key %d\n", i);
            std::exit(EXIT_FAILURE);
        }
    }

    // 触发两轮正常收集，确认全局队列中的节点也最终释放。
    for (unsigned i = 0; i < 2 * Manager::collect_interval(); ++i) {
        Manager::guard guard;
    }
    for (const auto& value : values)
        check(value.expired(), "value survived two collection cycles");
}

int main(int argc, char** argv) {
    check(argc <= 2, "expected at most one scenario");
    const std::string_view scenario = argc == 2 ? argv[1] : "partial";
    if (scenario == "empty") {
        test_direct_destruction(0);
    } else if (scenario == "insert_only") {
        test_direct_destruction(10000);
    } else if (scenario == "repeated") {
        for (int i = 0; i < 1000; ++i)
            test_direct_destruction(256);
    } else if (scenario == "partial" || scenario == "erase_all") {
        test_with_erase(scenario == "erase_all");
    } else {
        return EXIT_FAILURE;
    }
}
