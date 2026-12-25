#include <atomic>
#include <barrier>
#include <iostream>
#include <thread>

constexpr int total = 100000;
std::barrier sync_point(3);

std::atomic<int> data = 0;
std::atomic<bool> a{true};
int count = 0;
void func1() {
    for (int i = 0; i < total; ++i) {
        sync_point.arrive_and_wait();
        data.store(1, std::memory_order_relaxed);
        a.store(false, std::memory_order_relaxed);
        sync_point.arrive_and_wait();
    }
}

void func2() {
    for (int i = 0; i < total; ++i) {
        sync_point.arrive_and_wait();
        while (a.load(std::memory_order_relaxed)) {

        }
        if (data.load(std::memory_order_relaxed) == 0) {
            count++;
        }
        sync_point.arrive_and_wait();

        data.store(0, std::memory_order_relaxed);
        a.store(true, std::memory_order_relaxed);
    }
}

int main() {
    std::thread t1(func1), t2(func2);
    for (int i = 0; i < total; ++i) {
        sync_point.arrive_and_wait();
        sync_point.arrive_and_wait();

    }
    t1.join();
    t2.join();
    std::cout << "Both zero: " << count << "/" << total << '\n';
}
