export module minilsm.lsm_storage;
import minilsm.mem_table;
import std;

namespace minilsm {


export class lsm_storage {

    mem_table m_memtable;

    mem_table m_immutable_memtable;

    
public:

    void put(std::string_view key, std::string value) {
        m_memtable.put(key, std::move(value));
    }

    std::optional<std::string> get(std::string_view key) {
        auto iter = m_memtable.get(key);
        if (!iter.valid()) {
            return std::nullopt;
        }
        return iter.get()->value_;
    }
};

}