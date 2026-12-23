// #pragma once

#include <atomic>
#include <cassert>
#include <cstddef>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>
template<typename Tp>
class shared_ptr {

private:
    using shared_ptr_ = shared_ptr<Tp>;

    struct obj {
        Tp data;
        std::atomic<int> count_{0};

        obj(Tp&& _data): data(std::move(_data)), count_(1) {
        }

        obj(const Tp& _data): data(_data), count_(1) {
        }
        
    };

    obj* obj_;
public:

    shared_ptr():obj_(nullptr)
    {};

    shared_ptr(const shared_ptr_& other): obj_(other.obj_) {
        // static_assert(ptr.obj_->count_.load(std::memory_order_acquire) > 0, 
        // "shared_ptr should have more than zero refers");
        if (obj_) {
            obj_->count_.fetch_add(
                1, std::memory_order_acq_rel);
        }
    }

    // 这里应该是重新 new 一个 obj 
    shared_ptr(const Tp& _data): 
        obj_(new obj(_data)) {

    }   

    // 右值应该成功移动构造，data 被清空
    shared_ptr(Tp&& _data): 
        obj_(new obj(std::move(_data))) {
    }


    ~shared_ptr() {
        reset();
    }

    // 使用 const 修斯类内函数可以让该函数可以被 const 变量调用。
    //下面的代码无法编译：
    //      const shared_ptr<int> p(100);
    //      std::cout << *p;

    Tp& operator*() const noexcept{
        return obj_->data;
    }


    void reset() noexcept {
        if (obj_ == nullptr)
            return;
        obj* old = obj_;
        obj_ = nullptr;

        if (old->count_.fetch_sub(
            1, std::memory_order_relaxed) == 1) {
            delete old;
            #ifdef TEST_SHARED_PTR
                std::cerr << "data delete." << std::endl;
            #endif
        }
    }

    shared_ptr_& operator=(const shared_ptr_& other) {
        // 防止自赋值导致自己被 delete 
        if (other.obj_ == obj_) {
            return *this;
        }
        // 这里如果先 reset 如果当前 ptr 指向的也是 other 可能会将 other 销毁
        // 所以应该先增加 other 计数防止 other 销毁。
        if (other.obj_) {
            other.obj_->count_.fetch_add(
                1, std::memory_order_relaxed
            );
        }
        reset();
        obj_ = other.obj_;
        return *this;
    }
};


// =============================== TEST ==========================================

void test(shared_ptr<int> _m) {
    std::cout << *_m << std::endl;
}

struct Tracked {
    inline static std::atomic<int> live{0};
    Tracked() { ++live; }
    Tracked(const Tracked&) { ++live; }
    Tracked(Tracked&&) noexcept { ++live; }
    Tracked& operator=(Tracked&&) noexcept = default;
    ~Tracked() { --live; }
};

void by_value(shared_ptr<int> p) { assert(*p == 42); }


void basic() {

    shared_ptr<int> a(1);
    { shared_ptr<int> b(a); assert(&*a == &*b); *b = 42; by_value(b); }
    const shared_ptr<int> c(100);
    assert(*a == 42);
}
void lifetime() {
    assert(Tracked::live == 0);
    { shared_ptr<Tracked> a(Tracked{}); assert(Tracked::live == 1);
      { shared_ptr<Tracked> b(a); assert(Tracked::live == 1); }
      assert(Tracked::live == 1); }
    assert(Tracked::live == 0);
}
void concurrent() {
    shared_ptr<Tracked> root(Tracked{});
    std::vector<std::thread> workers;
    for (int i=0;i<8;++i) workers.emplace_back([&root]{
        for(int j=0;j<10000;++j) { shared_ptr<Tracked> a(root); shared_ptr<Tracked> b(a); assert(&*a == &*b); }
    });
    for(auto& t:workers) t.join();
    assert(Tracked::live == 1);
}
int main() {
    basic(); lifetime(); concurrent(); assert(Tracked::live == 0);
    std::cout << "Runtime tests passed\n";
    using P = shared_ptr<int>;
    std::cout << std::boolalpha
      << "default constructible: " << std::is_default_constructible_v<P> << '\n'
      << "copy from mutable lvalue: " << std::is_constructible_v<P,P&> << '\n'
      << "copy from const: " << std::is_copy_constructible_v<P> << '\n'
      << "copy assignable: " << std::is_copy_assignable_v<P> << '\n'
      << "move constructible: " << std::is_move_constructible_v<P> << '\n'
      << "move assignable: " << std::is_move_assignable_v<P> << '\n'
      << "construct from int lvalue: " << std::is_constructible_v<P,int&> << '\n';
}
