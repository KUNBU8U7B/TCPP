#include <map>
#include <string>
int main() {
    std::map<std::string, int> m;
    m["a"] = 1;
    for (auto& [kunci, nilai] : m) { (void)kunci; (void)nilai; }   // structured binding
    return 0;
}
