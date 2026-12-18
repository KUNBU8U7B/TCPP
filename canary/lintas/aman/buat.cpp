// canary lintas-berkas (AMAN): fungsi pengalokasi + pemakai yang membebaskan
#include <cstdlib>
void* buat(std::size_t n) { return std::malloc(n); }   // mengembalikan memori alokan
