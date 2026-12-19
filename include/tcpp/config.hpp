#pragma once
// config.hpp — aturan & kebijakan tcpp (format config tulis sendiri).
#include <string>
#include <vector>

#include "tcpp/core.hpp"

namespace tcpp {

struct BanRule {
    std::string id;                        // nama aturan, mis. "raw-new-delete"
    std::vector<std::string> match;        // token ident yang dicari
    Severity severity = Severity::Error;
    std::string message;                   // sebab (netral, tidak menunjuk library kita)
    std::string suggest;                   // saran umum (bisa diubah pengguna)
    bool allow_inside_unsafe = true;       // boleh muncul di dalam zona unsafe?
    bool pattern_only = false;             // true = hanya lewat detektor khusus
                                           // (mis. raw-c-array: butuh pola token,
                                           //  bukan cocok-token demi token)
};

struct Policy {
    Action action = Action::Gate;          // off | warn | warn-error | gate
    double unsafe_budget = 0.02;           // maksimal 2% baris boleh di zona unsafe
};

struct Config {
    Policy policy;
    std::vector<BanRule> bans;
    std::vector<std::string> exclude;      // path/folder yang tidak ingin dipindai
    std::vector<std::string> errors;       // galat saat membaca berkas aturan
    std::string source = "(bawaan)";       // dari mana config ini berasal
};

Config default_config();                   // aturan bawaan Fase 1: R1, R3, R4
Config load_config(const std::string& path);

}  // namespace tcpp