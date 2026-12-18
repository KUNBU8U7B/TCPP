// canary: fungsi anggota TERHAPUS (= delete) — bukan ekspresi delete
class TidakBisaDisalin {
public:
    TidakBisaDisalin() = default;
    TidakBisaDisalin(const TidakBisaDisalin&) = delete;             // baris 4: aman
    TidakBisaDisalin& operator=(const TidakBisaDisalin&) = delete;  // baris 5: aman
    ~TidakBisaDisalin() = default;
};
int main() {
    TidakBisaDisalin a;
    (void)a;
    return 0;
}
