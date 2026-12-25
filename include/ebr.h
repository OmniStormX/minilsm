#pragma once


class ebr {

    

public:

    // 进入被保护的临界区
    void pin() {

    }


    // 离开临界区
    void unpin() {
        
    }

    // 释放回收节点
    void retire() {

    }

    // 尝试推进全局 epoch 
    bool try_advance() {
        
    }

    // 释放满足条件的退休节点
    void collect() {

    }
};