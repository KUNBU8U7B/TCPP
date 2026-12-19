// main.cpp — titik masuk & perintah tcpp (scan default, report, flags).
#include "tcpp/config.hpp"
#include "tcpp/report.hpp"
#include "tcpp/rules.hpp"

#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

void print_help() {
    std::printf(
        "tcpp — pemeriksa keamanan C++ (satpam gerbang, bukan compiler)\n"
        "\n"
        "pemakaian:\n"
        "  tcpp <berkas/folder...>        periksa & laporkan pelanggaran\n"
        "  tcpp report <berkas/folder...> laporan lengkap (zona unsafe, utang, rasio)\n"
        "  tcpp flags                     cetak flag keamanan rekomendasi utk compiler\n"
        "  tcpp --help | --version\n"
        "\n"
        "opsi:\n"
        "  --warn-only        mode lembut: lapor tapi jangan matikan apa pun\n"
        "  --gate             mode ketat (bawaan): pelanggaran error → kode keluar 1\n"
        "  --strict-budget    anggaran unsafe 2%% juga menghentikan (kode keluar 1)\n"
        "  --explain [aturan] penjelasan satu aturan (contoh aman & berbahaya)\n"
        "  --config FILE      pakai berkas aturan tertentu (bawaan: ./tcpp.toml bila ada)\n"
        "  --json             keluaran JSON (untuk editor/CI)\n"
        "  --exclude <pola>   lewati berkas/folder (boleh diulang; mis. vendor/)\n"
        "  --color MODE       auto (bawaan) | always | never\n"
        "\n"
        "kode keluar: 0 bersih · 1 ada pelanggaran fatal · 2 masalah alat/aturan\n");
}

// apakah berkas ini dicecualikan? cocokkan potongan path (mis. "vendor/")
bool dicecualikan(const std::string& jalur, const std::vector<std::string>& daftar) {
    for (const std::string& pola : daftar) {
        if (pola.empty()) continue;
        if (jalur.find(pola) != std::string::npos) return true;
    }
    return false;
}

bool is_source(const fs::path& p) {
    const std::string e = p.extension().string();
    // .inc/.hxx/.ipp/.inl adalah C++ tulisan tangan yang sering justru TIDAK
    // dihasilkan generator — saya sertakan supaya tidak lolos diam-diam.
    return e == ".cpp" || e == ".cc" || e == ".cxx" || e == ".c" || e == ".hpp" ||
           e == ".hh" || e == ".h" || e == ".inc" || e == ".hxx" || e == ".ipp" ||
           e == ".inl" || e == ".tpp" || e == ".C" || e == ".c++";
}

