module;
#include <cstring>
#include <cassert>
#include <cstdint>
#include "skiplist.h"

export module minilsm.mem_table;
import std;
import debug;


namespace minilsm {

static std::atomic<uint64_t> sequence = 0;
constexpr uint64_t sequence_max = (1ull << 54) - 1;

// 随着 seq 增加，得到的 seq 真实输出减少，从而最近操作的 op 最先被看到。
uint64_t get_seq() {
    // 只分配唯一版本号，节点内容由跳表的链接 CAS 发布。
    const auto seq = sequence.fetch_add(1, std::memory_order_relaxed);
    assert(seq <= sequence_max);
    return ~seq & sequence_max;
}


enum OpType: uint8_t{
    TypeWrite = 0x0,
    TypeDelete = 0x01,
};

constexpr std::size_t SEQ_LEN = 7;
constexpr std::size_t TYP_LEN = 1;
constexpr std::size_t BACK_LEN = 8;
struct internal_key {
    std::string raw_;
    // structure [data | seq 7 byte | type 1 byte]
    internal_key(){};

    internal_key(std::string_view user_key, uint64_t sequence_num, OpType op_type) {
        raw_.resize(user_key.size() + BACK_LEN);
        int l = user_key.size();
        if (l > 0) {
            std::memcpy(raw_.data(), user_key.data(), user_key.size());
        }
        sequence_num = (sequence_num << 8) | static_cast<uint64_t>(op_type);
        for (int i = 7; i >= 0; i--) {
            raw_[i + l] = static_cast<char>(sequence_num & 0xff);
            sequence_num >>= 8;
        }
    }

    friend bool operator==(const internal_key& a, const internal_key& b) = default;

    friend bool operator<(const internal_key &a, const internal_key& b) {
        std::string_view ukey_a(a.raw_.data(), a.raw_.size() - BACK_LEN);
        std::string_view ukey_b(b.raw_.data(), b.raw_.size() - BACK_LEN);
        if (ukey_a != ukey_b) {
            return ukey_a < ukey_b;
        }
        std::string_view seq_a(a.raw_.data() + a.raw_.size() - BACK_LEN, BACK_LEN);
        std::string_view seq_b(b.raw_.data() + b.raw_.size() - BACK_LEN, BACK_LEN);
        return seq_a < seq_b;
    }




    OpType get_optype() {
        return static_cast<OpType>(raw_[raw_.size() - 1]);
    }

    std::string_view get_value() {
        // return raw_.substr(0, raw_.size() - BACK_LEN);
        return std::string_view(raw_.data(), raw_.size() - BACK_LEN);
    }

    // only used in debug.
    std::string to02x() {
        std::string pre = raw_.substr(0, raw_.size() - BACK_LEN);
        for (int i = raw_.size() - BACK_LEN; i < raw_.size(); i++) {
            pre.append(std::format("{:02x}", raw_[i]));
        }
        return pre;
    }

    std::size_t size() {
        return raw_.size();
    }
};


export class mem_table {

    using skip_node_ = skip_node<internal_key, std::string>;
    using skiplist_ = skiplist<internal_key, std::string>;

    skiplist_ list;

    std::atomic<uint32_t> approximate_size_{0};

public:
    const uint64_t sst_id;

    mem_table(): sst_id(0)
    {}

    mem_table(uint64_t _sst_id): sst_id(_sst_id)
    {}

    void put(std::string_view user_key, std::string value) {
        internal_key i_key = internal_key(user_key, get_seq(), OpType::TypeWrite);
        const uint64_t bytes = i_key.size() + value.size();
        list.insert(std::move(i_key), std::move(value));

        approximate_size_.fetch_add(bytes, std::memory_order_relaxed);
    }

    // 删除或未命中时返回 std::nullopt
    std::optional<std::string> get(std::string_view user_key) {
        // 构造 key，不要更新 sequence key
        internal_key i_key = internal_key(user_key, 0, OpType::TypeWrite); 
        auto result = list.lower_bound(i_key);
        if (!result.valid()) {
            return std::nullopt;
        }
        auto ptr = result.get();
        if (ptr->key_.get_optype() == OpType::TypeDelete) {
            return std::nullopt;
        }

        if (ptr->key_.get_value() != user_key) {
            return std::nullopt;
        }
        return result.get()->value_;
    }

    void remove(std::string_view user_key) {
        internal_key i_key = internal_key(user_key, get_seq(), OpType::TypeDelete); 
        const uint64_t bytes = i_key.size();
        list.insert(std::move(i_key), "");
        approximate_size_.fetch_add(bytes, std::memory_order_relaxed);
    }

    std::size_t approximate_size() {
        return approximate_size_.load(std::memory_order_relaxed);
    }
};
}