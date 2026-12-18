#include <cstdlib>
void* buat(std::size_t n) { return malloc(n); }   // malloc di helper → aman
int main() { void* p = buat(64); std::free(p); return 0; }
