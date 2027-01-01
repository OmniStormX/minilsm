export module minilsm.lsm_storage;


import minilsm.mem_table;
import std;
#include <bits/stdint-uintn.h>
// #include <stdlib.h>
namespace minilsm {

constexpr uint32_t target_sst_size = 2 << 20; // 2 MB
constexpr uint32_t num_memtable_limit = 0x3f;


struct lsm_storage_state {
    std::shared_ptr<mem_table> m_memtable;
    std::vector<std::shared_ptr<mem_table>> m_immutable_memtable;
    lsm_storage_state(uint64_t _id = 0): m_memtable(std::make_shared<mem_table>(_id))
    {}

    lsm_storage_state(std::shared_ptr<mem_table> mt): m_memtable(mt)
    {}
};

export class lsm_storage_inner {

    std::shared_ptr<const lsm_storage_state> state_;

    // 读锁
    mutable std::shared_mutex m_RWlock;
    

    mutable std::shared_mutex m_state_mu;

    uint64_t next_id{1};
public:

    lsm_storage_inner(): state_(std::make_shared<lsm_storage_state>(0)){
        // state_->m_memtable = std::make_shared<mem_table>(0ull);
    }

    void put(std::string_view key, std::string value) {
        bool need_freeze = false;
        {
            std::shared_lock<std::shared_mutex> lock(m_RWlock);
            state_->m_memtable->put(key, std::move(value));
            need_freeze = state_->m_memtable->approximate_size() >= target_sst_size;
        }
        if (need_freeze) {
            try_freeze();
        }
    }

    std::optional<std::string> get(std::string_view key) {
        {
            std::shared_lock<std::shared_mutex> lock(m_RWlock);
            auto result =  state_->m_memtable->get(key);

            if (result != std::nullopt) {
                return std::move(result);
            }
        }

        std::shared_ptr<const lsm_storage_state> snapshot;
        {
            std::shared_lock lock(m_state_mu);
            snapshot = state_;
        }

        for (auto imm_memtable: snapshot->m_immutable_memtable) {
            auto result = imm_memtable->get(key);
            if (result != std::nullopt) {
                return result;
            }
        }

        return std::nullopt;
    }


    void erase(std::string_view key) {
        bool need_freeze = false;
        {

            std::shared_lock<std::shared_mutex> lock(m_RWlock);
            state_->m_memtable->remove(key);
            if (state_->m_memtable->approximate_size() >= target_sst_size) {
                need_freeze = true;
            }
        }
        if (need_freeze) {
            try_freeze();
        }
    }


    void try_freeze() {
        std::unique_lock lock(m_state_mu);
        {
            std::shared_lock<std::shared_mutex> lock2(m_RWlock);
            if (state_->m_memtable->approximate_size() < target_sst_size) {
                return;
            }
        }

        freeze_memtable();
    }

    void freeze_memtable() {
        // 确认容量确实大于 target_sst_size
        uint64_t nextid = next_sst_id();
        auto new_mt = std::make_shared<mem_table>(nextid);

        {
            std::unique_lock lock2(m_RWlock);

            auto new_state = std::make_shared<lsm_storage_state>(new_mt);
            new_state->m_immutable_memtable = state_->m_immutable_memtable;
            new_state->m_immutable_memtable.insert(new_state->m_immutable_memtable.begin(), state_->m_memtable);
            state_ = new_state;
        }
    }

    void flush() {

    }

    void compact() {

    }

    uint64_t next_sst_id() {
        return next_id++;
    }
};

}