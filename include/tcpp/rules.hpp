#pragma once
// rules.hpp — mesin aturan: memindai satu berkas sumber.
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "tcpp/config.hpp"
#include "tcpp/lexer.hpp"

namespace tcpp {

// Indeks antar-fungsi: dibangun sekali dari SEMUA berkas projek, lalu dipakai
// saat memindai tiap berkas. Inilah yang membuat pemeriksaan lintas-berkas
// mungkin: "free di berkas lain", "fungsi penerima tahu ukurannya", dst.
struct FunctionInfo {
    std::string file;
    bool membebaskan = false;    // badan fungsi memuat free/delete
    bool pengalokasi = false;    // mengembalikan memori hasil malloc/new
    bool sadar_ukuran = false;   // parameternya memuat penunjuk + ukuran
    bool param_keluar = false;   // punya parameter non-const reference/pointer
                                  // (calon parameter KELUARAN: f(x) mengisi x)
};

struct ProjectIndex {
    std::map<std::string, FunctionInfo> fungsi;   // nama fungsi → info

    bool membebaskan(const std::string& nama) const {
        const auto it = fungsi.find(nama);
        return it != fungsi.end() && it->second.membebaskan;
    }
    bool pengalokasi(const std::string& nama) const {
        const auto it = fungsi.find(nama);
        return it != fungsi.end() && it->second.pengalokasi;
    }
    bool sadar_ukuran(const std::string& nama) const {
        const auto it = fungsi.find(nama);
        return it != fungsi.end() && it->second.sadar_ukuran;
    }
    bool ada_param_keluar(const std::string& nama) const {
        const auto it = fungsi.find(nama);
        return it != fungsi.end() && it->second.param_keluar;
    }
};

// daftar berkas yang akan dipindai: (jalur, isi sumber)
using BerkasSumber = std::vector<std::pair<std::string, std::string>>;

ProjectIndex bangun_indeks(const BerkasSumber& berkas);

struct Zone {
    std::size_t start_line = 0;
    std::size_t end_line = 0;
    std::string reason;
    bool has_reason = true;
};

struct Suppression {
    std::vector<std::string> ids;   // id aturan yang ditangguhkan
    std::size_t line = 0;           // baris komentar penangguhan
    std::string until;              // tenggat ISO, kosong = tanpa tenggat
    std::string reason;
    bool expired = false;
};

struct Violation {
    std::string file;
    std::size_t line = 0;
    std::size_t col = 0;            // kolom token bermasalah (untuk tanda ^)
    std::string rule_id;
    Severity severity = Severity::Error;
    std::string code_line;          // isi baris yang dinyatakan
    std::string message;            // sebab (ringkas, dari aturan)
    std::string suggest;            // saran (umum, bisa diubah pengguna)
    std::string label;              // penjelasan SPESIFIK di tanda ^ (dari detektor)
};

// Informasi alokasi satu variabel pointer: di mana dialokasi, ukuran, dan status
struct AlokasiInfo {
    std::string variabel;           // nama variabel pointer
    std::size_t baris_dialokasi = 0;
    std::size_t ukuran = 0;         // 0 = tidak diketahui
    std::string jenis;              // "new", "new[]", "malloc", "calloc", "realloc", "stack-addr"
    bool dibebaskan = false;
    std::size_t baris_dibebaskan = 0;
};

// FileScan diperluas dengan pelacakan memori untuk deteksi use-after-free, double-free, dll.
struct FileScan {
    std::string file;                 // berkas yang dipindai
    std::vector<Violation> violations;
    std::vector<Zone> zones;
    std::vector<Suppression> suppressions;
    std::size_t total_lines = 0;
    std::size_t unsafe_lines = 0;
    std::size_t suppressed = 0;     // ditangguhkan & masih berlaku
    std::size_t debt = 0;           // penangguhan kedaluwarsa (utang keamanan)
    std::vector<AlokasiInfo> alokasi;   // semua alokasi yang ditemukan dalam berkas ini
};

FileScan scan_file(const std::string& path, const std::string& source, const Config& cfg,
                   const ProjectIndex* indeks = nullptr);

bool line_in_zone(std::size_t line, const std::vector<Zone>& zones);

}  // namespace tcpp