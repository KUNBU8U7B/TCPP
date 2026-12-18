// report.cpp — keluaran tcpp: pelanggaran, ringkasan, laporan, saran flag.
#include "tcpp/report.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

namespace tcpp {

// ── warna (ANSI) ───────────────────────────────────────────────────────────
namespace {
Warna g_warna = Warna::Auto;

bool terminal_interaktif() {
    const char* term = std::getenv("TERM");
    if (term != nullptr && std::string(term) == "dumb") return false;
    return isatty(fileno(stdout)) != 0;
}
}  // namespace

void set_warna(Warna mode) { g_warna = mode; }

bool warna_aktif() {
    if (g_warna == Warna::Never) return false;
    if (g_warna == Warna::Always) return true;
    if (std::getenv("NO_COLOR") != nullptr) return false;
    return terminal_interaktif();
}

std::string warnai(const char* kode, const std::string& teks) {
    if (!warna_aktif()) return teks;
    return std::string("\x1b[") + kode + "m" + teks + "\x1b[0m";
}

namespace {
// panjang token yang ditunjuk kolom: identifier utuh, atau 1 karakter punctuasi
std::size_t panjang_token(const std::string& baris, std::size_t col) {
    if (col == 0 || col > baris.size()) return 1;
    std::size_t n = 0;
    for (std::size_t i = col - 1; i < baris.size(); ++i) {
        const char c = baris[i];
        if (std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_') {
            ++n;
        } else if (n == 0) {
            return 1;  // mulai dari punctuasi → satu karakter
        } else {
            break;
        }
    }
    return n == 0 ? 1 : n;
}

// usul perbaikan KONKRET (kode, bukan prosa) bila bentuknya dikenali
std::string usul_konkret(const std::string& aturan, const std::string& kode) {
    if (aturan == "raw-new-delete") {
        if (kode.find("new") != std::string::npos && kode.find('[') != std::string::npos) {
            return "auto buf = std::make_unique<Tipe[]>(jumlah);   // dibersihkan otomatis";
        }
        if (kode.find("new") != std::string::npos) {
            return "auto p = std::make_unique<Tipe>(argumen);        // dibersihkan otomatis";
        }
        return "hapus baris delete ini — pemilik akan membersihkan sendiri";
    }
    if (aturan == "dangerous-c-functions") {
        return "snprintf(tujuan, sizeof tujuan, \"%s\", sumber);   // ukuran ikut diperiksa";
    }
    if (aturan == "raw-c-array") {
        return "fungsi(nama, sizeof nama);   // atau std::span<char> / std::vector<char>";
    }
    if (aturan == "c-malloc-free") {
        return "auto p = std::make_unique<Tipe>(...);   // tanpa malloc/free manual";
    }
    if (aturan == "reinterpret-cast") {
        return "pakai static_cast / bit-level aman, atau tandai eksplisit sebagai zona unsafe";
    }
    if (aturan == "vector-bounds") {
        return "v.at(i);   // diperiksa saat jalan (melempar kalau keluar batas)";
    }
    if (aturan == "uninitialized-use") {
        return "int x = 0;   // beri nilai awal saat dideklarasikan";
    }
    if (aturan == "null-deref") {
        return "if (p != nullptr) { p->...; }   // periksa lebih dulu";
    }
    if (aturan == "dangling-return") {
        return "kembalikan menurut nilai (T, bukan T&/T*)";
    }
    if (aturan == "container-resize") {
        return "ambil indeksnya ulang setelah wadah berubah, jangan simpan referensi";
    }
    if (aturan == "use-after-move") {
        return "isi ulang objek lebih dulu, atau jangan pakai setelah std::move";
    }
    if (aturan == "union") {
        return "baca hanya anggota yang terakhir ditulis (atau std::variant)";
    }
    if (aturan == "copy-size") {
        return "memcpy(dst, src, sizeof dst);   // samakan dengan kapasitas tujuan";
    }
    return "";
}
}  // namespace

void print_violation(const Violation& v) {
    const std::string kepala = "x PELANGGARAN  " + v.file + ":" + std::to_string(v.line) + ":" +
                               std::to_string(v.col) + "  [" + v.rule_id + "] severity: " +
                               severity_name(v.severity);
    std::printf("%s\n", warnai(v.severity == Severity::Error ? "1;31" : "1;33", kepala).c_str());

    std::printf("   kode     : %s\n", v.code_line.c_str());

    // tanda ^ di bawah token yang salah, dengan penjelasan SPESIFIK di sisinya
    std::string tanda(v.col > 0 ? v.col - 1 : 0, ' ');
    tanda += std::string(panjang_token(v.code_line, v.col), '^');
    if (!v.label.empty()) tanda += "  " + v.label;
    std::printf("   tanda    : %s\n", warnai("1;31", tanda).c_str());

    if (!v.message.empty()) std::printf("   sebab    : %s\n", v.message.c_str());

    const std::string konkret = usul_konkret(v.rule_id, v.code_line);
    if (!konkret.empty()) {
        std::printf("   perbaiki : %s\n", warnai("32", konkret).c_str());
    } else if (!v.suggest.empty()) {
        std::printf("   saran    : %s\n", v.suggest.c_str());
    }
}

void print_summary(const Totals& t, const Config& cfg) {
    if (t.violations == 0) {
        std::printf("v %zu berkas diperiksa, 0 pelanggaran.\n", t.files);
    } else {
        std::printf("x %zu pelanggaran (%zu fatal, %zu peringatan) dalam %zu berkas.\n",
                    t.violations, t.fatal, t.warnings, t.files);
        if (t.fatal > 0) {
            std::printf("→ kode keluar: %d (dipakai di Makefile/CMake → build berhenti)\n",
                        kExitViolation);
        }
    }
    if (t.suppressed > 0) {
        std::printf("i %zu pelanggaran ditangguhkan (masih berlaku).\n", t.suppressed);
    }
    if (t.debt > 0) {
        std::printf("i %zu penangguhan kedaluwarsa — jalankan `tcpp report`.\n", t.debt);
    }
    if (t.zones > 0) {
        const double pct = t.unsafe_ratio * 100.0;
        const double budget = cfg.policy.unsafe_budget * 100.0;
        std::printf("i zona unsafe: %zu blok, rasio %.1f%% (anggaran %.1f%%)%s\n", t.zones, pct,
                    budget, pct > budget ? " — MELEWATI ANGGARAN" : "");
        if (t.over_budget) {
            std::printf("→ anggaran unsafe dilewati: kode keluar %d (pakai --strict-budget)\n",
                        kExitViolation);
        }
    }
}

void print_report(const std::vector<FileScan>& scans, const Totals& t, const Config& cfg) {
    std::printf("\n── Laporan tcpp ───────────────────────────────────────────\n");
    std::printf("sumber aturan : %s\n", cfg.source.c_str());
    std::printf("mode          : %s\n", action_name(cfg.policy.action));
    std::printf("anggaran      : %.1f%% baris di zona unsafe\n", cfg.policy.unsafe_budget * 100.0);
    std::printf("rasio sekarang: %.1f%%\n", t.unsafe_ratio * 100.0);

    for (const FileScan& s : scans) {
        const bool ada_isi = !s.zones.empty() || !s.suppressions.empty() || !s.violations.empty();
        if (!ada_isi) continue;
        std::printf("\nberkas: %s  (%zu baris, %zu unsafe)\n", s.file.c_str(), s.total_lines,
                    s.unsafe_lines);

        for (const Zone& z : s.zones) {
            std::printf("  zona  : baris %zu-%zu%s  \"%s\"\n", z.start_line, z.end_line,
                        z.has_reason ? "" : "  (TANPA ALASAN)", z.reason.c_str());
        }
        for (const Suppression& sp : s.suppressions) {
            if (sp.expired) {
                std::printf("  utang : penangguhan KEDALUWARSA baris %zu (hingga %s) %s\n",
                            sp.line, sp.until.empty() ? "-" : sp.until.c_str(),
                            sp.reason.empty() ? "tanpa alasan" : sp.reason.c_str());
            } else {
                std::printf("  tunda: baris %zu berlaku hingga %s\n", sp.line,
                            sp.until.empty() ? "(tanpa tenggat)" : sp.until.c_str());
            }
        }
        if (!s.violations.empty()) {
            std::printf("  pelanggaran: %zu\n", s.violations.size());
            for (const Violation& v : s.violations) {
                std::printf("    L%-4zu %s\n", v.line, v.rule_id.c_str());
            }
        }
    }
    std::printf("──────────────────────────────────────────────────────────\n");
    std::printf("total   : %zu berkas · %zu pelanggaran (%zu fatal) · %zu zona unsafe · "
                "rasio %.1f%%\n",
                t.files, t.violations, t.fatal, t.zones, t.unsafe_ratio * 100.0);
}

// keluaran JSON untuk editor/CI (semua tulisan sendiri, tanpa pustaka luar)
void print_json(const std::vector<FileScan>& scans, const Config& cfg) {
    (void)cfg;
    auto esc = [](const std::string& s) {
        std::string out;
        for (char c : s) {
            if (c == '"' || c == '\\') { out += '\\'; out += c; }
            else if (c == '\n') out += "\\n";
            else if (c == '\t') out += "\\t";
            else out += c;
        }
        return out;
    };

    std::printf("[\n");
    bool pertama = true;
    std::size_t jumlah = 0;
    for (const FileScan& s : scans) {
        for (const Violation& v : s.violations) {
            if (!pertama) std::printf(",\n");
            pertama = false;
            ++jumlah;
            std::printf(
                "  {\"file\":\"%s\",\"line\":%zu,\"col\":%zu,\"rule\":\"%s\",\"severity\":\"%s\","
                "\"message\":\"%s\",\"label\":\"%s\",\"fix\":\"%s\"}",
                esc(v.file).c_str(), v.line, v.col, esc(v.rule_id).c_str(),
                severity_name(v.severity), esc(v.message).c_str(), esc(v.label).c_str(),
                esc(usul_konkret(v.rule_id, v.code_line)).c_str());
        }
    }
    if (!pertama) std::printf("\n");
    std::printf("]\n");
    (void)jumlah;
}

void print_flags() {
    std::printf(
        "Flag keamanan yang disarankan (tempel sendiri pada perintah compile):\n"
        "\n"
        "  clang++:  -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -fPIE -pie \\\n"
        "                -Wl,-z,relro,-z,now -fno-common\n"
        "  g++:      -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -fPIE -pie \\\n"
        "                -Wl,-z,relro,-z,now -fno-common\n"
        "\n"
        "Catatan: tcpp tidak mengubah perintah compile — flag di atas hanya saran\n"
        "dari fasilitas standar compiler, bukan dari tcpp.\n");
}

namespace {

struct InfoAturan {
    const char* id;
    const char* judul;
    const char* bahaya;
    const char* aman;
};

const InfoAturan kInfoAturan[] = {
    {"raw-new-delete", "manajemen memori manual (new/delete)",
     "int* p = new int[10];\n    ... // lupa delete[], atau return di tengah\n    delete[] p;",
     "auto p = std::make_unique<int[]>(10);   // dibersihkan otomatis"},
    {"dangerous-c-functions", "fungsi copy/format C tanpa batas",
     "char d[8]; strcpy(d, src);   // 30 karakter ke kotak 8",
     "snprintf(d, sizeof d, \"%s\", src);   // ukuran ikut diperiksa"},
    {"reinterpret-cast", "pemaksaan ubah tipe",
     "int* b = reinterpret_cast<int*>(&f);   // bit float dibaca sebagai int",
     "pakai union/variant yang benar, atau tandai eksplisit sebagai zona unsafe"},
    {"raw-c-array", "array C dipakai dengan pola berbahaya",
     "char b[16];\n    isi(b);              // penerima tidak tahu ukurannya",
     "pakai indeks dalam batas; kalau harus keluar, kirim ukurannya juga"},
    {"c-malloc-free", "malloc/free tidak seimbang",
     "void* p = malloc(64); return;   // bocor",
     "pastikan setiap malloc punya tepat satu free dan tidak dipakai setelahnya"},
    {"union", "union dibaca pada anggota yang tidak aktif",
     "u.f = 3.5f; int x = u.i;   // bit float dibaca sebagai int",
     "baca hanya anggota yang terakhir ditulis"},
    {"vector-bounds", "indeks melewati ukuran wadah",
     "std::vector<int> v(3); v[10] = 1;",
     "v.at(10)  (diperiksa saat jalan), atau pastikan indeks < v.size()"},
    {"dangling-return", "mengembalikan referensi/pointer ke variabel lokal",
     "int& f() { int x = 1; return x; }   // x lenyap setelah fungsi selesai",
     "kembalikan menurut nilai, atau kembalikan penunjuk milik pemanggil"},
    {"uninitialized-use", "variabel dipakai sebelum diisi",
     "int x; std::cout << x;",
     "int x = 0;   // atau isi(&x); lewat penunjuk"},
    {"null-deref", "penunjuk null dipakai tanpa diperiksa",
     "int* p = nullptr; *p = 5;",
     "if (p != nullptr) *p = 5;   // atau hindari penunjuk yang bisa null"},
    {"copy-size", "ukuran salinan melewati ukuran tujuan",
     "char d[8]; memcpy(d, src, 32);",
     "memcpy(d, src, sizeof d);   // atau pastikan ukuran cukup"},
    {"container-resize", "referensi elemen wadah berisiko menggantung",
     "int& r = v[0]; v.push_back(1); pakai(r);",
     "ambil indeksnya ulang setelah wadah berubah, atau jangan simpan referensi"},
    {"use-after-move", "objek dipakai setelah dipindah",
     "std::string b = std::move(a);\n    std::cout << a;   // isi a tidak dapat diandalkan",
     "isi ulang a lebih dulu, atau jangan pakai a setelah dipindah"},
};

}  // namespace

void print_rule_list() {
    std::printf("Aturan tcpp (%d):\n", (int)(sizeof(kInfoAturan) / sizeof(kInfoAturan[0])));
    for (const InfoAturan& r : kInfoAturan) {
        std::printf("  %-22s %s\n", r.id, r.judul);
    }
    std::printf("\nRincian satu aturan: tcpp --explain <id-aturan>\n");
}

void print_rule_explain(const std::string& id) {
    for (const InfoAturan& r : kInfoAturan) {
        if (id != r.id) continue;
        std::printf("Aturan: %s\n", r.id);
        std::printf("Judul : %s\n\n", r.judul);
        std::printf("Berbahaya:\n%s\n\n", r.bahaya);
        std::printf("Aman:\n%s\n", r.aman);
        return;
    }
    std::printf("Aturan '%s' tidak dikenal.\n\n", id.c_str());
    print_rule_list();
}

}  // namespace tcpp