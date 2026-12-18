// canary lintas-berkas (RUSAK): memori dari fungsi pengalokasi tidak pernah dibebaskan
#include <cstdlib>
void* buat(std::size_t n) { return std::malloc(n); }
