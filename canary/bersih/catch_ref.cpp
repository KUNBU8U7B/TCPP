#include <stdexcept>
int main() {
    try { throw std::runtime_error("x"); }
    catch (const std::exception& e) { return e.what()[0]; }   // referensi catch: aman
}
