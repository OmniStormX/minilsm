module;
#include "skiplist.h"


export module minilsm.mem_table;


namespace minilsm {
    
static uint64_t sequence = 0;
struct internal_key {
    std::string raw_value;

    internal_key(std::string& _k) {

    }   
};
    
class mem_table {

    using skiplist_ = skiplist<std::string, std::string>;
public:
    

    void put() {

    }

    std::string get() {

    }



};
}
