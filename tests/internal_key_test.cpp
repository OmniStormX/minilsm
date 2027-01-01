// A module implementation unit can exercise internal_key without exporting it.
module minilsm.mem_table;
import std;

extern "C++" bool test_internal_key_order() {
    using namespace minilsm;
    const internal_key older("same", get_seq(), TypeWrite);
    const internal_key newer("same", get_seq(), TypeWrite);
    if (newer < older && !(older < newer) && newer != older) return true;
    std::cerr << "Expected the newer version of the same user key to sort first\n";
    return false;
}
