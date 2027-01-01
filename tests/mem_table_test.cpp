#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <string_view>

import minilsm.mem_table;

bool test_internal_key_order();

namespace {
using minilsm::mem_table;
using namespace std::string_literals;

bool expect(mem_table& table, const std::string& key,
            std::optional<std::string> expected) {
    auto it = table.get(key);
    std::optional<std::string> actual;
    if (it.valid()) actual = it.get()->value_;
    if (actual == expected) return true;
    auto format = [](const auto& value) {
        return value ? "'" + *value + "'" : "<missing>"s;
    };
    std::cerr << "get('" << key << "') expected " << format(expected)
              << ", got " << format(actual) << '\n';
    return false;
}

bool mixed(mem_table& table) {
    std::map<std::string, std::string> model;
    for (int i = 0; i < 320; ++i) {
        const auto key = std::to_string((i * 7) % 13);
        if (i % 4 == 0) {
            table.remove(key);
            model.erase(key);
        } else {
            model[key] = std::to_string(i);
            table.put(key, model.at(key));
        }
        for (int j = 0; j < 13; ++j) {
            const auto probe = std::to_string(j);
            std::optional<std::string> expected;
            if (model.contains(probe)) expected = model.at(probe);
            if (!expect(table, probe, expected)) {
                std::cerr << "after operation " << i << " on " << key << '\n';
                return false;
            }
        }
    }
    return true;
}

bool run(std::string_view name) {
    if (name == "internal_key_order") return test_internal_key_order();
    mem_table table;
    if (name == "missing") return expect(table, "k", std::nullopt);
    if (name == "roundtrip") {
        table.put("k", "v");
        return expect(table, "k", "v");
    }
    if (name == "empty") {
        table.put("", "");
        return expect(table, "", "");
    }
    if (name == "binary") {
        table.put("a\0b"s, "v\0x"s);
        return expect(table, "a\0b"s, "v\0x"s);
    }
    if (name == "overwrite") {
        table.put("k", "old");
        table.put("k", "new");
        return expect(table, "k", "new");
    }
    if (name == "remove") {
        table.put("k", "v");
        table.remove("k");
        return expect(table, "k", std::nullopt);
    }
    if (name == "reinsert") {
        table.remove("k");
        table.remove("k");
        if (!expect(table, "k", std::nullopt)) return false;
        table.put("k", "new");
        return expect(table, "k", "new");
    }
    if (name == "neighbors") {
        table.put("c", "right");
        table.put("a", "left");
        return expect(table, "b", std::nullopt) &&
               expect(table, "d", std::nullopt) &&
               expect(table, "a", "left") && expect(table, "c", "right");
    }
    if (name == "binary_prefix") {
        table.put("a", "short");
        table.put("a\0"s, "long");
        return expect(table, "a", "short") && expect(table, "a\0"s, "long");
    }
    if (name == "isolation") {
        mem_table other;
        table.put("k", "first");
        other.put("k", "second");
        table.remove("k");
        return expect(other, "k", "second") && expect(table, "k", std::nullopt);
    }
    if (name == "mixed") return mixed(table);
    std::cerr << "Unknown case: " << name << '\n';
    return false;
}
}

int main(int argc, char** argv) {
    return argc == 2 && run(argv[1]) ? 0 : 1;
}
