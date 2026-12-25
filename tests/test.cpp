#include <atomic>
#include <iostream>
#include <stop_token>
#include <thread>
#include <barrier>

alignas(64) std::atomic<bool> a{false};
alignas(64) std::atomic<bool> b{false};

constexpr int total = 100000;
int count = 0;

bool r1, r2;

std::barrier bar(3);

void func1() {
    for (int i = 0; i < total; i++) {
        bar.arrive_and_wait();
        a.store(true, std::memory_order_release);
        r1 = b.load(std::memory_order_acquire);
        bar.arrive_and_wait();
    }
}

void func2() {
    for (int i = 0; i < total; i++) {
        bar.arrive_and_wait();
        b.store(true, std::memory_order_release);
        r2 = a.load(std::memory_order_acquire);
        bar.arrive_and_wait();
    }
}

// 复现一下由于 store buffer 以及指令重排优化导致的原子变量更改前后数据修改不同步的问题。




int main() {
    std::stop_source ctx;
    std::thread t1(func1), t2(func2);


    for (int i = 0; i < total; i++) {
        a.store(false);
        b.store(false);

        bar.arrive_and_wait();
        bar.arrive_and_wait();
        
        if (!r1 && !r2) {
            count++;
        }
    }


    t1.join();
    t2.join();
    
    std::cout << "Total test: " << total << '\n';
    std::cout << "Both zero: " << count << '\n';
}