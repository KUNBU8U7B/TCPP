// config.cpp — aturan bawaan + pembaca berkas aturan (format tulis sendiri).
#include "tcpp/config.hpp"

#include <fstream>
#include <string>
#include <vector>

namespace tcpp {
namespace {

BanRule make_rule(std::string id, std::vector<std::string> match,
                  std::string message, std::string suggest) {
    BanRule r;
    r.id = std::move(id);
    r.match = std::move(match);
    r.severity = Severity::Error;
    r.message = std::move(message);
    r.suggest = std::move(suggest);
    r.allow_inside_unsafe = true;
    return r;
}

// aturan berbasis detektor pola (tanpa cocok-token)
BanRule detektor(std::string id, std::string message, std::string suggest) {
    BanRule r;
    r.id = std::move(id);
    r.severity = Severity::Error;
    r.message = std::move(message);
    r.suggest = std::move(suggest);
    r.allow_inside_unsafe = true;
    r.pattern_only = true;
    return r;
}

}  // namespace

// Aturan bawaan Fase 1: R1 raw-new-delete, R3 dangerous-c-functions,
// R4 reinterpret-cast. (R2/R5/R6 menyusul di Fase 2.)
Config default_config() {
    Config c;
    c.source = "(bawaan)";
    c.policy.action = Action::Gate;
    c.policy.unsafe_budget = 0.02;

    c.bans.push_back(make_rule(
        "raw-new-delete", {"new", "delete"},
        "manajemen memori manual mudah terlupakan saat dibersihkan: lupa hapus, "
        "hapus dua kali, atau pakai setelah hapus — pertimbangkan pengelolaan "
        "otomatis (mis. smart pointer pustaka standar)",
        "pertimbangkan std::unique_ptr / std::make_unique dari pustaka standar"));

    c.bans.push_back(make_rule(
        "dangerous-c-functions", {"strcpy", "sprintf", "gets", "strcat", "alloca"},
        "fungsi copy/format C tanpa batas rawan limpah data (buffer overflow)",
        "pertimbangkan versi berbatas (mis. snprintf) atau kelas string/container "
        "dari pustaka standar"));

    // Fase 1 R4: reinterpret-cast — detektor pola (bukan cocok-token)
    BanRule reinterpret_rule = detektor(
        "reinterpret-cast",
        "pemaksaan ubah tipe berisiko menghasilkan perilaku tak terdefinisi",
        "gunakan static_cast atau struktur data yang aman; kalau memang wajib, "
        "tandai eksplisit sebagai zona unsafe");
    reinterpret_rule.pattern_only = true;
    c.bans.push_back(reinterpret_rule);

    // Fase 2: R2, R5, R6 — Fase 3: diubah menjadi "periksa dulu" (larang pola
    // pemakaian berbahaya, bukan alatnya). Ketiganya kini murni detektor:
    // kata malloc/free/union sendiri tidak lagi otomatis dituduh.
    BanRule malloc_rule = make_rule(
        "c-malloc-free", {},
        "pemakaian malloc/free tidak seimbang",
        "pastikan setiap malloc punya tepat satu free dan tidak dipakai setelah dibebaskan");
    malloc_rule.pattern_only = true;
    c.bans.push_back(malloc_rule);

    BanRule raw_array = make_rule(
        "raw-c-array", {},
        "pemakaian array C berbahaya",
        "jangan kirim array keluar lingkupnya (ukurannya hilang); pakai indeks dalam batas");
    raw_array.pattern_only = true;   // deteksi lewat pola token, bukan cocok-token
    c.bans.push_back(raw_array);

    BanRule union_rule = make_rule(
        "union", {},
        "union dibaca pada anggota yang tidak sedang aktif",
        "baca hanya anggota yang terakhir ditulis; kalau perlu tipe ganda aman, "
        "pertimbangkan std::variant dari pustaka standar");
    union_rule.pattern_only = true;
    c.bans.push_back(union_rule);

    // Fase 5: empat pola bug yang di Rust ditolak compiler.
    // Pesan aturan sengaja RINGKAS agar tidak dobel dengan rincian dari
    // detektor (yang sudah menyebut nama variabel & fungsinya).
    c.bans.push_back(detektor("vector-bounds", "indeks berlebih",
                              "pakai indeks di bawah ukuran, atau .at() agar diperiksa saat jalan"));
    c.bans.push_back(detektor("dangling-return", "pengembalian menggantung",
                              "kembalikan menurut nilai, atau kembalikan penunjuk milik pemanggil"));
    c.bans.push_back(detektor("uninitialized-use", "variabel belum diisi saat dipakai",
                              "beri nilai awal saat dideklarasikan"));
    c.bans.push_back(detektor("null-deref", "penunjuk null dipakai tanpa diperiksa",
                              "periksa penunjuk lebih dulu, atau hindari penunjuk yang bisa null"));
    c.bans.push_back(detektor("copy-size", "ukuran salinan melewati ukuran tujuan",
                              "samakan ukuran salinan dengan kapasitas tujuan, atau pakai sizeof tujuan"));
    c.bans.push_back(detektor("container-resize", "referensi ke elemen wadah berisiko menggantung",
                              "jangan pakai referensi/pointer elemen setelah push_back/erase/insert/resize/clear"));
    c.bans.push_back(detektor("iterator-invalidation", "iterator/pointer ke elemen wadah digunakan setelah wadah dimodifikasi",
                              "jangan pakai iterator/pointer ke elemen wadah setelah push_back/erase/insert/resize/clear/pop_back"));
    c.bans.push_back(detektor("use-after-move", "objek dipakai setelah dipindah",
                              "setelah std::move, objek sumber tidak dapat diandalkan — jangan dibaca"));

    // Fase 7: deteksi memori statis (tanpa ASan). Detektor ini menangkap pola
    // penggunaan memori yang berisiko tanpa perlu menjalankan program.
    c.bans.push_back(detektor("use-after-free", "pakai memori setelah dibebaskan",
                              "jangan pakai pointer setelah delete/free; pakai smart pointer"));
    c.bans.push_back(detektor("double-free", "memori dibebaskan dua kali",
                              "pastikan setiap alokasi dibebaskan tepat sekali"));
    c.bans.push_back(detektor("stack-address-escape", "alamat variabel lokal keluar dari lingkupnya",
                              "jangan kembalikan &variabel_lokal atau simpan ke heap"));
    c.bans.push_back(detektor("buffer-overflow-static", "indeks melebihi ukuran array yang diketahui",
                              "pakai indeks dalam batas, atau std::vector/std::array"));
    c.bans.push_back(detektor("invalid-free", "free/delete pointer yang bukan alokasi heap",
                              "hanya free/delete hasil malloc/new"));
    c.bans.push_back(detektor("memory-leak-func", "memori dialokasi tetapi tidak pernah dibebaskan dalam fungsi",
                              "pastikan setiap new/malloc punya delete/free yang sesuai"));

    return c;
}

Config load_config(const std::string& path) {
    Config c;
    std::ifstream in(path);
    if (!in) {
        c.errors.push_back("tidak bisa membaca berkas aturan: " + path);
        return c;
    }
    c.source = path;
    c.policy.action = Action::Gate;
    c.policy.unsafe_budget = 0.02;

    std::string section;
    BanRule* current_ban = nullptr;
    std::string line;
    std::size_t lineno = 0;

    while (std::getline(in, line)) {
        ++lineno;
        const std::string baris = std::to_string(lineno);
        std::string t = trim(line);
        if (t.empty() || t[0] == '#') continue;

        if (starts_with(t, "[[")) {
            std::size_t close = t.find("]]");
            if (close == std::string::npos) {
                c.errors.push_back("baris " + baris + ": [[ tanpa ]]");
                continue;
            }
            std::string name = trim(t.substr(2, close - 2));
            if (name == "ban") {
                c.bans.push_back(BanRule{});
                current_ban = &c.bans.back();
                section = "ban";
            } else if (name == "exclude") {
                section = "exclude";
            } else {
                c.errors.push_back("baris " + baris + ": bagian tak dikenal [[" + name + "]]");
                current_ban = nullptr;
                section.clear();
            }
            continue;
        }

        if (t[0] == '[') {
            std::size_t close = t.find(']');
            if (close == std::string::npos) {
                c.errors.push_back("baris " + baris + ": [ tanpa ]");
                continue;
            }
            section = trim(t.substr(1, close - 1));
            current_ban = nullptr;
            continue;
        }

        std::size_t eq = t.find('=');
        if (eq == std::string::npos) {
            c.errors.push_back("baris " + baris + ": bukan bentuk 'kunci = nilai'");
            continue;
        }
        std::string key = trim(t.substr(0, eq));
        std::string value = trim(t.substr(eq + 1));
        // buang komentar sebaris: "kunci = nilai   # catatan"
        std::size_t hash = value.find('#');
        if (hash != std::string::npos) value = trim(value.substr(0, hash));

        if (section == "ban" && current_ban != nullptr) {
            if (key == "id") current_ban->id = value;
            else if (key == "message") current_ban->message = value;
            else if (key == "suggest") current_ban->suggest = value;
            else if (key == "allow_inside") {
                std::string v = to_lower(value);
                current_ban->allow_inside_unsafe = !(v == "false" || v == "no" || v == "off");
            } else if (key == "kind") {
                current_ban->pattern_only = (to_lower(value) == "pattern");
            } else if (key == "match") {
                current_ban->match.clear();
                for (const std::string& m : split(value, ',')) {
                    std::string s = trim(m);
                    if (!s.empty()) current_ban->match.push_back(s);
                }
            } else if (key == "severity") {
                Severity s;
                if (parse_severity(to_lower(value), s)) current_ban->severity = s;
                else c.errors.push_back("baris " + baris + ": severity tak dikenal");
            } else {
                c.errors.push_back("baris " + baris + ": kunci tak dikenal pada [[ban]]: " + key);
            }
            continue;
        }

        if (key == "action") {
            Action a;
            if (parse_action(to_lower(value), a)) c.policy.action = a;
            else c.errors.push_back("baris " + baris + ": action tak dikenal");
        } else if (key == "paths" && section == "exclude") {
            for (const std::string& m : split(value, ',')) {
                std::string s = trim(m);
                if (!s.empty()) c.exclude.push_back(s);
            }
        } else if (key == "unsafe_budget") {
            try {
                c.policy.unsafe_budget = std::stod(value);
            } catch (...) {
                c.errors.push_back("baris " + baris + ": angka unsafe_budget tidak valid");
            }
        } else {
            c.errors.push_back("baris " + baris + ": kunci di luar [[ban]] tak dikenal: " + key);
        }
    }
    return c;
}

}  // namespace tcpp