void collect(const fs::path& p, std::vector<std::string>& out, bool& ok,
             std::size_t& dilewat, const std::vector<std::string>& kecualikan) {
    std::error_code ec;
    if (fs::is_directory(p, ec)) {
        for (auto it = fs::recursive_directory_iterator(p, ec);
             it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            const std::string jalur = it->path().string();
            if (dicecualikan(jalur, kecualikan)) continue;
            if (is_source(it->path())) {
                out.push_back(jalur);
            } else if (it->path().has_extension()) {
                ++dilewat;  // berpotensi C++ tapi ekstensinya tak dikenal
            }
        }
    } else if (fs::is_regular_file(p, ec)) {
        if (!dicecualikan(p.string(), kecualikan)) out.push_back(p.string());
    } else {
        ok = false;
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> positional;
    std::string config_path;
    std::optional<tcpp::Action> mode_override;
    bool strict_budget = false;
    bool keluaran_json = false;
    std::vector<std::string> kecualikan_cli;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") { print_help(); return tcpp::kExitClean; }
        if (a == "--version" || a == "-V") {
            std::printf("tcpp 0.1 (Fase 1)\n");
            return tcpp::kExitClean;
        }
        if (a == "--warn-only") {
            mode_override = tcpp::Action::Warn;
        } else if (a == "--explain") {
            if (i + 1 < argc) {
                tcpp::print_rule_explain(argv[++i]);
                return tcpp::kExitClean;
            }
            tcpp::print_rule_list();
            return tcpp::kExitClean;
        } else if (a == "--gate") {
            mode_override = tcpp::Action::Gate;
        } else if (a == "--no-color" || a == "--color=never" || a == "--color=none") {
            tcpp::set_warna(tcpp::Warna::Never);
        } else if (a == "--color=always" || a == "--color=force") {
            tcpp::set_warna(tcpp::Warna::Always);
        } else if (a == "--color=auto") {
            tcpp::set_warna(tcpp::Warna::Auto);
        } else if (a == "--color") {
            if (i + 1 < argc) {
                const std::string m = argv[++i];
                if (m == "always" || m == "force") tcpp::set_warna(tcpp::Warna::Always);
                else if (m == "never" || m == "none") tcpp::set_warna(tcpp::Warna::Never);
                else if (m == "auto") tcpp::set_warna(tcpp::Warna::Auto);
            }
        } else if (a == "--json") {
            keluaran_json = true;
        } else if (a == "--exclude") {
            if (i + 1 < argc) kecualikan_cli.push_back(argv[++i]);
        } else if (a == "--strict-budget") {
            strict_budget = true;
        } else if (a == "--config") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "galat: --config butuh nama berkas\n");
                return tcpp::kExitToolError;
            }
            config_path = argv[++i];
        } else if (!a.empty() && a[0] == '-') {
            std::fprintf(stderr, "galat: opsi tak dikenal: %s\n", a.c_str());
            return tcpp::kExitToolError;
        } else {
            positional.push_back(a);
        }
    }

    std::string command = "scan";
    if (!positional.empty()) {
        const std::string& first = positional.front();
        if (first == "scan" || first == "report" || first == "flags") {
            command = first;
            positional.erase(positional.begin());
        }
    }

    if (command == "flags") {
        tcpp::print_flags();
        return tcpp::kExitClean;
    }

    // muat aturan: --config > ./tcpp.toml > bawaan
    tcpp::Config cfg;
    if (!config_path.empty()) {
        cfg = tcpp::load_config(config_path);
    } else if (fs::exists("tcpp.toml")) {
        cfg = tcpp::load_config("tcpp.toml");
    } else {
        cfg = tcpp::default_config();
    }
    if (!cfg.errors.empty()) {
        for (const std::string& e : cfg.errors) {
            std::fprintf(stderr, "galat aturan: %s\n", e.c_str());
        }
        return tcpp::kExitToolError;
    }
    if (mode_override) cfg.policy.action = *mode_override;

    if (positional.empty()) {
        std::fprintf(stderr, "galat: tidak ada berkas/folder untuk diperiksa (coba: tcpp --help)\n");
        return tcpp::kExitToolError;
    }

    // daftar pengecualian: dari berkas aturan + dari CLI
    std::vector<std::string> kecualikan = cfg.exclude;
    for (const std::string& k : kecualikan_cli) kecualikan.push_back(k);

    std::vector<std::string> files;
    bool ok = true;
    std::size_t dilewat = 0;
    for (const std::string& p : positional) collect(p, files, ok, dilewat, kecualikan);
    if (!ok || files.empty()) {
        std::fprintf(stderr, "galat: berkas/folder tidak ditemukan\n");
        return tcpp::kExitToolError;
    }
    if (dilewat > 0) {
        std::printf("! %zu berkas dengan ekstensi tak dikenal DILEWATI (dianggap bukan C++).\n"
                    "  Kalau ada di antaranya yang C++ (mis. .inc/.hxx/.ipp sudah termasuk,\n"
                    "  nama lain?), sebutkan eksplisit: tcpp <berkas>\n",
                    dilewat);
    }

    if (!keluaran_json) {
        std::printf("kebijakan: %zu aturan | mode: %s | anggaran unsafe: %.1f%% | sumber: %s\n",
                    cfg.bans.size(), tcpp::action_name(cfg.policy.action),
                    cfg.policy.unsafe_budget * 100.0, cfg.source.c_str());
    }

    // baca semua berkas lebih dulu, lalu bangun indeks antar-fungsi supaya
    // pemeriksaan bisa lintas-berkas: free di berkas lain, fungsi yang tahu
    // ukurannya, dan memori dari fungsi pengalokasi.
    std::vector<tcpp::BerkasSumber::value_type> sumber;
    for (const std::string& f : files) {
        std::string src;
        if (!tcpp::read_file(f, src)) {
            std::fprintf(stderr, "galat: tidak bisa membaca %s\n", f.c_str());
            return tcpp::kExitToolError;
        }
        sumber.push_back({f, std::move(src)});
    }
    const tcpp::ProjectIndex indeks = tcpp::bangun_indeks(sumber);

    std::vector<tcpp::FileScan> scans;
    tcpp::Totals t;
    for (const auto& b : sumber) {
        tcpp::FileScan s = tcpp::scan_file(b.first, b.second, cfg, &indeks);
        ++t.files;

        if (cfg.policy.action != tcpp::Action::Off) {
            for (const tcpp::Violation& v : s.violations) {
                if (!keluaran_json) tcpp::print_violation(v);
                ++t.violations;
                if (v.severity == tcpp::Severity::Error && cfg.policy.action != tcpp::Action::Warn) {
                    ++t.fatal;
                } else {
                    ++t.warnings;
                }
            }
        }
        t.suppressed += s.suppressed;
        t.debt += s.debt;
        t.zones += s.zones.size();
        scans.push_back(std::move(s));
    }

    std::size_t total_lines = 0, unsafe_lines = 0;
    for (const tcpp::FileScan& s : scans) {
        total_lines += s.total_lines;
        unsafe_lines += s.unsafe_lines;
    }
    t.unsafe_ratio = total_lines > 0 ? static_cast<double>(unsafe_lines) /
                                           static_cast<double>(total_lines)
                                     : 0.0;
    t.over_budget = total_lines > 0 && t.unsafe_ratio > cfg.policy.unsafe_budget;

    if (cfg.policy.action != tcpp::Action::Off && !keluaran_json) tcpp::print_summary(t, cfg);
    if (command == "report") tcpp::print_report(scans, t, cfg);
    if (keluaran_json) tcpp::print_json(scans, cfg);

    if (t.fatal > 0) return tcpp::kExitViolation;
    // anggaran unsafe dihormati sebagai gerbang hanya bila diminta eksplisit
    // (default: dilaporkan saja, supaya berkas kecil tidak memblokir build).
    if (strict_budget && t.over_budget && cfg.policy.action == tcpp::Action::Gate) {
        return tcpp::kExitViolation;
    }
    return tcpp::kExitClean;
}