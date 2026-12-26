#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <cassert>

namespace minilsm::ebr {
    constexpr int kCacheLine = 64;
    
    constexpr int kPinningsBetweenCollect = 128;
    static constexpr uint32_t kBaseInterval = kPinningsBetweenCollect;
    static constexpr uint32_t kMaxInterval = 4096;

    constexpr uint32_t calculate_interval(uint32_t threads) noexcept {
        return kBaseInterval * std::clamp<uint32_t>(
            threads, 1, kMaxInterval / kBaseInterval);
    }

    template<typename Manager, typename RetiredNode>
    struct thread_context;
    
    template<typename RetiredNode>
    struct retired_entry {
        RetiredNode* node;
        uint64_t epoch;
    };
    
    // 缓存行优化
    template<typename RetiredNode>
    struct alignas(kCacheLine) local_state {
        // 类似读写锁，支持可重入，因为 thread_context 访问必然是同一系统线程。
        // 所以不存在线程竞态，不需要使用 atomic 字段。
        uint32_t pin_count{0};
    
        uint32_t operation_count{0}; // 操作数
        uint32_t collect_interval{kBaseInterval};
    
        std::vector<retired_entry<RetiredNode>> retired{};
    };
    
    
    // 线程 context 状态
    enum class State: uint8_t{
        UNREGISTERED, // 未注册，可复用
        REGISTERING,  // 注册中，此时不可被扫描线程扫描发现并使用。
        INACTIVE,     // 已注册，但是还未进入临界区
        ACTIVE  ,     // 已注册，且进入了临界区                                                       
    };
    
    
    
    template<typename Manager, typename RetiredNode>
    struct alignas(kCacheLine) shared_state {
        // state 可能被 epoch_manager 访问。
        // 存在数据竞态，所以必须使用原子操作。
    
        thread_context<Manager, RetiredNode>* next{nullptr};
    
        std::atomic<State> state{State::UNREGISTERED};
    
        std::atomic<uint64_t> epoch{0};
    };
    
    
    template<typename Manager, typename RetiredNode>
    struct thread_context {
        shared_state<Manager, RetiredNode> shared;
        local_state<RetiredNode> local;
    
        // 进入临界区
        void pin() {
            local.pin_count++;
            if (local.pin_count != 1) {
                return;
            }
    
            // 设置为 global_epoch 
            uint64_t current = Manager::current_epoch();
    
            shared.epoch.store(current, std::memory_order_seq_cst);
            // 原子切换。
            shared.state.store(
                State::ACTIVE, 
                std::memory_order_seq_cst
            );
        }
    
        // 进入临界区
        void unpin() {
            assert(local.pin_count > 0);
            local.pin_count--;
            if (local.pin_count != 0) {
                return;
            }
            
            shared.state.store(
                State::INACTIVE, 
                std::memory_order_release
            );
            if (local.retired.size() > 0 && ++local.operation_count >= local.collect_interval) {
                local.operation_count = 0;
                local.collect_interval = Manager::collect_interval();
                Manager::try_advance_epoch();
                Manager::collect();
            }
        }
    };
    
    template<typename RetiredNode>
    class epoch_manager {
    
    private:
        using node_ = RetiredNode;
        using context_ = thread_context<epoch_manager<RetiredNode>, node_>;
    
        friend context_;
        // 全局 epoch 计数器
        inline static std::atomic<uint64_t> global_epoch{0}; 
    
        inline static std::atomic<context_*> head_{nullptr};
        
        inline static std::atomic<uint32_t> thread_number{0};
    
        // RAII 线程声明周期管理器。
        struct thread_guard {
            context_* ctx;
    
            thread_guard(const thread_guard&) = delete;
            thread_guard& operator=(const thread_guard&) = delete;
    
            thread_guard(): ctx(register_thread()) {
                const auto n = thread_number.fetch_add(1, std::memory_order_relaxed) + 1;
                ctx->local.collect_interval = calculate_interval(n);
            }
    
            ~thread_guard() {
                unregister(ctx);
                thread_number.fetch_sub(1, std::memory_order_relaxed);
            }
        };
    
