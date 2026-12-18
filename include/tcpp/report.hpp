#pragma once
// report.hpp — keluaran tcpp: pelanggaran, ringkasan, laporan lengkap, flag.
#include <cstddef>
#include <string>
#include <vector>

#include "tcpp/rules.hpp"

namespace tcpp {

// warna keluaran: auto (hanya ke terminal) | always | never
enum class Warna { Auto, Always, Never };

void set_warna(Warna mode);
bool warna_aktif();
std::string warnai(const char* kode, const std::string& teks);

struct Totals {
    std::size_t files = 0;
    std::size_t violations = 0;
    std::size_t fatal = 0;
    std::size_t warnings = 0;
    std::size_t zones = 0;
    std::size_t suppressed = 0;
    std::size_t debt = 0;
    double unsafe_ratio = 0.0;
    bool over_budget = false;   // rasio melewati anggaran
};

void print_violation(const Violation& v);
void print_summary(const Totals& t, const Config& cfg);
void print_report(const std::vector<FileScan>& scans, const Totals& t, const Config& cfg);
void print_flags();
void print_rule_explain(const std::string& id);   // tcpp --explain <aturan>
void print_rule_list();                          // tcpp --explain (tanpa argumen)
void print_json(const std::vector<FileScan>& scans, const Config& cfg);  // --json

}  // namespace tcpp