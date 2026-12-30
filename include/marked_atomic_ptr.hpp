#pragma once

#include <atomic> 
#include <cassert>
#include <cstdint>
#include <sys/types.h>
#include <utility>

template<typename T,  std::uintptr_t Bitmask>
class marked_ptr {
    static_assert(
        (Bitmask & (alignof(T) - 1)) == Bitmask,
        "Insufficient alignment for pointer tagging"
    );

    std::uintptr_t m_addr;
    
    using value_ptr = T*;
    using value = T;

public:
    marked_ptr(T* base_addr): 
        m_addr(reinterpret_cast<std::uintptr_t>(base_addr)) {
        assert((m_addr & (Bitmask)) == 0);
    }

    marked_ptr(T* base_addr, std::uintptr_t mask): 
        m_addr(reinterpret_cast<std::uintptr_t>(base_addr) | mask) 
    {}

    std::uintptr_t raw() {
        return m_addr;
    }

    std::uintptr_t bits() {
        return m_addr & Bitmask;
    }

    value_ptr ptr() const noexcept {
        return reinterpret_cast<value_ptr>(m_addr & (~Bitmask));
    }

    friend marked_ptr operator^(marked_ptr ptr, std::uintptr_t mask) {
        return marked_ptr(ptr.m_addr ^ mask);
    }
    
    friend marked_ptr operator|(marked_ptr ptr, std::uintptr_t mask) noexcept {
        return marked_ptr(ptr.m_addr | mask);
    }

    friend marked_ptr operator&(marked_ptr ptr, std::uintptr_t mask) noexcept {
        return marked_ptr(ptr.m_addr & mask);
    }
    
    friend marked_ptr& operator^=(marked_ptr& ptr, std::uintptr_t mask) noexcept {
        ptr.m_addr ^= mask;
        return ptr;
    }
    
    friend marked_ptr& operator|=(marked_ptr& ptr, std::uintptr_t mask) noexcept {
        ptr.m_addr |= mask;
        return ptr;
    }
    
    friend marked_ptr& operator&=(marked_ptr& ptr, std::uintptr_t mask) noexcept{
        ptr.m_addr &= mask;
        return ptr;
    }

    friend bool operator==(const marked_ptr& a, const marked_ptr& b) noexcept{
        return a.m_addr == b.m_addr;
    }

    value* operator->() const noexcept{
        return ptr();
    }

    
};

template<typename T, std::uintptr_t BitMask>
class atomic_marked_ptr {

private:
    using _marked_ptr = marked_ptr<T, BitMask>;
    
    std::atomic<_marked_ptr> m_ptr;
public:

    atomic_marked_ptr(T* _ptr): m_ptr(_ptr) {
    }   

    atomic_marked_ptr(): m_ptr(nullptr){
    }

    bool is_null() {
        return m_ptr.load() == nullptr;
    }

    // 返回：1. 是否 marked. 2. 指针
    std::pair<bool, T*> get() {
        _marked_ptr ptr = m_ptr.load();
        return {
            static_cast<bool>(ptr.bits()),
            static_cast<T*>(ptr.ptr())
        };
    }

    bool is_marked() {
        return static_cast<bool>(m_ptr.load().bits());
    }

    T* unmarked_ptr() {
        return static_cast<T*>(m_ptr.load() & (~BitMask));
    }
    
    inline T* raw() const {
        return static_cast<T*>(m_ptr.load());
    }

    // 尝试一次打上标记，仅尝试一次，返回是否成功。
    bool try_mark() {
        assert(!is_null());
        _marked_ptr expected = m_ptr.load();
        if (expected.bits() & 1) {
            return false;
        }
        _marked_ptr desired = expected;
        desired |= 1;
        return m_ptr.compare_exchange_strong(
            expected,
            desired
        );
    }

    bool try_erase_mark() {
        assert(!is_null());
        _marked_ptr expected = m_ptr.load();
        if ((expected.bits() & 1) == 0) {
            return false;
        }
        _marked_ptr desired = expected;
        desired &= ~BitMask;
        return m_ptr.compare_exchange_strong(
            expected,
            desired
        );
    }

    inline bool compare_exchange_strong(
        _marked_ptr& expected, _marked_ptr desired, 
        std::memory_order __s = std::memory_order_seq_cst, std::memory_order __f = std::memory_order_seq_cst) {
        return m_ptr.compare_exchange_strong(expected, desired, __s, __f);
    }

    
    inline bool compare_exchange_weak(
        _marked_ptr& expected, _marked_ptr desired, 
        std::memory_order __s = std::memory_order_seq_cst, std::memory_order __f = std::memory_order_seq_cst) {
        return m_ptr.compare_exchange_weak(expected, desired, __s, __f);
    }

    inline _marked_ptr load(std::memory_order __s = std::memory_order_seq_cst) noexcept{
        return m_ptr.load(__s);
    }

    
    inline void store(_marked_ptr __ptr, std::memory_order __s = std::memory_order_seq_cst) noexcept {
        return m_ptr.store(__ptr, __s);
    }


};