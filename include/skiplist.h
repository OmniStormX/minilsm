#pragma once
#include <array>
#include <vector>
#include "epoch_manager.h"
#include "marked_atomic_ptr.hpp"
#include <concepts>
#include <cstdint>
#include <memory>
#include <random>
#include <print>

//  0：0
//  1：0 --------------> 6 --------------> 10
//  2：0 --------------> 6 -----> 8 -----> 10
//  3：0 -----> 4 -----> 6 -----> 8 -----> 10
template<typename T>
concept SkiplistKey = requires(const T&a, const T& b) {
    {a < b} -> std::convertible_to<bool>;
    {a == b} -> std::convertible_to<bool>;
};

template<SkiplistKey key, typename value>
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


template<typename T>
concept hasto02x = requires(T& a) {
    {a.to02x()} -> std::same_as<std::string>;
};

// skiplist：
// 待支持的操作：
// 1. 插入
// 2. 删除
// 4. 获取最小元素
// 5. 获取最大元素
// 6. 判断某个元素是否存在
// 7. 跳表的大小。
// 8. 查询前驱。
// 9. 查询后继。
// 10. 有序遍历索引。
template<
    SkiplistKey key, 
    typename value
>
class skiplist {
private:
    static constexpr uint32_t MAX_HEIGHT = 16;
    using node_ptr  =       skip_node<key, value>*;
    using node_     =       skip_node<key, value>;
    using guard_    =       minilsm::ebr::epoch_manager<node_>::guard;
    
    using marked_ptr_ =     node_::marked_ptr_;
    using atomic_marked_ptr_ =     node_::atomic_marked_ptr_;

    using manager_ = minilsm::ebr::epoch_manager<node_>;
    using context_ = minilsm::ebr::thread_context<manager_, node_>;
    
    // 在数量级接近 100'000 时接近 log n 时间复杂度。
    using splice = std::array<node_ptr, MAX_HEIGHT>;
    
    double m_p = 0.5;

    node_ m_head;


public: 
    skiplist(): m_head(MAX_HEIGHT){
    }

    void set_p(double _p) {
        m_p = _p;
    }

    bool contains(const key& k) {
        guard_ g;
        splice preds, succs;
        return find(k, &preds, &succs);
    }

    // 已存在的 key 保持原值，返回 false。
    bool insert(key _k, value _v) {
        splice preds, succs;
        int height = random_height();
        
        auto new_node = std::make_unique<node_>(_k, _v, height);

        {
            guard_ g;
retry_insert_find:
            if (find(_k, &preds, &succs)) {
                // 存在直接返回失败。
                return false;
            }
            //  debug
            // if constexpr (hasto02x<key>) 
            // {
            //     std::println("cur node key: {}", new_node->key_.to02x());

            //     if (succs[0] != nullptr) {
            //         std::println("succ node key: {}", succs[0]->key_.to02x());
            //     }
            // }
            new_node->next[0].store(succs[0]);
            // 插入第 0 层
            marked_ptr_ expected(succs[0], 0);
            node_ptr raw_new_node_ptr = new_node.get();
            marked_ptr_ desired(raw_new_node_ptr, 0);
            
            if (!preds[0]->next[0].compare_exchange_strong(
                expected, desired)) {
                goto retry_insert_find;
            }

            new_node.release();
            for (int i = 1; i < height; i++) {
            retry_upper_insert:
                auto [is_marked, old_succ] = raw_new_node_ptr->next[i].get();
                if (is_marked || (succs[i] && succs[i]->key_ == _k)) {
                    // 插入第 0 层后，就可能又其他线程对跳表进行删除这个节点。
                    return true;
                }

                // 后继发生变化时才需要更新。
                if (old_succ != succs[i]) {

                    marked_ptr_ old_link(old_succ, 0);
                    marked_ptr_ new_link(succs[i], 0);

                    if (!raw_new_node_ptr->next[i]
                            .compare_exchange_strong(old_link, new_link)) {
                        
                        // 自身链接发生变化，重新检查删除状态。
                        find(_k, &preds, &succs);
                        goto retry_upper_insert;
                    }
                }

                expected = marked_ptr_(succs[i], 0);
                desired = marked_ptr_(raw_new_node_ptr, 0);

                if (!preds[i]->next[i].compare_exchange_strong(expected, desired)) {
                    find(_k, &preds, &succs);
                    goto retry_upper_insert;
                }   

                if (raw_new_node_ptr->next[i].get().first) {
                    // 这里 find 是为了帮助物理删除。
                    find(_k, &preds, &succs);
                    return true;
                }
            }
        }
        return true;
    }

    bool erase(key _k) {
        splice preds;
        splice succs;

        {
            guard_ g;
            if (!find(_k, &preds, &succs)) {
                return false;
            }

            node_ptr cur = succs[0];
            for (int i = static_cast<int>(cur->next.size()) - 1; i > 0; i--) {
        retry_upper_erase:

                // if (is_marked) {
                //     goto retry;
                // }

                auto [is_marked, succ] = cur->next[i].get();

                if (is_marked) {
                    // find(_k, preds, succs);
                    // goto retry;
                    // 这里如果并发删除，删除的一瞬间 _k 存在，那么都可能返回成功。
                    continue;
                }

                marked_ptr_ expected(succ, false);
                marked_ptr_ desired(succ, true);
                if (!cur->next[i].compare_exchange_strong(expected, desired)) {
                    goto retry_upper_erase;
                }   
            }

        retry_bottom_erase:
            // if(!find(_k, &preds, &succs))
            //     return false;

            auto [is_marked, succ] = cur->next[0].get();

            if (is_marked) {
                return false;
            }
            
            marked_ptr_ expected(succ, false);
            marked_ptr_ desired(succ, true);
            if (!cur->next[0].compare_exchange_strong(expected, desired)) {
                goto retry_bottom_erase;
            }

            find(_k, &preds, &succs);
            manager_::retire(cur);
            return true;
        }
        

    }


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
        node_ptr pred = &m_head;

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

    std::optional<std::pair<key, value>> get(key _k) {
        splice preds, succs;
        if (find(_k, preds, succs) == false) {
            return std::nullopt;
        }
        return {succs[0].key_, succs[0]->value_};
    }


    std::optional<std::pair<key, value>> lower_bound(key _k) {
        splice preds, succs;
        find(_k, &preds, &succs);
        if (succs[0] == nullptr)
            return std::nullopt;

        return std::pair<key, value>{succs[0]->key_, succs[0]->value_};
    }

    // 返回插入节点所在的最大高度。
    // 随机数种子线程唯一初始化。
    int random_height() {
        static thread_local std::mt19937 rng(std::random_device{}());
        // 伯努利分布，用 thread_local 初始化
        static thread_local std::bernoulli_distribution coin(m_p);
        
        int height = 1;
        for (; height < static_cast<int>(MAX_HEIGHT) && coin(rng); height++) {
        }
        return height;
    }

};


