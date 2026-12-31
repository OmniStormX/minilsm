module;
#include "skiplist.h"
#include <cstring>
#include <cassert>


export module minilsm.mem_table;


namespace minilsm {
    
static std::atomic<uint64_t> sequence = 0;
constexpr uint64_t sequence_max = (1ull << 54) - 1;

// 随着 seq 增加，得到的 seq 真实输出减少，从而最近操作的 op 最先被看到。
uint64_t get_seq() {
    uint64_t seq = sequence.fetch_add(1, std::memory_order_acq_rel); 
    assert(seq == sequence_max);
    return ~seq & sequence_max;
}


enum OpType: uint8_t{
    TypeWrite = 0x0,
    TypeDelete = 0x01,
};

struct internal_key {
    std::string raw_;
    // structure [data | seq 8 byte | type 1 byte]
    internal_key(std::string_view user_key, uint64_t sequence_num, OpType op_type) {
        raw_.resize(user_key.size() + sizeof(uint64_t) + sizeof(uint8_t));
        if (user_key.size() > 0) {
            std::memcpy(raw_.data(), user_key.data(), user_key.size());
        }
        std::size_t l = user_key.size();
        for (int i = 0; i < 8; i++) {
            raw_[i + l] = static_cast<char>(sequence_num >> ((7 - i) * 8) & 0xff);
        }
        raw_[8 + l] = static_cast<char>(uint8_t(op_type));
    }

    friend auto operator<=>(const internal_key& a, const internal_key& b) {
        return a.raw_ <=> b.raw_;
    }

    friend bool operator==(const internal_key& a, const internal_key& b) = default;



    OpType get_optype() {
        return static_cast<OpType>(raw_[raw_.size() - 1]);
    }

    std::string get_value() {
        return raw_.substr(0, raw_.size() - sizeof(uint64_t) - sizeof(uint8_t));
    }
};
    
class mem_table {
    
    using skiplist_ = skiplist<internal_key, std::string>;

    skiplist_ list;
public:

    void put(std::string user_key, std::string value) {
        internal_key i_key = internal_key(std::move(user_key), get_seq(), OpType::TypeWrite);

        list.insert(i_key, value);
    }

    // 删除或者无 >= target 均会返回 nullopt
    std::optional<std::string> get(std::string user_key) {
        // 构造 key
        internal_key i_key = internal_key(user_key, sequence_max, OpType::TypeWrite); 

        auto result = list.lower_bound(i_key);
        if (result == std::nullopt) {
            return std::nullopt;
        }
        if (result->first.get_optype() == OpType::TypeDelete) {
            return std::nullopt;
        }

        if (result->first.get_value() != user_key) {
            return std::nullopt;
        }
        return result->second;
    }

    void remove(std::string user_key) {
        internal_key i_key = internal_key(user_key, get_seq(), OpType::TypeDelete); 
        list.insert(i_key, "");
    }

    
};
}
