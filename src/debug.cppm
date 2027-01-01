module;

export module debug;
import std;



export template<typename... Args >
void debug(Args&& ... args) {
    std::size_t i = 0;
    ((std::cout << (i++ ? ", ": "") << args), ...);
    std::cout << "\n";
}

