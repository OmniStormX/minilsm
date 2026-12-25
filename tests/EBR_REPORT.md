# MiniLSM EBR 测试报告

2026-12-25 · Linux x86-64 · AMD Ryzen 9 7945HX · 32 个可见逻辑 CPU · GCC/G++ 15.2 · C++23

## 结论

Release 下 CTest 6/6 通过，含 5 项 EBR 测试及原有 thread_test。ASan（开启 LSan）与 UBSan 联合构建下 5/5 通过，单独 TSan 构建下 5/5 通过，均无诊断。每个测试进程结束前都检查节点创建与析构总数相等。结果仅覆盖本次执行的交错，不能证明 C++ 弱内存模型下所有交错都安全。

测试对象为 include/epoch_manager.h 的 minilsm::ebr::epoch_manager<Node>。编译和测试前修复了 retire 的指针访问、shutdown 对退休记录的删除和 TLS 解绑、空链表及重复关闭处理。collect 在调用析构函数前先移除已到期记录，避免重入重复释放或使用旧快照回收刚退休的节点。代价是有到期记录时会分配临时指针数组。未更改 pin 和扫描内存序。原有 thread_test 单独运行耗时 6.69 秒，将 CTest 超时从 5 秒调到 30 秒，复测耗时 6.29 秒。

## 功能与临界区

| 用例 | 验证内容 | 结果 |
|---|---|---|
| basic | 初始状态、嵌套、异常退栈、每 128 次外层退出推进、两代释放、空关闭、重复关闭和重新注册 | 通过 |
| reader | 用 latch 固定交错，读者持有被移除的节点时允许第一次推进，拒绝第二次，退出后释放一次 | 通过 |
| reentry | 析构期间再次推进、退休及递归 collect，新节点仍等待两代 | 通过 |
| churn | 256 个线程依次创建和退出，复用同一 context，累计推进两次，关闭前后分别释放 128 和 256 个节点 | 通过 |
| stress | 多线程在 guard 内读取共享节点、原子替换、退休旧节点、让出 CPU 后检查旧节点内容 | 通过 |

## 灰度加压与内存检查

按线程数和写入比例分级，每线程 20 万次。以下取 ASan/LSan + UBSan 的一次实测。关闭前待回收数随调度变化。各级先 join，释放仍在共享指针中的最后一个节点，再 shutdown。

| 线程 | 每多少次操作替换一次 | 创建节点 | 关闭前待回收 | 关闭后未析构 |
|---:|---:|---:|---:|---:|
| 1 | 64 | 3,126 | 3 | 0 |
| 2 | 32 | 12,501 | 9 | 0 |
| 4 | 16 | 50,001 | 33 | 0 |
| 8 | 8 | 200,001 | 416 | 0 |
| 16 | 4 | 800,001 | 456 | 0 |

共 620 万次临界区，1,065,630 个节点全部析构。另用 ASan/LSan + UBSan 完成 MiniLSM 全部 28 轮空临界区基准，共 2.1 亿对计时操作，无泄漏或非法访问报告。仍需由调用方确保 shutdown 时所有其他参与线程已经退出、当前线程不在临界区。未测试并发关闭、关闭时析构再次注册或长期无人复用的 context 内存增长。关闭后无泄漏不保证运行期间内存有界。

## 同机性能对照

对照使用 [Concurrency Kit 0.7.2 官方实现](https://github.com/concurrencykit/ck/tree/0.7.2)。该版本的 regressions/ck_epoch 提供正确性验证。本表由项目自写基准实测，未引用官方发布的跑分。双方 Release -O3 -DNDEBUG，每线程预热 16,384 对，再执行 200 万对，使用屏障和 steady_clock 计时。每档交替顺序各跑 7 轮，取总吞吐中位数。排除创建和回收线程的耗时，未绑核。详见 [56 组原始样本](ebr_results.csv)。

MiniLSM 使用 guard 构造与析构，含 TLS 查找和自动维护。CK 使用预注册 record 调用 ck_epoch_begin/end，每 128 对调用一次 ck_epoch_poll。两者的注册方式和维护策略不同。仅比较空临界区，不能据此推断真实跳表读写或批量回收性能。

| 线程 | MiniLSM 百万对/秒（范围） | CK 百万对/秒（范围） | MiniLSM 相对 CK |
|---:|---:|---:|---:|
| 1 | 240.48（237.64–247.20） | 219.55（216.80–220.67） | +9.5% |
| 2 | 288.06（282.13–294.33） | 307.28（303.82–308.59） | −6.3% |
| 4 | 283.00（281.56–284.25） | 399.75（391.44–408.63） | −29.2% |
| 8 | 274.04（248.94–293.89） | 324.05（312.87–432.22） | −15.4% |

单线程 MiniLSM 约 4.16 ns/对。2 线程后总吞吐没有继续增长，8 线程波动较大。下一步可分别统计扫描长度、推进失败次数和缓存一致性开销，当前样本无法确定瓶颈来源。

## 从项目根目录复现

默认无需 CK。对照组需先在独立目录构建官方 0.7.2（本次在源码目录执行 `./configure --prefix=/tmp/ck-local && make -j4 && make install`），再在 Release 配置命令追加 `-DEBR_COMPARE_CK=ON -DCMAKE_PREFIX_PATH=/tmp/ck-local`。

```bash
cmake -S . -B build/ebr-release -DCMAKE_BUILD_TYPE=Release
cmake --build build/ebr-release -j4
ctest --test-dir build/ebr-release --output-on-failure
build/ebr-release/tests/ebr_bench > /tmp/ebr-results.csv

cmake -S . -B build/ebr-san -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -O1"
cmake --build build/ebr-san --target ebr_test ebr_bench -j4
ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/ebr-san -R '^ebr_' -V
ASAN_OPTIONS=detect_leaks=1 build/ebr-san/tests/ebr_bench

g++ -O1 -g -std=c++23 -Iinclude -fsanitize=thread -pthread tests/ebr_test.cpp -o /tmp/mini-tsan
for case_name in basic reader reentry churn stress; do
  TSAN_OPTIONS=halt_on_error=1 /tmp/mini-tsan "$case_name" || exit 1
done
```
