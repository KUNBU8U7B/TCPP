// canary: penjaga null tepat sebelum pemakaian anggota (if (d.mu) { d.mu->… })
#include <mutex>
struct Daemon {
    std::mutex* mu = nullptr;
    void kerja() {
        if (mu) { mu->lock(); }        // dicek null tepat sebelum → aman
        if (mu != nullptr) { mu->unlock(); }  // dicek eksplisit → aman
    }
};
int main() { Daemon d; return 0; }
