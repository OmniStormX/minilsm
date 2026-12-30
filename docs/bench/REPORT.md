# MiniLSM 与 Crossbeam 并发基准

对照组使用 Rust [crossbeam-skiplist](https://docs.rs/crossbeam-skiplist/0.1.3/crossbeam_skiplist/) 0.1.3 的 SkipMap 和 [crossbeam-epoch](https://docs.rs/crossbeam-epoch/0.9.21/crossbeam_epoch/) 0.9.21 的 Collector。[Cargo.lock](../../tests/crossbeam/Cargo.lock) 固定依赖版本。

## 吞吐量

各列对应 1、2、4、8、16 个工作线程。单位为百万次操作每秒，表格和折线取 8 轮中位数，误差线表示第 25 至 75 百分位数。各面板纵轴独立，从零起算。

<!-- results -->
| 操作 | 实现 | 1 | 2 | 4 | 8 | 16 |
|---|---|---:|---:|---:|---:|---:|
| Insert | MiniLSM | 0.92 | 1.80 | 3.36 | 6.17 | 10.02 |
| Insert | Crossbeam | 1.39 | 2.36 | 3.90 | 5.41 | 4.58 |
| Lookup (hit) | MiniLSM | 0.97 | 1.88 | 4.20 | 8.41 | 13.89 |
| Lookup (hit) | Crossbeam | 1.52 | 3.12 | 6.16 | 10.47 | 18.03 |
| Remove | MiniLSM | 0.68 | 1.38 | 2.70 | 4.22 | 5.34 |
| Remove | Crossbeam | 1.26 | 1.98 | 3.29 | 4.22 | 5.33 |
| Pin / unpin | MiniLSM | 114.40 | 239.71 | 444.54 | 946.30 | 1638.61 |
| Pin / unpin | Crossbeam | 236.05 | 292.90 | 327.91 | 301.01 | 249.77 |
| Allocate + retire | MiniLSM | 21.28 | 36.82 | 70.57 | 121.98 | 168.44 |
| Allocate + retire | Crossbeam | 14.60 | 8.37 | 12.62 | 18.86 | 19.64 |
<!-- end -->

![跳表对比](skiplist.svg)

单线程时 Crossbeam 在三个跳表阶段均领先。插入曲线在 4 与 8 线程之间交叉，16 线程时 MiniLSM 达到 10.02 M ops/s，Crossbeam 为 4.58。查询则在所有线程数下由 Crossbeam 领先。16 线程的删除结果只相差 0.01 M ops/s，误差线重叠，无法据此判断谁更快。

![GC 对比](gc.svg)

Crossbeam 的单线程 Pin/Unpin 吞吐量约为 MiniLSM 的 2.06 倍，4 线程起 MiniLSM 在这组测量中领先。16 线程分配退休时，MiniLSM 中位数较高，轮间波动也更明显。两边推迟到计时结束后执行的回收量可能不同，因此需要额外测量包含排空的总耗时，才能比较完整生命周期成本。

## 复现实验

在项目根目录执行。需要 CMake、C++23 编译器、Rust/Cargo 及安装了 NumPy 和 Matplotlib 的 Python 3。

```bash
bash docs/bench/run.sh
python3 docs/bench/plot.py
```

第一条命令构建两个 Release 版本并重写 [CSV](results.csv)，第二条重新生成两个 SVG 和表格。更换机器后应按新数据重新解读结论。

- 环境为 Linux x86-64，AMD Ryzen 9 7945HX，32 个逻辑 CPU，GCC 15.2、Rust 1.93.1。未固定 CPU 亲和性。每轮两程序顺序执行，奇数轮 MiniLSM 先跑，偶数轮 Crossbeam 先跑。第 0 轮仅预热系统，随后每轮分别启动新进程。每次按线程数递增测试。
- [C++](../../tests/skip_gc_bench.cpp) 与 [Rust](../../tests/crossbeam/src/main.rs) 使用相同的 xorshift64 和 Fisher–Yates 洗牌，种子为 42 加轮次。每个配置插入 262144 个互异的 32 位整数键值，重新洗牌后全部命中查询，再洗牌后全部删除。线程按步长分工。各阶段互相隔离，校验插入结果或大小、命中、删除和最终全量未命中。跳表高度由各自实现生成。未测同键竞争、交错增删和范围查询。
- 容器接口分别为 insert / contains / erase 和 insert / contains_key / remove。Crossbeam 的插入、删除还会返回条目句柄，基准在当次操作内释放。两者的内存布局、分配器路径和编译器不同，结果反映完整 API 成本。
- 每组 GC 测量 4194304 次进入和退出保护区，另测 1048576 次进入保护区、分配一个 4 字节负载、登记延迟销毁并退出。MiniLSM 用线程本地 guard 和 retire，Crossbeam 用独立 Collector、每线程注册一次的 LocalHandle 和 defer_destroy。两侧析构都按对象创建线程更新缓存行隔离的 relaxed 原子计数，最终核对析构总数。
- 两侧都用屏障同步，从最早工作线程开始到最后一个结束计时，包含自动回收。Rust 显式句柄的注册与释放在计时内，C++ TLS 注销在线程退出时进行。线程创建、退出、MiniLSM 最终排空和 Rust Collector 最终析构均不计时。退休吞吐量不能用于推断实际释放速率、内存峰值或回收延迟。
