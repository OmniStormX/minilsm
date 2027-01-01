module;
#include "epoch_manager.h"

export module iterator;
import skip_node;

export template<typename node>
// node 必须是满足 skip_node 封装的类型的
requires is_skip_node_v<node>
class iterator {

    using guard_ = minilsm::ebr::epoch_manager<node>::guard;
    using node_ptr = node*;

    guard_ guard;

    node_ptr ptr;
public:
    
    // iterator() {};
    // 强制要求移动构造。
    explicit iterator(guard_&& _g, node_ptr _p): guard(std::move(_g)), ptr(_p)
    {
    }

    explicit iterator(): guard({guard_::noop}), ptr(nullptr) {
        
    }

    iterator(iterator&& other) noexcept
        : guard(std::move(other.guard)),
          ptr(std::exchange(other.ptr, nullptr))
    {}
    

    bool valid() {
        return ptr != nullptr;
    }
    
    node_ptr get() {
        return ptr;
    }


    node_ptr next() {
        if (ptr == nullptr)
            return nullptr;
        ptr = ptr->next[0];
    }
};