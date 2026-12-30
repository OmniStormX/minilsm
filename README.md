# MiniLSM

## MiniLSM vs. Crossbeam

同一台 Ryzen 9 7945HX 上交替运行 C++ MiniLSM 和 Rust Crossbeam。圆点实线为 MiniLSM，方块虚线为 Crossbeam。折线表示 8 轮吞吐量中位数，误差线覆盖第 25 至 75 百分位数。每个面板独立标尺，越高越好。

### SkipList

16 线程下，MiniLSM 插入吞吐量为 Crossbeam 的 **2.19 倍**，Crossbeam 命中查询吞吐量为 MiniLSM 的 **1.30 倍**，删除几乎持平。每个阶段使用相同的 262144 个整数键，未混合读写。

![MiniLSM 与 Crossbeam SkipMap 的插入、命中查询和删除吞吐量](docs/bench/skiplist.svg)

### Epoch GC

左图测进入和退出保护区，右图测分配并提交延迟销毁。计时包含运行期间的自动回收，排除最终排空，因此右图衡量提交吞吐量，不能据此比较最终释放速度。

![MiniLSM 与 Crossbeam Epoch 的保护区与延迟回收提交吞吐量](docs/bench/gc.svg)

[完整报告与复现步骤](docs/bench/REPORT.md) · [400 条原始记录](docs/bench/results.csv) · [C++ 基准](tests/skip_gc_bench.cpp) · [Rust 基准](tests/crossbeam/src/main.rs)

## 开发进度


- [x]  skiplist 无锁实现、GC、压测。
- [ ]  memtable 实现。
- [ ]  merge iterator.
- [ ]  block.
- [ ]  Sorted String Table.
- [ ]  Read path.
- [ ]  Write path.
- [ ]  SST Optimization.

