#include <string>
std::string& cache() { static std::string s = "x"; return s; } // static hidup lama
int main() { return (int)cache().size(); }