        static context_* register_thread() {
            if (context_* ctx = recycle(); ctx != nullptr) {
                ctx->shared.state.store(State::INACTIVE, std::memory_order_release);
                return ctx;
            }
            
            // 不可复用时，context 链表直接头插
            context_* ctx = new context_{};
            ctx->shared.state.store(State::INACTIVE, std::memory_order_relaxed);
            ctx->shared.next = head_.load(std::memory_order_relaxed);
            // 头插
            // compare_exchange_weak 修改失败会修改自动覆盖 expected 值
    
            while(!head_.compare_exchange_weak(
                ctx->shared.next,
                ctx,
                std::memory_order_release,
                std::memory_order_relaxed
            )) {};
            return ctx;        
        }
    
        
        /**
         * @brief 尝试复用未使用的 context
         * 
         * @return context_* 返回 context 指针，不存在可复用指针则返回 nullptr
         */
        static context_* recycle() {
            context_* curr = head_.load(std::memory_order_acquire);
            
            while (curr != nullptr) {
                if (curr->shared.state.load(std::memory_order_relaxed) == State::UNREGISTERED) {
                    State expected = State::UNREGISTERED;
                    // UNREGISTERED -> INACTIVE 这个过程的流转。
                    // 这里推荐修改成 strong，避免由于硬件原因跳过了一个本来可以复用的 context。
                    // weak 通常都配置循环重试使用。
                    if (curr->shared.state.compare_exchange_strong(
                        expected, 
                        State::REGISTERING, 
                        std::memory_order_acquire, 
                        std::memory_order_relaxed)
                    )
                        // 这里只是返回暂存 context
                        return curr;
                }
                curr = curr->shared.next;
            }   
            return nullptr;
        }
    
        static void unregister(context_* ctx) {
            // 这里相当于发布结果。
            // UNREGISTERED -> INACTIVE 这个过程的流转。
            // ctx->local.pin_count = 0;
            assert(ctx->local.pin_count == 0);
            // retired 先保留，等待后续安全后进行回收。
            ctx->shared.state.store(State::UNREGISTERED, std::memory_order_release);
        }

                // desperate：暂时请勿使用该函数。
        static void shutdown() {
            context_* cur = head_.exchange(
                nullptr,
                std::memory_order_acq_rel
            );
            
            assert(
                cur->shared.state.load(std::memory_order_acquire)
                == State::UNREGISTERED
            );

            assert(cur->local.pin_count == 0);
            while (cur != nullptr) {
                context_* next = cur->shared.next;
                for (const auto& garbage: cur->local.retired) {
                    delete garbage.node;
                }
                delete cur;
                cur = next;
            }
    
        }
        

        static void collect() {
            context_* ctx = local().ctx;
            uint64_t current = global_epoch.load(std::memory_order_acquire);
            
            auto& retired = ctx->local.retired;
            if (retired.empty()) {
                return;
            }
    
            if (current - retired.front().epoch < 2) {
                return;
            }
    
            std::size_t write = 0;
            for (std::size_t i = 0; i < retired.size(); i++) {
                if (current - retired[i].epoch >= 2) {
                    delete retired[i].node;
                } else {
                    retired[write++] = retired[i];
                }
            }
            retired.resize(write);
        }
    
    
    public:
        epoch_manager() = delete;
    
        ~epoch_manager() = delete;
    
        static uint32_t collect_interval() noexcept {
            return calculate_interval(thread_number.load(std::memory_order_relaxed));
        }


        struct guard {
            context_* ctx;
    
            guard(): ctx(local().ctx) {
                ctx->pin();
            }
    
    
            ~guard() {
                ctx->unpin();
            }
    
    
            guard(const guard&) = delete;
            guard operator=(const guard&) = delete;
    
            guard(guard&&) = delete;
            guard& operator=(guard&&) = delete;
        };
    
        static thread_guard& local() {
            static thread_local thread_guard ctx_guard = thread_guard();
            return ctx_guard;
        }
    
        static bool try_advance_epoch() {
            // 先查询 current 再查询 cur，因为目前是头插。
            uint64_t current = global_epoch.load(std::memory_order_acquire);
            context_* cur = head_.load(std::memory_order_acquire);
            while (cur != nullptr) {
                // 判断 epoch 都为当前 global_epoch 或者状态不为 ACTIVE
                // 注意判断条件这里，因为 pin 和 unpin 都是先更新 epoch 再更新状态，所以这里最好逆向判断。
                if (cur->shared.state.load(std::memory_order_acquire) == State::ACTIVE && 
                    cur->shared.epoch.load(std::memory_order_acquire) != current) 
                    return false;
                
                cur = cur->shared.next;
            }
    
            return global_epoch.compare_exchange_strong(
                current, 
                current + 1, 
                std::memory_order_seq_cst,
                std::memory_order_relaxed);
        }
    
        static uint64_t current_epoch() {
            return global_epoch.load(std::memory_order_acquire);
        }
    
    
        static void retire(node_* node) {
            local().ctx->local.retired.push_back({node, current_epoch()});
        }
    
    

    };
}



