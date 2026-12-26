// #include "skiplist.h"
// #include <cstdlib>
// #include <random>

// template<class Tp>
// struct skip_node {
//     using node_ptr = Tp;
//     using node_ = Tp;

//     node_ptr pre;
//     node_ptr next;

//     Tp data_;
//     skip_node(Tp _data): data_(_data) {
//     }
// };  

// template<typename Value>
// class skiplist {
// private:
    
//     double p_;

//     // 在数量级接近 100'000 时接近 log n 时间复杂度。
//     int MAX_HEIGHT = 16;

//     using node_v = skip_node<Value>;

//     std::vector<node_v> list;
// public: 

//     skiplist(double _p): p_(_p) {
        
//     }

//     void insert(Value value) {
        
//     }

//     void set_probability(double proba) {
//         this->p_ = proba;
//     }

//     // 返回插入节点所在的最大高度。
//     // 随机数种子线程唯一初始化。
//     int random_height() {
//         static thread_local std::mt19937 rng(std::random_device{}());

//         // 伯努利分布，用 thread_local 初始化
//         static thread_local std::bernoulli_distribution coin(p_);
        
//         int height = 0;
//         for (; height < MAX_HEIGHT && coin(rng); height++) {
//         }

//         return height;
//     }
// };


