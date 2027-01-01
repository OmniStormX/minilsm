module;
#include "marked_atomic_ptr.hpp"
#include <concepts>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

export module skip_node;

//  0：0
//  1：0 --------------> 6 --------------> 10
//  2：0 --------------> 6 -----> 8 -----> 10
//  3：0 -----> 4 -----> 6 -----> 8 -----> 10



export template<typename T>
concept SkiplistKey = requires(const T&a, const T& b) {
    {a < b} -> std::convertible_to<bool>;
    {a == b} -> std::convertible_to<bool>;
};

export template<SkiplistKey key, typename value>
struct skip_node {

    using node_type = skip_node<key, value>;
    using node_ptr = skip_node<key, value>*;
    using marked_ptr_ = marked_ptr<node_type, 1>;
    using atomic_marked_ptr_ = atomic_marked_ptr<node_type, 1>;

    key key_{};
    value value_{};
    std::vector<atomic_marked_ptr_> next;
    
    skip_node(key&& _key, value&& _value, uint32_t _height): 

        key_(std::move(_key)), 
        value_(std::move(_value)),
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


export template<typename T>
inline constexpr bool is_skip_node_v = false;

export template<typename Key, typename Value>
inline constexpr bool is_skip_node_v<skip_node<Key, Value>> = true;


export template<typename T>
concept hasto02x = requires(T& a) {
    {a.to02x()} -> std::same_as<std::string>;
};
