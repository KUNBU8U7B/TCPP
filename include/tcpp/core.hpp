#pragma once
// core.hpp — tipe dasar & utilitas bersama untuk tcpp.
//
// Proyek ini hanya boleh punya 5 .cpp + 5 .hpp, jadi utilitas kecil
// ditaruh di sini sebagai fungsi `inline` (tanpa library luar).
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace tcpp {

// ── tipe inti ───────────────────────────────────────────────────────────────
enum class Severity { Warning, Error };
enum class Action { Off, Warn, WarnError, Gate };

constexpr int kExitClean = 0;       // bersih
constexpr int kExitViolation = 1;   // ada pelanggaran fatal
constexpr int kExitToolError = 2;   // masalah alat/aturan (bukan salah kode pengguna)

inline const char* severity_name(Severity s) {
    return s == Severity::Error ? "error" : "warning";
}

inline const char* action_name(Action a) {
    switch (a) {
        case Action::Off:       return "off";
        case Action::Warn:      return "warn";
        case Action::WarnError: return "warn-error";
        case Action::Gate:      return "gate";
    }
    return "?";
}

inline bool parse_severity(const std::string& text, Severity& out) {
    if (text == "error")  { out = Severity::Error;   return true; }
    if (text == "warning" || text == "warn") { out = Severity::Warning; return true; }
    return false;
}

inline bool parse_action(const std::string& text, Action& out) {
    if (text == "off")        { out = Action::Off;       return true; }
    if (text == "warn")       { out = Action::Warn;      return true; }
    if (text == "warn-error") { out = Action::WarnError; return true; }
    if (text == "gate")       { out = Action::Gate;      return true; }
    return false;
}

// ── berkas ──────────────────────────────────────────────────────────────────
inline bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

inline std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::string current;
    for (char c : text) {
        if (c == '\n') { lines.push_back(current); current.clear(); }
        else if (c != '\r') current += c;
    }
    lines.push_back(current);
    return lines;
}

// ── string ──────────────────────────────────────────────────────────────────
inline std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    out.push_back(cur);
    return out;
}

inline bool starts_with(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

// buang kutip di tepi:  "alasan saya"  ->  alasan saya
inline std::string unquote(const std::string& s) {
    std::string t = trim(s);
    if (t.size() >= 2 && t.front() == t.back() && (t.front() == '"' || t.front() == '\'')) {
        return t.substr(1, t.size() - 2);
    }
    return t;
}

// ── tanggal ISO YYYY-MM-DD (bandingan leksikal aman) ────────────────────────
inline std::string today_iso() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

inline bool date_expired(const std::string& until_iso) {
    if (until_iso.size() != 10) return true;  // format salah dianggap kedaluwarsa
    return until_iso < today_iso();
}

}  // namespace tcpp