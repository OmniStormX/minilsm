#include "epoch_manager.h"
#include "marked_atomic_ptr.hpp"
#include <concepts>
#include <cstdint>
#include <random>


//  0：0
//  1：0 --------------> 6 --------------> 10
//  2：0 --------------> 6 -----> 8 -----> 10
//  3：0 -----> 4 -----> 6 -----> 8 -----> 10
template<std::totally_ordered key, typename value>
struct skip_node {

    using node_type = skip_node<key, value>;
    using node_ptr = skip_node<key, value>*;
    using marked_ptr_ = marked_ptr<node_type, 1>;
    using atomic_marked_ptr_ = atomic_marked_ptr<node_type, 1>;

    key key_{};
    value value_{};
    std::vector<atomic_marked_ptr_> next;
    
    skip_node(key _key, value _value, uint32_t _height): 

        key_(_key), 
        value_(_value),
        next(_height)
    {
        for (std::size_t i = 0; i < next.size(); i++) {
            next[i].store(nullptr);
        }
    }
    
    skip_node(uint32_t _height): 
        next(_height)
    {
        for (std::size_t i = 0; i < next.size(); i++) {
            next[i].store(nullptr);
        }
    }
};  

// skiplist：
// 待支持的操作：
// 1. 插入
// 2. 删除
// 3. 范围查询
// 4. 获取最小元素
// 5. 获取最大元素
// 6. 判断某个元素是否存在
// 7. 跳表的大小。
// 8. 查询前驱。
// 9. 查询后继。
// 10. 有序遍历索引。
template<
    std::totally_ordered key, 
    typename value
>
class skiplist {
private:
    using node_ptr  =       skip_node<key, value>*;
    using node_     =       skip_node<key, value>;
    using guard_    =       minilsm::ebr::epoch_manager<node_>::guard;
    
    using marked_ptr_ =     node_::marked_ptr_;
    using atomic_marked_ptr_ =     node_::atomic_marked_ptr_;

    using manager_ = minilsm::ebr::epoch_manager<node_>;
    using context_ = minilsm::ebr::thread_context<manager_, node_>;
    
    // 在数量级接近 100'000 时接近 log n 时间复杂度。
    static constexpr uint32_t MAX_HEIGHT = 16;
    
    double m_p = 0.5;

    node_ m_head;

public: 
    skiplist(): m_head(MAX_HEIGHT) {
    }

    void set_p(double _p) {
        m_p = _p;
    }

    bool insert(key _k, value _v) {
        // node_ptr new_node = new node_(_k, _v, random_height());
        // node_ptr cur = &head;
        // node_ptr update[MAX_HEIGHT];
        // {
        //     guard_ g;
        //     // 注意 std::size_t 整数下溢。
        //     for (std::size_t i = MAX_HEIGHT; i-- > 0;) {
        //         node_ptr _next = cur->next[i].load();
        //         while (_next != nullptr && _next->key_ < _k) {
        //             cur = _next;
        //             _next = cur->next[i].load();
        //         }
        //         update[i] = cur;
        //     }
            
        //     for (std::size_t i = 0; i < new_node->next.size(); i++) {
        //         new_node->next[i].store(update[i]->next[i].load());
        //         update[i]->next[i].store(new_node);
        //     }
        // }
    }

    bool erase(key _k) {
        // node_ptr cur = &head;
        // guard_ g;
        // node_ptr update[MAX_HEIGHT];
        // for (std::size_t i = MAX_HEIGHT; i-- > 0;) {
        //     node_ptr _next = cur->next[i].load();
        //     while (_next != nullptr && _next->key_ < _k) {
        //         cur = _next;
        //         _next = cur->next[i].load();
        //     }
        //     update[i] = cur;
        // }
        

    }

    using splice = std::array<node_ptr, MAX_HEIGHT>;

    // // 使用 find 必须在 EBR context pin 周期内。
    // bool find(key _k, splice*preds, splice*succs) {
    //     retry:
    //     // 乐观锁重试。
    //     node_ptr pred = &m_head;
    //     for (int i = MAX_HEIGHT - 1; i >= 0; i--) {
    //         auto [pred_marked, cur] = pred->next[i].raw();
            
    //         if (pred_marked) {
    //             goto retry;
    //         }
            
    //         while (cur != nullptr) {

    //             auto link = cur->next[i].load();

    //             bool is_marked = link.bits() != 0;
    //             node_ptr succ = link.ptr();
    //             if (is_marked) {
    //                 marked_ptr_ expected(cur, 0);
    //                 marked_ptr_ desired(succ, 0);
                    
    //                 if (!pred->next[i].compare_exchange_strong(expected, desired)) {
    //                     // TODO: context 重入是否要处理
    //                     goto retry;
    //                 }
    //                 cur = succ;
    //                 continue;
    //             }
    //             if (!m_cmp(cur->key_, _k)) {
    //                 break;
    //             }
    //             pred = cur;
    //             cur = succ;
    //         }
    //         preds[i] = pred;
    //         succs[i] = cur;
    //     }
    //     return succs[0] != nullptr && succs[0]->key_ == _k;
    // }

    /**
     * @brief 查询 _k 元素所处的窗口，使用 find 前必须先 ctx.pin()
     * 
     * @param _k 
     * @param preds 
     * @param succs 
     * @return true 
     * @return false 
     */
    bool find(key _k, splice*preds, splice*succs) { 
    retry:
        node_ptr pred = &m_head, cur, succ;

        for (int i = MAX_HEIGHT - 1; i >= 0; i--) {
            auto [pred_is_marked, cur] = pred->next[i].get();

            if (pred_is_marked) {
                // return find(_k, preds, succs);
                goto retry;
            }

            while (true) {
                if (cur == nullptr) 
                    break;
    
                auto [is_marked, succ] = cur->next[i].get();
    
                if (is_marked) {
                    // cas 交换
                    marked_ptr_ expected(cur, 0);
                    marked_ptr_ desired(succ, 0);
                    
                    if (!pred->next[i].compare_exchange_strong(expected, desired)) {
                        // return find(_k, preds, succs);
                        goto retry;
                    }
                    // CAS successful.
                    cur = succ;
                    continue;
                }

                // unmarked
                // cur->key_ < _k
                if (cur->key_ < _k) {
                    pred = cur;
                    cur = succ;
                } else {
                    break;
                }  
            }
            (*preds)[i] = pred;
            (*succs)[i] = cur;
        }

        return ((*succs)[0] != nullptr && (*succs)[0]->key_ == _k);
    }

    // 返回插入节点所在的最大高度。
    // 随机数种子线程唯一初始化。
    int random_height() {
        static thread_local std::mt19937 rng(std::random_device{}());
        // 伯努利分布，用 thread_local 初始化
        static thread_local std::bernoulli_distribution coin(m_p);
        
        int height = 0;
        for (; height < MAX_HEIGHT && coin(rng); height++) {
        }
        return height;
    }
    
};


