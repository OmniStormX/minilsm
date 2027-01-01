# MiniLSM 与 Crossbeam 共享键基准

从仓库根目录运行。CI 使用 GCC 15、CMake 4.5.1 和 Ninja 构建 C++23 模块。双实现对比与绘图还需要 Rust、Cargo、GNU timeout 和安装了 Matplotlib、NumPy 的 Python 环境。

```bash
cmake -S . -B release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build release --target skiplist_bench
ctest --test-dir release -L benchmark --output-on-failure --no-tests=error
```

CTest 将 15 个 MiniLSM 负载分别注册为独立测试，每项运行一轮，覆盖全部线程数。另有两项负责双实现对比与绘图。独立测试的数据不计入对比图。

| 用途 | 命令 |
|---|---|
| 列出全部基准 | `ctest --test-dir release -N -L benchmark` |
| 只运行 MiniLSM 的 15 个负载 | `ctest --test-dir release -L skiplist` |
| 单独查看某项的 CSV | `ctest --test-dir release -V -R '^skiplist_read50_keys64$'` |
| 只运行双实现对比与绘图 | `ctest --test-dir release -L comparison` |
| 在已完整构建的 Debug 目录中只运行功能测试 | `ctest --test-dir build -LE benchmark` |

默认输出到 `release/reports/`。配置 CMake 时可用 `-DBENCH_REPORT_DIR=路径` 和 `-DBENCH_PYTHON=解释器路径` 指定输出目录和绘图环境。单独选择绘图测试时，CTest 自动先运行采样测试。

两种实现按轮次交换先后顺序。第 0 轮预热，正式测量 8 轮。每轮每个实现测试 15 种负载和 5 种线程数，共 1,200 条正式记录。计时从首个工作线程开始执行到最后一个线程完成，排除请求生成、线程创建和最终校验。共享键和混合读写图由 CI 更新，运行机器可能与独立键和 GC 基准不同。

## 操作语义

- 两端使用相同的 xorshift64 序列，种子为 42 加轮次。每轮核对单线程下的成功插入数、成功删除数和查询命中数。多线程的执行顺序由调度决定。
- MiniLSM 的 `insert` 遇到已有键会保留原值。Crossbeam 使用 `get_or_insert`，通过返回值与写入编号判断本次是否成功。每个键上的不同写入尝试使用不同编号。
- 为了只统计实际删除节点的线程，Crossbeam 使用 `get` 和 `Entry::remove`，两步都计入耗时。MiniLSM 使用 `erase`。查询分别使用 `contains_key` 和 `contains`。

## 负载与校验

每组使用 1、2、4、8、16 个线程，每个线程执行 65,536 次操作。CSV 中的
`Mops_s` 表示每秒百万次操作，包含失败的尝试。`inserts`、`erases` 和
`hits` 分别统计成功插入、成功删除和查询命中的次数。

- 基本操作按相同的随机顺序访问共享键。各线程竞争插入和删除偶数键，另测重复插入、查询命中，以及在非空表中查询和删除不存在的奇数键。
- 混合负载从空表开始，交叉测试 3 种读取比例与 3 种热点范围。计时结束后校验成功插入数减去成功删除数等于剩余键数。
