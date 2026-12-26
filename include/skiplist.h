#include "epoch_manager.h"
#include <atomic>
#include <cstdint>
#include <random>

template<typename key, typename value>
struct skip_node {

    using node_ptr = skip_node<key, value>*;
    
    key key_;
    value value_;
    std::vector<std::atomic<node_ptr>> next;
    
    skip_node(key _key, value _value, uint32_t _height): 

        key_(_key), 
        value_(_value),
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
    typename key, 
    typename value, 
    typename compare = std::less<key>
>
class skiplist {
private:
    using node_ptr  =       skip_node<key, value>*;
    using node_     =       skip_node<key, value>;
    using guard_    =       minilsm::ebr::epoch_manager<node_>::guard;
    
    double p_ = 0.5;

    // 在数量级接近 100'000 时接近 log n 时间复杂度。
    static constexpr uint32_t MAX_HEIGHT = 16;
    

    node_ head;

    compare comp_;
public: 
    skiplist(): head(0, -1, MAX_HEIGHT) {
    }

    void set_p(double _p) {
        p_ = _p;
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

    bool find(key _k, std::vector<int>*pre, std::vector<int>*next) {
        // unimplement
    }


    // 返回插入节点所在的最大高度。
    // 随机数种子线程唯一初始化。
    int random_height() {
        static thread_local std::mt19937 rng(std::random_device{}());
        // 伯努利分布，用 thread_local 初始化
        static thread_local std::bernoulli_distribution coin(p_);
        
        int height = 0;
        for (; height < MAX_HEIGHT && coin(rng); height++) {
        }
        return height;
    }



};


