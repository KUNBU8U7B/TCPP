// rules.cpp — mesin aturan: zona unsafe, penangguhan, dan pemeriksaan aturan.
#include "tcpp/rules.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tcpp {
namespace {

const std::string kZoneBegin = "TCPP_UNSAFE_BEGIN";
const std::string kZoneEnd = "TCPP_UNSAFE_END";

using Seq = std::vector<std::pair<TokKind, std::string>>;

bool match_seq(const std::vector<Token>& t, std::size_t i, const Seq& pat) {
    if (i + pat.size() > t.size()) return false;
    for (std::size_t k = 0; k < pat.size(); ++k) {
        if (t[i + k].kind != pat[k].first) return false;
        if (!pat[k].second.empty() && t[i + k].text != pat[k].second) return false;
    }
    return true;
}

// pola atribut: [[ tcpp :: unsafe ( "..." ) ]]
Seq zone_attribute_pattern() {
    return {{TokKind::Punct, "["},   {TokKind::Punct, "["}, {TokKind::Ident, "tcpp"},
            {TokKind::Punct, "::"},  {TokKind::Ident, "unsafe"}, {TokKind::Punct, "("},
            {TokKind::Str, ""},      {TokKind::Punct, ")"}, {TokKind::Punct, "]"},
            {TokKind::Punct, "]"}};
}

std::string reason_after_begin(const std::vector<Token>& t, std::size_t i) {
    // TCPP_UNSAFE_BEGIN("alasan")
    if (i + 2 < t.size() && t[i + 1].kind == TokKind::Punct && t[i + 1].text == "(" &&
        t[i + 2].kind == TokKind::Str) {
        return unquote(t[i + 2].text);
    }
    return "";
}

std::unordered_set<std::string> kumpulkan_transfer_pthread(const std::vector<Token>& t);

std::vector<Suppression> parse_suppressions(const std::vector<Token>& toks) {
    std::vector<Suppression> out;
    const std::string key = "tcpp:suppress";
    for (const Token& tok : toks) {
        if (tok.kind != TokKind::LineComment) continue;
        std::size_t pos = tok.text.find(key);
        if (pos == std::string::npos) continue;
        std::size_t p = pos + key.size();
        while (p < tok.text.size() && tok.text[p] != '(') ++p;
        if (p >= tok.text.size()) continue;
        ++p;  // lewati '('

        Suppression s;
        s.line = tok.line;
        std::vector<std::string> args;
        std::string arg;
        int depth = 1;
        while (p < tok.text.size() && depth > 0) {
            const char c = tok.text[p];
            if (c == '(') { ++depth; arg += c; }
            else if (c == ')') { --depth; if (depth > 0) arg += c; }
            else if (c == ',' && depth == 1) { args.push_back(arg); arg.clear(); }
            else arg += c;
            ++p;
        }
        if (!trim(arg).empty()) args.push_back(arg);

        for (const std::string& raw : args) {
            const std::string a = trim(raw);
            std::size_t eq = a.find('=');
            if (eq == std::string::npos) {
                if (!a.empty()) s.ids.push_back(a);
                continue;
            }
            std::string k = trim(a.substr(0, eq));
            std::string v = unquote(trim(a.substr(eq + 1)));
            if (k == "until") s.until = v;
            else if (k == "reason") s.reason = v;
            else if (!k.empty()) s.ids.push_back(k);
        }
        s.expired = !s.until.empty() && date_expired(s.until);
        out.push_back(s);
    }
    return out;
}

// cari aturan berdasarkan id (dipakai detektor pola khusus)
const BanRule* find_rule(const Config& cfg, const std::string& id) {
    for (const BanRule& r : cfg.bans) {
        if (r.id == id) return &r;
    }
    return nullptr;
}

// kata tipe bawaan yang boleh muncul di awal deklarasi array C
bool is_type_keyword(const std::string& w) {
    static const char* kTypes[] = {"int",    "char",   "float",  "double", "bool",
                                   "void",   "long",   "short",  "unsigned",
                                   "signed",  "auto",   "wchar_t", "size_t",
                                   "int8_t",  "int16_t", "int32_t", "int64_t",
                                   "uint8_t", "uint16_t", "uint32_t", "uint64_t",
                                   "byte",   "char8_t", "char16_t", "char32_t"};
    for (const char* k : kTypes) {
        if (w == k) return true;
    }
    return false;
}

// pemisah pernyataan: penanda kita sedang di awal sebuah deklarasi.
// komentar di antara pernyataan TIDAK dihitung sebagai pemisah — harus
// dilewati supaya "char nama[16];  // catatan" tidak memblindus.
bool decl_context(const std::vector<Token>& t, std::size_t i) {
    if (i == 0) return true;
    std::size_t p = i;
    while (p > 0) {
        --p;
        if (t[p].kind == TokKind::LineComment || t[p].kind == TokKind::BlockComment) continue;
        if (t[p].kind != TokKind::Punct) return false;
        return t[p].text == ";" || t[p].text == "{" || t[p].text == "}" ||
               t[p].text == ")" || t[p].text == "(" || t[p].text == "," || t[p].text == ":";
    }
    return true;
}

// pola deklarasi array C:  <tipe> [*|&...] <nama> [
bool c_array_at(const std::vector<Token>& t, std::size_t i) {
    if (i >= t.size() || t[i].kind != TokKind::Ident) return false;
    if (!is_type_keyword(t[i].text)) return false;
    if (!decl_context(t, i)) return false;
    std::size_t j = i + 1;
    while (j < t.size() && t[j].kind == TokKind::Punct &&
           (t[j].text == "*" || t[j].text == "&")) {
        ++j;
    }
    if (j >= t.size() || t[j].kind != TokKind::Ident) return false;  // nama variabel
    ++j;
    return j < t.size() && t[j].kind == TokKind::Punct && t[j].text == "[";
}

// ══════════════════════════════════════════════════════════════════════════
// Detektor Fase 3 — "periksa dulu, yang aman dilepas".
// Setiap detektor mengembalikan daftar (baris, rincian bahaya). Bila kosong,
// pemakaian itu tidak dituduh — itulah inti revisi: bukan melarang alatnya,
// tetapi pola pemakaian yang berbahaya.
// ══════════════════════════════════════════════════════════════════════════

// temuan detektor: di mana (baris+kolom) dan apa bahayanya
struct Bahaya {
    std::size_t line = 0;
    std::size_t col = 0;
    std::string detail;
};
using Temuan = std::vector<Bahaya>;

// satu sebab per (baris, aturan): cegah 76 laporan untuk satu baris yang sama
bool sudah_tercatat(const FileScan& scan, std::size_t line, const std::string& id) {
    for (const Violation& v : scan.violations) {
        if (v.line == line && v.rule_id == id) return true;
    }
    return false;
}

bool is_punct(const Token& t, const char* s) {
    return t.kind == TokKind::Punct && t.text == s;
}

std::size_t angka_dari(const std::string& s);      // didefinisikan di bagian detektor array
std::string fungsi_pemanggil(const std::vector<Token>& t, std::size_t i);
bool fungsi_membebaskan(const std::vector<Token>& t, const std::string& nama);
bool didefinisikan_lokal(const std::vector<Token>& t, const std::string& nama);
bool argumen_kedua_mirip_ukuran(const std::vector<Token>& t, std::size_t i);
bool kata_kunci_kontrol(const std::string& w);

// apakah token di indeks k tampak seperti DEKLARASI variabel baru?
// (T x; / T& x : / T* x = / T x =) — penting untuk membedakan variabel yang
// dideklarasikan ulang (shadowing) dari pemakaian objek yang sama.
bool tampak_seperti_deklarasi(const std::vector<Token>& t, std::size_t k) {
    if (k + 1 >= t.size() || t[k].kind != TokKind::Ident) return false;
    const bool ikut_tipe = k >= 1 && t[k - 1].kind == TokKind::Ident &&
                           !kata_kunci_kontrol(t[k - 1].text);  // "return r;" bukan T r
    // "T* p" = deklarasi; "*p" (mis. return *p;) = dereference, BUKAN deklarasi
    const bool ikut_penunjuk = k >= 2 && (is_punct(t[k - 1], "&") || is_punct(t[k - 1], "*")) &&
                               t[k - 2].kind == TokKind::Ident && !kata_kunci_kontrol(t[k - 2].text);
    if (!ikut_tipe && !ikut_penunjuk) return false;
    return is_punct(t[k + 1], ";") || is_punct(t[k + 1], "=") || is_punct(t[k + 1], ",") ||
           is_punct(t[k + 1], ":") || is_punct(t[k + 1], ")") || is_punct(t[k + 1], "{");
}

bool kata_kunci_kontrol(const std::string& w) {
    return w == "if" || w == "for" || w == "while" || w == "switch" || w == "catch" ||
           w == "sizeof" || w == "return" || w == "else" || w == "do";
}

// indeks '{' badan FUNGSI terdekat yang memuat token i (melewati blok if/for)
std::size_t badan_fungsi(const std::vector<Token>& t, std::size_t i) {
    std::vector<std::size_t> buka;
    int kedalaman = 0;
    for (std::size_t k = 0; k <= i && k < t.size(); ++k) {
        if (is_punct(t[k], "{")) {
            buka.push_back(k);
            ++kedalaman;
        } else if (is_punct(t[k], "}")) {
            --kedalaman;
        }
    }
    (void)kedalaman;
    for (auto it = buka.rbegin(); it != buka.rend(); ++it) {
        const std::size_t b = *it;
        if (b == 0 || !is_punct(t[b - 1], ")")) continue;  // harus nama(...) {
        int d = 0;
        for (std::size_t k = b - 1; k-- > 0;) {
            if (is_punct(t[k], ")")) {
                ++d;
            } else if (is_punct(t[k], "(")) {
                if (d == 0) {
                    const bool nama_fungsi =
                        k >= 1 && t[k - 1].kind == TokKind::Ident && !kata_kunci_kontrol(t[k - 1].text);
                    return nama_fungsi ? b : 0;
                }
                --d;
            }
        }
    }
    return 0;
}

// indeks '>' penutup badan yang dibuka di indeks buka
std::size_t badan_tertutup(const std::vector<Token>& t, std::size_t buka) {
    int d = 0;
    for (std::size_t k = buka; k < t.size(); ++k) {
        if (is_punct(t[k], "{")) ++d;
        else if (is_punct(t[k], "}")) {
            --d;
            if (d == 0) return k;
        }
    }
    return t.size();
}

// apakah fungsi dengan badan di indeks buka mengembalikan pointer/referensi?
// (menentukan apakah "return array;" benar-benar menggantung atau hanya salinan)
bool fungsi_balik_penunjuk(const std::vector<Token>& t, std::size_t buka) {
    int kedalaman = 0;
    for (std::size_t k = buka; k-- > 0;) {
        if (is_punct(t[k], ")")) {
            ++kedalaman;
        } else if (is_punct(t[k], "(")) {
            if (kedalaman == 0) {
                return k >= 1 && (is_punct(t[k - 1], "*") || is_punct(t[k - 1], "&"));
            }
            --kedalaman;
        }
    }
    return false;
}

// baris yang merupakan perintah preprosesor (#define, #include, ...) bukan kode
// yang berjalan — kata terlarang di dalam makro tidak boleh dituduh.
std::vector<char> baris_preprosesor(const std::vector<Token>& t) {
    std::size_t maks = 0;
    for (const Token& tok : t) maks = std::max(maks, tok.line);
    std::vector<char> tanda(maks + 2, 0);
    for (const Token& tok : t) {
        if (tok.kind == TokKind::Punct && tok.text == "#" && tok.col == 1) {
            tanda[tok.line] = 1;
        }
    }
    return tanda;
}

// wilayah tubuh struct/class — deklarasi di dalamnya adalah ANGGOTA tipe,
// bukan variabel lokal. Tanpa ini, "struct S { int a; };" akan disangka
// deklarasi variabel lokal dan memicu tuduhan palsu.
std::vector<char> wilayah_tipe(const std::vector<Token>& t) {
    std::vector<char> tanda(t.size(), 0);
    std::vector<bool> tumpukan;  // tiap '{': apakah tubuh tipe?
    bool tunggu_tipe = false;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i].kind == TokKind::Ident && (t[i].text == "struct" || t[i].text == "class" ||
                                     t[i].text == "union" || t[i].text == "enum")) {
            tunggu_tipe = true;
        } else if (tunggu_tipe && is_punct(t[i], ";")) {
            tunggu_tipe = false;  // "struct Foo f;" — bukan tubuh tipe
        }
        if (is_punct(t[i], "{")) {
            tumpukan.push_back(tunggu_tipe);
            tunggu_tipe = false;
        } else if (is_punct(t[i], "}")) {
            if (!tumpukan.empty()) tumpukan.pop_back();
        }
        bool di_dalam = false;
        for (bool b : tumpukan) {
            if (b) di_dalam = true;
        }
        tanda[i] = di_dalam ? 1 : 0;
    }
    return tanda;
}

// apakah pernyataan (dari token i sampai ';' bersarang) memuat angka tertentu?
// dipakai untuk mengenali "ukuran dikirim eksplisit", mis. snprintf(buf, 64, ...).
bool pernyataan_memuat_angka(const std::vector<Token>& t, std::size_t i, std::size_t angka) {
    int kedalaman = 0;
    for (std::size_t k = i; k < t.size(); ++k) {
        if (is_punct(t[k], "(")) {
            ++kedalaman;
        } else if (is_punct(t[k], ")")) {
            if (kedalaman == 0) break;
            --kedalaman;
        } else if (is_punct(t[k], ";") && kedalaman == 0) {
            break;
        } else if (t[k].kind == TokKind::Number && angka_dari(t[k].text) == angka) {
            return true;
        } else if (t[k].kind == TokKind::Ident && t[k].text == "sizeof") {
            return true;
        }
    }
    return false;
}

std::size_t angka_dari(const std::string& s) {
    try {
        // base 0 = auto-deteksi: 0x hex, 0b binary, 0 octal, desimal default
        return static_cast<std::size_t>(std::stoull(s, nullptr, 0));
    } catch (...) {
        return 0;
    }
}

// ── 1) array C ───────────────────────────────────────────────────────────
struct ArrayDecl {
    std::string name;
    std::size_t size = 0;         // 0 = ukuran tidak diketahui (mis. `int a[]`)
    std::size_t name_index = 0;   // posisi token nama (dilewati saat memeriksa)
};

std::size_t ukuran_array(const std::vector<Token>& t, std::size_t open_idx) {
    // t[open_idx] == '[' ; ukuran hanya terbaca bila isinya satu angka literal
    if (open_idx + 2 < t.size() && t[open_idx + 1].kind == TokKind::Number &&
        is_punct(t[open_idx + 2], "]")) {
        return angka_dari(t[open_idx + 1].text);
    }
    return 0;
}

std::vector<ArrayDecl> kumpulkan_array_c(const std::vector<Token>& t) {
    std::vector<ArrayDecl> out;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (!c_array_at(t, i)) continue;
        std::size_t j = i + 1;
        while (j < t.size() && (is_punct(t[j], "*") || is_punct(t[j], "&"))) ++j;
        if (j >= t.size() || t[j].kind != TokKind::Ident) continue;
        ArrayDecl d;
        d.name = t[j].text;
        d.name_index = j;
        if (j + 1 < t.size() && is_punct(t[j + 1], "[")) d.size = ukuran_array(t, j + 1);
        out.push_back(d);
    }
    return out;
}

Temuan periksa_array_c(const std::vector<Token>& t, const ProjectIndex* indeks) {
    Temuan masalah;
    for (const ArrayDecl& d : kumpulkan_array_c(t)) {
        // Pemakaian array hanya dinilai di BADAN FUNGSI tempat ia dideklarasikan.
        // Tanpa batas ini, variabel bernama sama di fungsi lain tertuduh — itulah
        // sumber pelanggaran terbanyak di Issue #2.
        const std::size_t fb = badan_fungsi(t, d.name_index);
        const std::size_t mulai = (fb != 0) ? fb : 0;
        const std::size_t akhir = (fb != 0) ? badan_tertutup(t, fb) : t.size();
        for (std::size_t i = mulai; i < akhir; ++i) {
            if (t[i].kind != TokKind::Ident || t[i].text != d.name) continue;
            if (i == d.name_index) continue;  // titik deklarasinya sendiri
            if (tampak_seperti_deklarasi(t, i)) continue;  // variabel BARU bernama sama

            auto prev_is = [&](const char* s) {
                return i > 0 && is_punct(t[i - 1], s);
            };
            auto next_is = [&](const char* s) {
                return i + 1 < t.size() && is_punct(t[i + 1], s);
            };
            auto prev_ident_is = [&](const char* s) {
                return i > 0 && t[i - 1].kind == TokKind::Ident && t[i - 1].text == s;
            };
            auto prev_prev_ident_is = [&](const char* s) {
                return i >= 2 && t[i - 2].kind == TokKind::Ident && t[i - 2].text == s;
            };

            // (1) akses lewat indeks
            if (next_is("[")) {
                if (d.size > 0 && i + 2 < t.size() && t[i + 2].kind == TokKind::Number) {
                    const std::size_t idx = angka_dari(t[i + 2].text);
                    if (idx >= d.size) {
                        masalah.push_back({t[i].line, t[i].col,
                                           "indeks " + t[i + 2].text + " melewati ukuran array '" +
                                               d.name + "' (" + std::to_string(d.size) + ")"});
                    }
                }
                continue;  // indeks tidak diketahui (variabel) = tidak bisa diverifikasi → dilepas
            }

            // (2) dikirim ke fungsi — kecuali helper yang tahu ukurannya
            if ((prev_is("(") || prev_is(",")) && (next_is(",") || next_is(")"))) {
                if (prev_prev_ident_is("sizeof") || prev_prev_ident_is("size") ||
                    prev_prev_ident_is("ssize") || prev_prev_ident_is("begin") ||
                    prev_prev_ident_is("end") || prev_prev_ident_is("cbegin") ||
                    prev_prev_ident_is("cend")) {
                    continue;
                }
                // konstruktor penyalin (std::string s(nama)) menyalin datanya
                const std::string fn = fungsi_pemanggil(t, i);
                if (fn == "string" || fn == "vector" || fn == "string_view" || fn == "span" ||
                    fn == "array" || fn == "make_pair" || fn == "make_tuple") {
                    continue;
                }
                // pola "<fn>(<array>, <ukuran>)": panjang ikut di panggilan yang
                // sama (mis. append(buf, r), kirim(buf, len)) → penerima tahu
                // batasnya. Hanya bila argumen kedua MEMANG mirip ukuran:
                // angka, cast ke size_t, atau nama yang lazim dipakai panjang.
                if (next_is(",") && argumen_kedua_mirip_ukuran(t, i)) {
                    continue;
                }
                // fungsi yang dinamanya TAHU ukurannya (punya parameter pointer +
                // ukuran, di berkas ini ATAU berkas lain) → aman dikirimi array.
                if (indeks != nullptr && indeks->sadar_ukuran(fn)) continue;
                // ukuran dikirim EKSPLISIT di pernyataan yang sama → aman
                if (d.size > 0 && pernyataan_memuat_angka(t, i, d.size)) continue;
                masalah.push_back({t[i].line, t[i].col, "array '" + d.name +
                                                 "' dikirim ke fungsi — penerima tidak tahu ukurannya"});
                continue;
            }
            // (3) alamatnya diambil keluar lingkup
            if (prev_is("&")) {
                masalah.push_back({t[i].line, t[i].col, "alamat array '" + d.name + "' diambil keluar lingkupnya"});
                continue;
            }
            // (4) dikembalikan keluar lingkup — hanya bila fungsinya mengembalikan
            //     penunjuk/referensi. "std::string f() { return buf; }" aman
            //     karena buf disalin, bukan alamatnya yang keluar.
            if (prev_ident_is("return")) {
                const std::size_t fb = badan_fungsi(t, i);
                if (fb != 0 && !fungsi_balik_penunjuk(t, fb)) continue;
                masalah.push_back({t[i].line, t[i].col, "array '" + d.name + "' dikembalikan keluar dari lingkupnya"});
                continue;
            }
            // (5) disalin ke variabel/penunjuk lain
            if (prev_is("=")) {
                masalah.push_back({t[i].line, t[i].col, "array '" + d.name +
                                                 "' disalin ke variabel lain — ukurannya hilang"});
                continue;
            }
            // (6) aritmetika penunjuk
            if (next_is("+") || next_is("-")) {
                masalah.push_back({t[i].line, t[i].col, "aritmetika penunjuk pada array '" + d.name +
                                                 "' — ukurannya hilang"});
                continue;
            }
        }
    }
    return masalah;
}

// ── 2) malloc / free ───────────────────────────────────────────────────────
struct MEvent {
    std::size_t index = 0;
    std::size_t line = 0;
    std::size_t col = 0;
    std::string var;
    int type = 0;  // 0 = malloc/calloc, 1 = free, 2 = pemakaian, 3 = realloc
};

// variabel tujuan alokasi: ... [nama] = malloc(
std::string var_sebelum_sama_dengan(const std::vector<Token>& t, std::size_t alloc_idx) {
    for (std::size_t k = alloc_idx; k-- > 0;) {
        if (is_punct(t[k], ";")) return "";
        if (!is_punct(t[k], "=")) continue;
        for (std::size_t m = k; m-- > 0;) {
            if (t[m].kind == TokKind::Ident) return t[m].text;
            if (is_punct(t[m], "*") || is_punct(t[m], "&") || is_punct(t[m], ">")) continue;
            return "";
        }
        return "";
    }
    return "";
}

Temuan periksa_malloc_free(const std::vector<Token>& t, const ProjectIndex* indeks) {
    Temuan masalah;
    std::vector<MEvent> ev;

    // peristiwa alokasi & pembebasan
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        const bool bebas = (t[i].text == "free");
        const bool alok = (t[i].text == "malloc" || t[i].text == "calloc" || t[i].text == "realloc");
        if ((!bebas && !alok) || i + 1 >= t.size() || !is_punct(t[i + 1], "(")) continue;

        if (bebas) {
            if (i + 2 < t.size() && t[i + 2].kind == TokKind::Ident) {
                MEvent e;
                e.index = i + 2;
                e.line = t[i + 2].line;
                e.col = t[i + 2].col;
                e.var = t[i + 2].text;
                e.type = 1;
                ev.push_back(e);
            }
        } else {
            const std::string var = var_sebelum_sama_dengan(t, i);
            if (var.empty()) continue;
            MEvent e;
            e.index = i;
            e.line = t[i].line;
            e.col = t[i].col;
            e.var = var;
            e.type = (t[i].text == "realloc") ? 3 : 0;
            ev.push_back(e);
        }
    }

    // memori berasal dari FUNGSI PENGALOKASI di projek: T* p = buat(...) —
    // alokasinya ada di berkas lain, tapi kewajiban membebaskannya tetap ada.
    // Dua penjaga supaya tidak kaku:
    //  1) nama fungsi yang DITEFINISIKAN di berkas ini menang (definisi lokal
    //     lebih dahulu daripada informasi antar-berkas),
    //  2) hanya target bertipe penunjuk (T* p = ...) yang dianggap memiliki
    //     kewajiban membebaskan — std::string s = buat() bukan milik memori.
    if (indeks != nullptr) {
        for (std::size_t i = 0; i + 1 < t.size(); ++i) {
            if (t[i].kind != TokKind::Ident) continue;
            if (!indeks->pengalokasi(t[i].text)) continue;
            if (!is_punct(t[i + 1], "(")) continue;
            if (didefinisikan_lokal(t, t[i].text)) continue;
            const std::string var = var_sebelum_sama_dengan(t, i);
            if (var.empty()) continue;
            // penunjuk? cari '*' pada pernyataan tugas sebelum '='
            bool penunjuk = false;
            for (std::size_t k = i; k-- > 0;) {
                if (is_punct(t[k], ";") || is_punct(t[k], "{") || is_punct(t[k], "}")) break;
                if (is_punct(t[k], "*")) penunjuk = true;
            }
            if (!penunjuk) continue;
            MEvent e;
            e.index = i;
            e.line = t[i].line;
            e.col = t[i].col;
            e.var = var;
            e.type = 0;
            ev.push_back(e);
        }
    }

    // peristiwa pemakaian variabel yang dilacak
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        bool dilacak = false;
        for (const MEvent& e : ev) {
            if (e.var == t[i].text) dilacak = true;
        }
        if (!dilacak) continue;
        if (i > 0 && is_punct(t[i - 1], "=")) continue;                        // penugasan pointer itu sendiri
        if (i >= 2 && is_punct(t[i - 1], "(") && t[i - 2].text == "free") continue;  // argumen free(...)
        MEvent e;
        e.index = i;
        e.line = t[i].line;
        e.col = t[i].col;
        e.var = t[i].text;
        e.type = 2;
        ev.push_back(e);
    }

    std::stable_sort(ev.begin(), ev.end(),
                     [](const MEvent& a, const MEvent& b) { return a.index < b.index; });

    std::map<std::string, std::size_t> alokasi, pembebasan, terakhir;
    for (const MEvent& e : ev) {
        if (e.type == 0 || e.type == 3) {
            if (e.type == 0) ++alokasi[e.var];
            terakhir[e.var] = 0;  // realloc ikut "mengganti" isi pointer
        } else if (e.type == 1) {
            ++pembebasan[e.var];
            const auto it = terakhir.find(e.var);
            if (it != terakhir.end() && it->second == 1) {
                masalah.push_back({e.line, e.col, "memori variabel '" + e.var +
                                               "' dibebaskan lebih dari sekali (free ganda)"});
            }
            terakhir[e.var] = 1;
        } else {
            const auto it = terakhir.find(e.var);
            if (it != terakhir.end() && it->second == 1) {
                masalah.push_back({e.line, e.col, "variabel '" + e.var +
                                               "' dipakai setelah memori dibebaskan"});
            }
        }
    }
    auto transfer_pthread = kumpulkan_transfer_pthread(t);

    for (const auto& kv : alokasi) {
        const std::size_t f = pembebasan.count(kv.first) ? pembebasan[kv.first] : 0;
        if (kv.second > f) {
            // pointer sempat DILEWATKAN ke fungsi lain yang (di berkas ini) memuat
            // free/delete → pembebasan bisa terjadi di sana; jangan menuduh bocor.
            // Fungsi lain (mis. printf) tidak mengubah status: tetap bocor.
            bool dilewatkan = false;
            // Cek apakah ditransfer ke pthread_create
            if (transfer_pthread.count(kv.first) > 0) {
                dilewatkan = true;
            } else {
                for (std::size_t i = 0; i < t.size(); ++i) {
                    if (t[i].kind != TokKind::Ident || t[i].text != kv.first) continue;
                    const bool arg = ((i > 0 && is_punct(t[i - 1], "(")) || (i > 0 && is_punct(t[i - 1], ","))) &&
                                    ((i + 1 < t.size() && is_punct(t[i + 1], ",")) ||
                                     (i + 1 < t.size() && is_punct(t[i + 1], ")")));
                    if (arg && (fungsi_membebaskan(t, fungsi_pemanggil(t, i)) ||
                               (indeks != nullptr && indeks->membebaskan(fungsi_pemanggil(t, i))))) {
                        dilewatkan = true;
                        break;
                    }
                }
            }
            if (dilewatkan) continue;
            std::size_t line = 0, col = 0;
            for (const MEvent& e : ev) {
                if (e.var == kv.first && e.type == 0) { line = e.line; col = e.col; }  // alokasi terakhir
            }
            masalah.push_back({line, col, "memori variabel '" + kv.first +
                                            "' tidak pernah dibebaskan (bocor)"});
        }
    }
    return masalah;
}

// ── 3) union ──────────────────────────────────────────────────────────────
Temuan periksa_union(const std::vector<Token>& t) {
    Temuan masalah;

    // nama tipe union (lewati union anonim: `union { ... }`)
    std::vector<std::string> tipe;
    for (std::size_t i = 0; i + 1 < t.size(); ++i) {
        if (t[i].kind == TokKind::Ident && t[i].text == "union" && t[i + 1].kind == TokKind::Ident) {
            tipe.push_back(t[i + 1].text);
        }
    }
    if (tipe.empty()) return masalah;

    // variabel bertipe union
    std::map<std::string, std::string> var_tipe;
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        for (const std::string& ty : tipe) {
            if (t[i].kind != TokKind::Ident || t[i].text != ty) continue;
            std::size_t j = i + 1;
            while (j < t.size() && is_punct(t[j], "*")) ++j;
            if (j + 1 < t.size() && t[j].kind == TokKind::Ident &&
                (is_punct(t[j + 1], ";") || is_punct(t[j + 1], ",") ||
                 is_punct(t[j + 1], "=") || is_punct(t[j + 1], ")"))) {
                var_tipe[t[j].text] = ty;
            }
        }
    }

    // akses anggota: var.anggota  atau  var->anggota
    std::map<std::string, std::string> anggota_aktif;
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        const auto it = var_tipe.find(t[i].text);
        if (it == var_tipe.end()) continue;
        if (!is_punct(t[i + 1], ".") && !is_punct(t[i + 1], "->")) continue;
        if (t[i + 2].kind != TokKind::Ident) continue;
        const std::string anggota = t[i + 2].text;
        const bool tulis = i + 3 < t.size() && is_punct(t[i + 3], "=");
        std::string& aktif = anggota_aktif[it->first];
        if (tulis) {
            aktif = anggota;  // pencatatan anggota aktif
        } else if (!aktif.empty() && aktif != anggota) {
            masalah.push_back({t[i].line, t[i].col, "union '" + it->first + "' dibaca anggota '" + anggota +
                                               "' padahal anggota aktif adalah '" + aktif + "'"});
        }
    }
    return masalah;
}

// ── 4) std::vector / std::array dengan ukuran yang diketahui ────────────────
struct WadahDecl {
    std::string name;
    std::size_t size = 0;
    std::size_t name_index = 0;
};

std::vector<WadahDecl> kumpulkan_wadah(const std::vector<Token>& t) {
    std::vector<WadahDecl> out;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        if (t[i].text != "vector" && t[i].text != "array") continue;

        int kedalaman = 0;                 // lewati daftar templat <...>
        std::size_t j = i + 1;
        std::size_t angka_terakhir = 0;
        while (j < t.size()) {
            if (is_punct(t[j], "<")) {
                ++kedalaman;
            } else if (is_punct(t[j], ">")) {
                if (kedalaman == 0) break;
                --kedalaman;
                if (kedalaman == 0) break;  // tutup templat terakhir
            } else if (t[j].kind == TokKind::Number) {
                angka_terakhir = j;
            }
            ++j;
        }
        if (j >= t.size() || !is_punct(t[j], ">")) continue;

        const std::size_t nama = j + 1;
        if (nama >= t.size() || t[nama].kind != TokKind::Ident) continue;

        WadahDecl d;
        d.name = t[nama].text;
        d.name_index = nama;
        if (nama + 3 < t.size() && is_punct(t[nama + 1], "(") &&
            t[nama + 2].kind == TokKind::Number && is_punct(t[nama + 3], ")")) {
            d.size = angka_dari(t[nama + 2].text);                    // v(N)
        } else if ((nama + 2 < t.size() && is_punct(t[nama + 1], "=") && is_punct(t[nama + 2], "{")) ||
                   (nama + 1 < t.size() && is_punct(t[nama + 1], "{"))) {
            const std::size_t buka = is_punct(t[nama + 1], "{") ? nama + 1 : nama + 2;  // v = {..} atau v{..}
            int kurawa = 1;
            std::size_t k = buka + 1;
            std::size_t elemen = 1;
            while (k < t.size() && kurawa > 0) {
                if (is_punct(t[k], "{")) ++kurawa;
                else if (is_punct(t[k], "}")) --kurawa;
                else if (is_punct(t[k], ",") && kurawa == 1) ++elemen;
                ++k;
            }
            d.size = elemen;
        } else if (angka_terakhir != 0 && t[angka_terakhir].kind == TokKind::Number) {
            d.size = angka_dari(t[angka_terakhir].text);              // std::array<T, N>
        }
        if (d.size > 0) out.push_back(d);
    }
    return out;
}

// baris operasi pertama yang mengubah ukuran wadah (setelah itu ukuran awal
// tidak again berlaku — jangan menuduh berdasarkan ukuran lama).
std::size_t baris_pengubah_ukuran(const std::vector<Token>& t, const std::string& nama) {
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || t[i].text != nama) continue;
        if (!(is_punct(t[i + 1], ".") || is_punct(t[i + 1], "->"))) continue;
        const std::string& m = t[i + 2].text;
        if (m == "push_back" || m == "emplace_back" || m == "emplace" || m == "insert" ||
            m == "erase" || m == "resize" || m == "clear" || m == "assign" ||
            m == "pop_back") {
            return t[i].line;
        }
    }
    return 0;  // tidak ada → ukuran awal tetap berlaku
}

Temuan periksa_wadah(const std::vector<Token>& t) {
    Temuan masalah;
    for (const WadahDecl& d : kumpulkan_wadah(t)) {
        const std::size_t batas = baris_pengubah_ukuran(t, d.name);
        for (std::size_t i = 0; i < t.size(); ++i) {
            if (t[i].kind != TokKind::Ident || t[i].text != d.name) continue;
            if (i == d.name_index) continue;
            if (i + 1 >= t.size() || !is_punct(t[i + 1], "[")) continue;  // .at() aman; [] diperiksa
            if (batas != 0 && t[i].line >= batas) continue;  // ukuran sudah berubah → tak diketahui
            if (i + 2 < t.size() && t[i + 2].kind == TokKind::Number) {
                const std::size_t idx = angka_dari(t[i + 2].text);
                if (idx >= d.size) {
                    masalah.push_back({t[i].line, t[i].col,
                                       "indeks " + t[i + 2].text + " melewati ukuran wadah '" +
                                           d.name + "' (" + std::to_string(d.size) + ")"});
                }
            }
        }
    }
    return masalah;
}

// ── 5) fungsi mengembalikan referensi/pointer ke variabel lokal ────────────
Temuan periksa_return_lokal(const std::vector<Token>& t) {
    Temuan masalah;
    static const char* kPernyataan[] = {"return", "if",   "for",   "while", "sizeof",
                                        "new",    "delete", "case", "switch", "else", "do"};
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (!is_punct(t[i], "*") && !is_punct(t[i], "&")) continue;  // mengembalikan * atau &
        if (t[i + 1].kind != TokKind::Ident || !is_punct(t[i + 2], "(")) continue;

        int kurung = 1;
        std::size_t j = i + 3;
        while (j < t.size() && kurung > 0) {
            if (is_punct(t[j], "(")) ++kurung;
            else if (is_punct(t[j], ")")) --kurung;
            ++j;
        }
        if (j >= t.size() || !is_punct(t[j], "{")) continue;  // badan fungsi
        const std::string fungsi = t[i + 1].text;

        int kurawa = 1;
        std::size_t k = j + 1;
        while (k < t.size() && kurawa > 0) {
            if (is_punct(t[k], "{")) ++kurawa;
            else if (is_punct(t[k], "}")) --kurawa;
            ++k;
        }
        const std::size_t akhir = k;

        std::vector<std::string> lokal;
        for (std::size_t m = j + 1; m + 1 < akhir; ++m) {
            if (t[m].kind != TokKind::Ident) continue;
            if (m < 1 || t[m - 1].kind != TokKind::Ident) continue;  // <tipe> <nama>
            if (!(m + 1 < t.size() && (is_punct(t[m + 1], ";") || is_punct(t[m + 1], "=")))) continue;
            if (m >= 2 && t[m - 2].kind == TokKind::Ident && t[m - 2].text == "static") continue;
            // "static" di mana pun dalam pernyataan yang sama → hidup sepanjang program
            bool statis = false;
            for (std::size_t b = m; b-- > 0;) {
                if (t[b].kind == TokKind::Ident && t[b].text == "static") { statis = true; break; }
                if (is_punct(t[b], ";") || is_punct(t[b], "{") || is_punct(t[b], "}")) break;
            }
            if (statis) continue;
            bool kunci = false;
            for (const char* w : kPernyataan) {
                if (t[m - 1].text == w) kunci = true;
            }
            if (!kunci) lokal.push_back(t[m].text);
        }

        for (std::size_t m = j + 1; m + 1 < akhir; ++m) {
            if (!(t[m].kind == TokKind::Ident && t[m].text == "return")) continue;
            std::size_t q = m + 1;
            if (q < t.size() && is_punct(t[q], "&")) ++q;
            if (q >= t.size() || t[q].kind != TokKind::Ident) continue;
            // "return it->second" / "return obj.nilai": yang dikembalikan adalah
            // isi objek (mis. milik std::map), BUKAN variabel lokalnya sendiri.
            if (q + 1 < t.size() && (is_punct(t[q + 1], "->") || is_punct(t[q + 1], "."))) {
                continue;
            }
            // nama lokal yang diikuti operator perbandingan = bagian KONDISI
            // (mis. ternary "return it == end() ? nullptr : &it->second;"),
            // bukan nilai yang dikembalikan. Catatan: lexer ini memisahkan
            // "==" menjadi dua token '=', jadi perbandingan diperiksa per pasang.
            if (q + 1 < t.size() && t[q + 1].kind == TokKind::Punct) {
                const std::string& o = t[q + 1].text;
                const bool banding = o == "<" || o == ">" || o == "!" ||
                                      (o == "=" && q + 2 < t.size() && is_punct(t[q + 2], "=")) ||
                                      (o == "&" && q + 2 < t.size() && is_punct(t[q + 2], "&")) ||
                                      (o == "|" && q + 2 < t.size() && is_punct(t[q + 2], "|"));
                if (banding) continue;
            }
            for (const std::string& l : lokal) {
                if (t[q].text != l) continue;
                masalah.push_back({t[m].line, t[q].col,
                                   "fungsi '" + fungsi +
                                       "' mengembalikan referensi/pointer ke variabel lokal '" + l +
                                       "' — memori di dalamnya lenyap setelah fungsi selesai"});
            }
        }
    }
    return masalah;
}

// Cek apakah t[i] (tipe bawaan) adalah bagian dari deklarasi typedef/using dalam
// pernyataan yang sama, mis. "typedef unsigned int uint32_t;" atau "using X = int;".
// Jika ya, nama setelahnya adalah nama TIPE, bukan variabel yang butuh inisialisasi
// (Issue #6: false positive pada typedef/prototipe).
bool bagian_dari_typedef_atau_using(const std::vector<Token>& t, std::size_t i) {
    std::size_t mulai = 0;
    for (std::size_t p = i; p-- > 0;) {
        if (is_punct(t[p], ";")) { mulai = p + 1; break; }
    }
    for (std::size_t p = i; p-- > mulai;) {
        if (t[p].kind == TokKind::Ident &&
            (t[p].text == "typedef" || t[p].text == "using")) {
            return true;
        }
    }
    return false;
}

// ── 6) variabel bawaan dipakai sebelum diisi ───────────────────────────────
Temuan periksa_uninit(const std::vector<Token>& t, const ProjectIndex* indeks) {
    Temuan masalah;
    static const char* kTipeBawaan[] = {"int",    "char",   "float",  "double", "bool",
                                        "void",   "long",   "short",  "unsigned",
                                        "signed", "wchar_t", "size_t", "int8_t",
                                        "int16_t", "int32_t", "int64_t", "uint8_t",
                                        "uint16_t", "uint32_t", "uint64_t", "char8_t",
                                        "char16_t", "char32_t", "byte"};
    auto bawaan = [&](const std::string& w) {
        for (const char* b : kTipeBawaan) {
            if (w == b) return true;
        }
        return false;
    };

    struct Deklarasi {
        std::string name;
        std::size_t idx;
    };
    const std::vector<char> di_tipe = wilayah_tipe(t);  // anggota struct != variabel lokal
    std::vector<Deklarasi> dek;
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || !bawaan(t[i].text)) continue;
        if (t[i + 1].kind != TokKind::Ident) continue;
        if (!is_punct(t[i + 2], ";")) continue;  // tanpa nilai awal
        if (di_tipe[i]) continue;                // anggota struct/class
        // "typedef unsigned int uint32_t;" / "using X = int;" → nama TIPE, bukan
        // variabel yang perlu diisi (Issue #6).
        if (bagian_dari_typedef_atau_using(t, i)) continue;
        dek.push_back({t[i + 1].text, i + 1});
    }

    for (const Deklarasi& d : dek) {
        bool alamat_dilewat = false;  // f(&x) → calon inisialisasi; jangan dikaku
        for (std::size_t i = d.idx + 1; i < t.size(); ++i) {
            if (t[i].kind != TokKind::Ident || t[i].text != d.name) continue;
            // dipakai sebagai NAMA TIPE (mis. "uint16_t x") → bukan pembacaan nilai
            if (i + 1 < t.size() &&
                (t[i + 1].kind == TokKind::Ident || is_punct(t[i + 1], "*") ||
                 is_punct(t[i + 1], "&") || is_punct(t[i + 1], "<") || is_punct(t[i + 1], "::"))) {
                continue;
            }
            // alamat diambil (&x) atau sizeof(x) TIDAK membaca nilai → bukan pelanggaran
            if (i >= 1 && is_punct(t[i - 1], "&")) {
                // dilewatkan sebagai argumen fungsi: isi(&x) → anggap diisi di sana
                if (i >= 2 && is_punct(t[i - 2], "(") && i >= 3 &&
                    t[i - 3].kind == TokKind::Ident) {
                    alamat_dilewat = true;
                }
                continue;
            }
            if (i >= 1 && t[i - 1].kind == TokKind::Ident && t[i - 1].text == "sizeof") continue;
            if (i >= 2 && t[i - 2].kind == TokKind::Ident && t[i - 2].text == "sizeof") continue;
            // dilewatkan ke fungsi yang punya parameter KELUARAN (non-const
            // reference/pointer, dilihat dari indeks projek): f(s, i, cp, n)
            // bisa mengisi cp dan n → jangan dituduh.
            if (indeks != nullptr && alamat_dilewat == false) {
                const bool argumen =
                    (i >= 1 && (is_punct(t[i - 1], "(") || is_punct(t[i - 1], ","))) &&
                    (i + 1 < t.size() &&
                     (is_punct(t[i + 1], ",") || is_punct(t[i + 1], ")")));
                if (argumen && indeks->ada_param_keluar(fungsi_pemanggil(t, i))) {
                    alamat_dilewat = true;
                }
            }
            if (alamat_dilewat) break;  // sudah bisa diisi lewat penunjuk → aman
            bool tulis = false;
            if (i + 2 < t.size() && t[i + 1].kind == TokKind::Punct) {
                const std::string& op = t[i + 1].text;
                const bool arit = (op == "+" || op == "-" || op == "*" || op == "/" ||
                                   op == "%" || op == "&" || op == "|" || op == "^");
                if (op == "=" || (arit && is_punct(t[i + 2], "="))) tulis = true;
            }
            if (!tulis && i + 2 < t.size() && is_punct(t[i + 1], "+") && is_punct(t[i + 2], "+")) tulis = true;   // x++
            if (!tulis && i >= 2 && is_punct(t[i - 1], "+") && is_punct(t[i - 2], "+")) tulis = true;              // ++x
            if (!tulis && i >= 1 && is_punct(t[i - 1], ">")) tulis = true;                                        // >> x
            if (tulis) break;  // sudah diisi lebih dulu → aman
            masalah.push_back({t[i].line, t[i].col,
                               "variabel '" + d.name +
                                   "' dipakai sebelum diisi (deklarasi tanpa nilai awal)"});
            break;
        }
    }
    return masalah;
}

// ── 7) penunjuk null dipakai (dereference) tanpa diperiksa ─────────────────
Temuan periksa_null(const std::vector<Token>& t) {
    Temuan masalah;
    struct Var {
        std::string name;
        std::size_t idx;
    };
    std::vector<Var> vars;
    for (std::size_t i = 0; i + 4 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        if (!(is_punct(t[i + 1], "*") || is_punct(t[i + 1], "&"))) continue;
        if (t[i + 2].kind != TokKind::Ident || !is_punct(t[i + 3], "=")) continue;
        // nilai awal null: nullptr, NULL, atau 0 (literal angka nol)
        bool is_null = false;
        if (t[i + 4].kind == TokKind::Ident &&
            (t[i + 4].text == "nullptr" || t[i + 4].text == "NULL")) {
            is_null = true;
        } else if (t[i + 4].kind == TokKind::Number && t[i + 4].text == "0") {
            is_null = true;  // int* p = 0; → pointer null
        }
        if (!is_null) continue;
        vars.push_back({t[i + 2].text, i + 2});
    }

    for (const Var& v : vars) {
        bool sudah_cek = false;
        // posisi penjaga: setiap if(...)/while(...)/assert(...) yang memuat
        // nama ini di dalam kondisinya. Ini mengenali "if (d.mu) { d.mu->… }"
        // — penjaganya berupa akses anggota, bukan variabel polos.
        std::vector<std::size_t> posisi_penjaga;
        for (std::size_t g = 0; g + 1 < t.size(); ++g) {
            if (t[g].kind != TokKind::Ident) continue;
            if (!(t[g].text == "if" || t[g].text == "while" || t[g].text == "assert")) continue;
            if (!is_punct(t[g + 1], "(")) continue;
            int d = 1;
            std::size_t j = g + 2;
            bool memuat = false;
            while (j < t.size() && d > 0) {
                if (is_punct(t[j], "(")) ++d;
                else if (is_punct(t[j], ")")) --d;
                if (d > 0 && t[j].kind == TokKind::Ident && t[j].text == v.name) memuat = true;
                ++j;
            }
            if (memuat) posisi_penjaga.push_back(g);
        }

        for (std::size_t i = v.idx + 1; i < t.size(); ++i) {
            // penjaga yang sudah dilewati → pemakaian sesudahnya dianggap aman
            for (const std::size_t p : posisi_penjaga) {
                if (p < i) sudah_cek = true;
            }
            if (t[i].kind != TokKind::Ident || t[i].text != v.name) continue;
            // penunjung diisi ulang (p = ...) → aman sejak titik ini.
            // catatan: "*p = ..." BUKAN pengisian pointer — itu tulis-lewat-penunjuk.
            const bool tulis_lewat = i >= 1 && is_punct(t[i - 1], "*");
            if (!tulis_lewat && i + 1 < t.size() && is_punct(t[i + 1], "=")) break;

            if (i >= 2 && is_punct(t[i - 1], "(") && t[i - 2].kind == TokKind::Ident &&
                (t[i - 2].text == "if" || t[i - 2].text == "while" || t[i - 2].text == "assert")) {
                sudah_cek = true;
                continue;
            }
            if (i + 1 < t.size() && is_punct(t[i + 1], "!")) {  // p != nullptr
                sudah_cek = true;
                continue;
            }
            const bool deref = (i >= 1 && is_punct(t[i - 1], "*")) ||
                               (i + 1 < t.size() && (is_punct(t[i + 1], "->") || is_punct(t[i + 1], "[")));
            if (deref && !sudah_cek) {
                masalah.push_back({t[i].line, t[i].col,
                                   "penunjuk '" + v.name +
                                       "' bernilai null dipakai (dereference) tanpa diperiksa"});
                break;
            }
        }
    }
    return masalah;
}

// ── indeks antar-fungsi (dibangun sekali dari semua berkas) ─────────────────
namespace {

// parameter memuat penunjuk DAN ukuran → fungsinya "tahu" batas memorinya
bool parametri_sadar_ukuran(const std::vector<Token>& t, std::size_t buka, std::size_t tutup) {
    bool penunjuk = false, ukuran = false;
    for (std::size_t i = buka; i < tutup && i < t.size(); ++i) {
        if (is_punct(t[i], "*") || is_punct(t[i], "[")) penunjuk = true;
        if (t[i].kind == TokKind::Ident &&
            (t[i].text == "size_t" || t[i].text == "size_type" || t[i].text == "length" ||
             t[i].text == "count" || t[i].text == "n" || t[i].text == "ukuran")) {
            ukuran = true;
        }
    }
    return penunjuk && ukuran;
}

void indeks_satu_berkas(const std::string& path, const std::vector<Token>& t,
                        ProjectIndex& indeks) {
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        if (!is_punct(t[i + 1], "(")) continue;               // nama( ...
        // hanya definisi (bukan pemanggilan): harus ditutup ')' lalu '{'
        int kurung = 1;
        std::size_t j = i + 2;
        while (j < t.size() && kurung > 0) {
            if (is_punct(t[j], "(")) ++kurung;
            else if (is_punct(t[j], ")")) --kurung;
            ++j;
        }
        if (j >= t.size() || !is_punct(t[j], "{")) continue;

        const std::string nama = t[i].text;
        if (indeks.fungsi.count(nama) != 0) continue;         // definisi pertama menang

        FunctionInfo info;
        info.file = path;
        info.sadar_ukuran = parametri_sadar_ukuran(t, i + 2, j - 1);
        const bool balik_penunjuk = i >= 1 && (is_punct(t[i - 1], "*") || is_punct(t[i - 1], "&"));
        bool badan_mengalokasi = false;
        // parameter keluaran: "T& x" atau "T* x" tanpa const di depannya
        for (std::size_t p = i + 2; p + 1 < j; ++p) {
            const bool penunjuk = is_punct(t[p], "&") || is_punct(t[p], "*");
            if (!penunjuk) continue;
            if (t[p + 1].kind != TokKind::Ident) continue;
            const bool terkekang = p >= 1 && t[p - 1].kind == TokKind::Ident && t[p - 1].text == "const";
            if (!terkekang) info.param_keluar = true;
        }

        int kurawa = 1;
        std::size_t k = j + 1;
        while (k < t.size() && kurawa > 0) {
            if (is_punct(t[k], "{")) {
                ++kurawa;
            } else if (is_punct(t[k], "}")) {
                --kurawa;
            } else if (t[k].kind == TokKind::Ident) {
                if (t[k].text == "free" || t[k].text == "delete" || t[k].text == "realloc") {
                    info.membebaskan = true;
                }
                if (t[k].text == "malloc" || t[k].text == "calloc" || t[k].text == "new") {
                    badan_mengalokasi = true;
                }
            }
            ++k;
        }
        // pengalokasi = mengembalikan penunjuk/referensi DAN benar-benar
        // mengalokasi di dalamnya. Mengembalikan referensi ke parameter atau
        // static BUKAN pengalokasi (pemanggil tidak perlu membebaskan).
        info.pengalokasi = balik_penunjuk && badan_mengalokasi;
        indeks.fungsi[nama] = info;
    }
}

}  // namespace

// apakah fungsi bernama ini DIDEFINISIKAN di berkas yang sama?
// (definisi lokal lebih dahulu daripada informasi antar-berkas)
bool didefinisikan_lokal(const std::vector<Token>& t, const std::string& nama) {
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || t[i].text != nama) continue;
        if (!is_punct(t[i + 1], "(")) continue;
        int kurung = 1;
        std::size_t j = i + 2;
        while (j < t.size() && kurung > 0) {
            if (is_punct(t[j], "(")) ++kurung;
            else if (is_punct(t[j], ")")) --kurung;
            ++j;
        }
        if (j < t.size() && is_punct(t[j], "{")) return true;
    }
    return false;
}

// nama fungsi pemanggil untuk argumen pada posisi i:  ..., nama(arg
// Bentuk konstruksi "<tipe> <nama>(arg" diperlakukan khusus: pemanggilnya
// adalah TIPENYA (mis. std::string s(nama) → "string"), bukan nama variabel.
std::string fungsi_pemanggil(const std::vector<Token>& t, std::size_t i) {
    int kedalaman = 0;
    for (std::size_t k = i; k-- > 0;) {
        if (is_punct(t[k], ")")) {
            ++kedalaman;
        } else if (is_punct(t[k], "(")) {
            if (kedalaman == 0) {
                if (k == 0 || t[k - 1].kind != TokKind::Ident) return "";
                const std::string nama = t[k - 1].text;
                if (k >= 2 && t[k - 2].kind == TokKind::Ident && !kata_kunci_kontrol(t[k - 2].text)) {
                    return t[k - 2].text;  // <tipe> <nama>( ... → pemanggil = tipe
                }
                return nama;
            }
            --kedalaman;
        }
    }
    return "";
}

// apakah tubuh fungsi ini (didefinisikan di berkas yang sama) memuat pembebasan?
bool fungsi_membebaskan(const std::vector<Token>& t, const std::string& nama) {
    if (nama.empty()) return false;
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || t[i].text != nama) continue;
        if (!is_punct(t[i + 1], "(")) continue;
        int kurung = 1;
        std::size_t j = i + 2;
        while (j < t.size() && kurung > 0) {
            if (is_punct(t[j], "(")) ++kurung;
            else if (is_punct(t[j], ")")) --kurung;
            ++j;
        }
        if (j >= t.size() || !is_punct(t[j], "{")) continue;  // bukan definisi fungsi
        int kurawa = 1;
        std::size_t k = j + 1;
        while (k < t.size() && kurawa > 0) {
            if (t[k].kind == TokKind::Ident &&
                (t[k].text == "free" || t[k].text == "delete" || t[k].text == "realloc")) {
                return true;
            }
            if (is_punct(t[k], "{")) ++kurawa;
            else if (is_punct(t[k], "}")) --kurawa;
            ++k;
        }
    }
    return false;
}

// apakah argumen kedua dari pemanggilan ini mirip UKURAN?
// (angka, cast (size_t)x, atau ident bernama len/n/size/…)
bool argumen_kedua_mirip_ukuran(const std::vector<Token>& t, std::size_t i) {
    std::size_t k = i + 2;  // token setelah ','
    if (k >= t.size()) return false;
    if (t[k].kind == TokKind::Number) return true;
    if (is_punct(t[k], "(")) {
        // (size_t) x  /  (std::size_t) x  /  (int) x
        if (k + 1 < t.size() && t[k + 1].kind == TokKind::Ident &&
            (t[k + 1].text == "size_t" || t[k + 1].text == "size_type" ||
             t[k + 1].text == "length" || t[k + 1].text == "int" ||
             t[k + 1].text == "std")) {
            return true;
        }
        return false;
    }
    if (t[k].kind != TokKind::Ident) return false;
    const std::string& nama = t[k].text;
    // nama yang lazim dipakai untuk panjang
    if (nama == "len" || nama == "n" || nama == "size" || nama == "sz" ||
        nama == "count" || nama == "length" || nama == "jumlah" || nama == "ukuran" ||
        nama == "panjang" || nama == "l" || nama == "nbytes" || nama == "banyak") {
        return true;
    }
    // fungsi/METHOD yang memang menerima (data, panjang)
    const std::string fn = fungsi_pemanggil(t, i);
    return fn == "append" || fn == "push_back" || fn == "emplace_back" ||
           fn == "insert" || fn == "write" || fn == "send" || fn == "add" ||
           fn == "assign" || fn == "copy" || fn == "set";
}

// ── 9) referensi/penunjuk ke elemen wadah yang digeser operasi wadah ──────
// int& r = v[0]; v.push_back(x); pakai(r);  → r bisa menggantung.
Temuan periksa_wadah_geser(const std::vector<Token>& t) {
    Temuan masalah;
    struct Ikatan {
        std::string ref;
        std::string wadah;
        std::size_t idx;
    };
    std::vector<Ikatan> ikatan;
    for (std::size_t i = 1; i + 4 < t.size(); ++i) {
        if (!(is_punct(t[i], "&") || is_punct(t[i], "*"))) continue;  // T& r / T* p
        if (t[i + 1].kind != TokKind::Ident) continue;                 // nama referensi/pointer
        if (!is_punct(t[i + 2], "=")) continue;
        std::size_t w = i + 3;                                        // nama wadah
        if (w < t.size() && is_punct(t[w], "&")) ++w;                 // bentuk &wadah[...]
        if (w + 1 >= t.size() || t[w].kind != TokKind::Ident) continue;
        if (!(is_punct(t[w + 1], "[") || is_punct(t[w + 1], "."))) continue;  // elemen/anggota
        ikatan.push_back({t[i + 1].text, t[w].text, w});
    }
    if (ikatan.empty()) return masalah;

    for (const Ikatan& ik : ikatan) {
        // Semua pencarian dibatasi pada BADAN FUNGSI yang memuat ikatan itu.
        // Tanpa batas ini, satu ikatan bisa dituduhkan oleh setiap push_back
        // di berkas (hingga 76 laporan untuk satu baris) dan nama wadah yang
        // sama di fungsi lain ikut menuduh.
        const std::size_t fb = badan_fungsi(t, ik.idx);
        const std::size_t mulai = (fb != 0) ? fb : 0;
        const std::size_t akhir = (fb != 0) ? badan_tertutup(t, fb) : t.size();

        for (std::size_t i = (ik.idx > mulai ? ik.idx : mulai); i + 2 < akhir; ++i) {
            if (t[i].kind != TokKind::Ident || t[i].text != ik.wadah) continue;
            if (!(is_punct(t[i + 1], ".") || is_punct(t[i + 1], "->"))) continue;
            if (t[i + 2].kind != TokKind::Ident) continue;
            const std::string& metode = t[i + 2].text;
            const bool penggeser = metode == "push_back" || metode == "emplace_back" ||
                                   metode == "emplace" || metode == "insert" ||
                                   metode == "erase" || metode == "resize" ||
                                   metode == "clear" || metode == "assign" ||
                                   metode == "pop_back";
            if (!penggeser) continue;
            // satu laporan per pemakaian referensi; pelompat ke push_back
            // PERTAMA yang menggeser setelah ikatan dibuat.
            for (std::size_t k = i + 3; k < akhir; ++k) {
                if (t[k].kind != TokKind::Ident || t[k].text != ik.ref) continue;
                if (tampak_seperti_deklarasi(t, k)) break;  // variabel BARU bernama sama → selesai
                if (k >= 1 && (is_punct(t[k - 1], ".") || is_punct(t[k - 1], "->"))) {
                    continue;  // b.first — anggota, bukan variabel 'first'
                }
                // Jika referensi ditugaskan ulang, ia tidak lagi merujuk ke elemen wadah
                if (k + 1 < t.size() && is_punct(t[k + 1], "=")) {
                    continue;
                }
                // Hanya laporkan jika referensi BENAR-BENAR dipakai setelah penggeser
                bool benar_digunakan = false;
                if (k + 1 < t.size() && is_punct(t[k + 1], "[")) {
                    benar_digunakan = true;  // ref[index]
                } else if (k + 1 < t.size() && is_punct(t[k + 1], "->")) {
                    benar_digunakan = true;  // ref->member
                } else if (k + 1 < t.size() && is_punct(t[k + 1], "*")) {
                    benar_digunakan = true;  // *ref
                } else if (k > 0 && is_punct(t[k - 1], "*")) {
                    benar_digunakan = true;  // *ref (pointer dengan * di depan)
                } else if (k > 0 && is_punct(t[k - 1], "&")) {
                    benar_digunakan = true;  // &ref (ambil alamat referensi)
                } else if (k > 0 && t[k - 1].kind == TokKind::Ident && t[k - 1].text == "return") {
                    benar_digunakan = true;  // return ref (mengembalikan referensi)
                } else if (k > 0 && t[k - 1].text == "return") {
                    benar_digunakan = true;  // return ref (jika return bukan token Ident)
                } else if (k + 1 < t.size() &&
                           (is_punct(t[k + 1], ";") || is_punct(t[k + 1], ",") ||
                            is_punct(t[k + 1], ")"))) {
                    benar_digunakan = true;  // int z = r;  pakai(r);  (baca nilai / argumen)
                }
                if (!benar_digunakan) continue;
                masalah.push_back({t[k].line, t[k].col,
                                   "referensi '" + ik.ref + "' ke elemen '" + ik.wadah +
                                       "' bisa menggantung setelah '" + metode + "()' di baris " +
                                       std::to_string(t[i].line)});
                break;  // satu pemakaian → satu laporan
            }
            break;  // satu penggeser → satu laporan
        }
    }
    return masalah;
}

// ── 10a) iterator invalidation ──
// auto it = v.begin(); v.push_back(x); *it;  → iterator tidak valid (dangling)
// int* p = &v[0];  v.push_back(x);  p[0];    → pointer ke elemen tidak valid
Temuan periksa_iterator_invalid(const std::vector<Token>& t) {
    Temuan masalah;
    struct IterInfo {
        std::string iter;     // nama iterator/pointer
        std::string wadah;    // nama wadah
        std::size_t idx;      // posisi pembuatan iterator
    };
    std::vector<IterInfo> iters;

    for (std::size_t i = 0; i + 7 < t.size(); ++i) {
        // Pola 1: auto it = v.begin() / end() / cbegin() / cend() / rbegin() / rend()
        if (t[i].kind == TokKind::Ident && t[i].text == "auto" &&
            t[i + 1].kind == TokKind::Ident &&
            is_punct(t[i + 2], "=") &&
            t[i + 3].kind == TokKind::Ident &&
            is_punct(t[i + 4], ".")) {
            const std::string wadah = t[i + 3].text;
            const std::string metode =
                (i + 5 < t.size() && t[i + 5].kind == TokKind::Ident) ? t[i + 5].text : "";
            const bool is_begin_end =
                metode == "begin" || metode == "end" || metode == "cbegin" ||
                metode == "cend" || metode == "rbegin" || metode == "rend" ||
                metode == "crbegin" || metode == "crend";
            if (is_begin_end && i + 6 < t.size() && is_punct(t[i + 6], "(") &&
                i + 7 < t.size() && is_punct(t[i + 7], ")")) {
                iters.push_back({t[i + 1].text, wadah, i + 1});
                continue;
            }
        }

        // Pola 2: T* p = &wadah[index]  atau  T& r = wadah[index]
        if ((is_punct(t[i], "&") || is_punct(t[i], "*")) &&
            t[i + 1].kind == TokKind::Ident &&
            i + 2 < t.size() && is_punct(t[i + 2], "[")) {
            const std::string wadah = t[i + 1].text;
            // cari variabel target di sisi kiri '='
            for (std::size_t k = i; k-- > 0;) {
                if (is_punct(t[k], "=")) {
                    for (std::size_t m = k; m-- > 0;) {
                        if (t[m].kind == TokKind::Ident) {
                            iters.push_back({t[m].text, wadah, i});
                            break;
                        }
                        if (is_punct(t[m], ";") || is_punct(t[m], "{")) break;
                    }
                    break;
                }
                if (is_punct(t[k], ";")) break;
            }
        }
    }

    for (const IterInfo& it : iters) {
        const std::size_t fb = badan_fungsi(t, it.idx);
        const std::size_t akhir = (fb != 0) ? badan_tertutup(t, fb) : t.size();

        // Cari modifikasi wadah PERTAMA setelah iterator dibuat
        std::size_t mod_line = 0;
        for (std::size_t i = it.idx + 1; i < akhir; ++i) {
            if (t[i].kind != TokKind::Ident || t[i].text != it.wadah) continue;
            if (!(is_punct(t[i + 1], ".") || is_punct(t[i + 1], "->"))) continue;
            if (t[i + 2].kind != TokKind::Ident) continue;
            const std::string& m = t[i + 2].text;
            const bool penggeser =
                m == "push_back" || m == "emplace_back" || m == "emplace" ||
                m == "insert" || m == "erase" || m == "resize" ||
                m == "clear" || m == "assign" || m == "pop_back";
            if (!penggeser) continue;
            mod_line = t[i].line;
            break;
        }
        if (mod_line == 0) continue;  // tidak ada modifikasi → aman

        // Jika iterator ditugaskan ulang (it = v.begin()/end()…) di antara
        // modifikasi dan penggunaan, iterator sah lagi → tidak ada pelanggaran.
        for (std::size_t i = it.idx + 1; i < akhir; ++i) {
            if (t[i].kind != TokKind::Ident || t[i].text != it.iter) continue;
            if (i + 1 >= t.size() || !is_punct(t[i + 1], "=")) continue;
            // cari wadah.begin()/end()/cbegin()/cend()/rbegin()/rend() setelah '='
            std::size_t j = i + 2;
            while (j < t.size() && (t[j].kind == TokKind::Punct && t[j].text == " ")) ++j;
            if (j + 2 >= t.size()) continue;
            if (t[j].kind != TokKind::Ident || t[j].text != it.wadah) continue;
            if (!is_punct(t[j + 1], ".")) continue;
            if (j + 2 >= t.size() || t[j + 2].kind != TokKind::Ident) continue;
            const std::string& m2 = t[j + 2].text;
            const bool is_begin_end =
                m2 == "begin" || m2 == "end" || m2 == "cbegin" || m2 == "cend" ||
                m2 == "rbegin" || m2 == "rend" || m2 == "crbegin" || m2 == "crend";
            if (is_begin_end && j + 3 < t.size() && is_punct(t[j + 3], "(") &&
                j + 4 < t.size() && is_punct(t[j + 4], ")")) {
                mod_line = 0;  // iterator diperbarui → aman
                break;
            }
        }
        if (mod_line == 0) continue;  // tidak ada modifikasi efektif → aman

        // Cari penggunaan iterator SETELAH modifikasi
        for (std::size_t i = it.idx + 1; i < akhir; ++i) {
            if (t[i].kind != TokKind::Ident || t[i].text != it.iter) continue;
            if (tampak_seperti_deklarasi(t, i)) break;
            if (t[i].line <= mod_line) continue;  // sebelum modifikasi → aman

            bool digunakan = false;
            if (i >= 1 && is_punct(t[i - 1], "*")) digunakan = true;   // *it
            if (i + 1 < t.size() && is_punct(t[i + 1], "->")) digunakan = true;  // it->m
            if (i + 1 < t.size() && is_punct(t[i + 1], "[")) digunakan = true;   // it[i]
            if (i >= 1 && is_punct(t[i - 1], "&")) digunakan = true;     // &it

            if (digunakan) {
                masalah.push_back({t[i].line, t[i].col,
                    "iterator '" + it.iter + "' ke wadah '" + it.wadah +
                        "' digunakan setelah wadah dimodifikasi di baris " +
                        std::to_string(mod_line) +
                        " — iterator/pointer mungkin tidak valid (dangling)"});
                break;
            }
        }
    }
    return masalah;
}

// ── 10) objek dipakai setelah dipindah (std::move) ───────────────────────
Temuan periksa_setelah_pindah(const std::vector<Token>& t) {
    Temuan masalah;
    for (std::size_t i = 2; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || t[i].text != "move") continue;
        if (!(t[i - 1].kind == TokKind::Punct && t[i - 1].text == "::" &&
              t[i - 2].kind == TokKind::Ident && t[i - 2].text == "std")) {
            continue;  // hanya std::move yang dimaksud
        }
        if (!is_punct(t[i + 1], "(")) continue;
        if (t[i + 2].kind != TokKind::Ident) continue;
        // std::move(r.nama) memindahkan ANGGOTA 'nama', bukan seluruh objek 'r';
        // std::move(r) memindahkan seluruh objek. Keduanya dilacak terpisah.
        const std::string objek = t[i + 2].text;
        const std::string anggota =
            (i + 4 < t.size() && (is_punct(t[i + 3], ".") || is_punct(t[i + 3], "->")) &&
             t[i + 4].kind == TokKind::Ident)
                ? t[i + 4].text
                : "";
        // cari pemakaian berikutnya HANYA di badan fungsi yang sama — nama sama
        // di fungsi lain bukan pelanggaran.
        const std::size_t fb = badan_fungsi(t, i);
        const std::size_t akhir = (fb != 0) ? badan_tertutup(t, fb) : t.size();
        for (std::size_t k = i + 3; k < akhir; ++k) {
            if (t[k].kind != TokKind::Ident || t[k].text != objek) continue;
            if (tampak_seperti_deklarasi(t, k)) break;  // variabel BARU bernama sama → selesai
            if (k >= 1 && (is_punct(t[k - 1], ".") || is_punct(t[k - 1], "->"))) continue;  // anggota
            // penugasan ulang menghidupkan objek → aman sejak titik itu
            if (k + 1 < t.size() && is_punct(t[k + 1], "=") && k > 0 &&
                !is_punct(t[k - 1], "*") && !is_punct(t[k - 1], "&")) {
                break;
            }
            if (anggota.empty()) {
                masalah.push_back({t[k].line, t[k].col,
                                   "objek '" + objek +
                                       "' dipakai setelah dipindah (std::move) — isinya tidak dapat diandalkan"});
                break;
            }
            // untuk anggota: hanya tuduh bila anggota yang SAMA dipakai lagi;
            // anggota lain (r.uri setelah r.name dipindah) masih utuh.
            if (k + 2 < t.size() && (is_punct(t[k + 1], ".") || is_punct(t[k + 1], "->")) &&
                t[k + 2].kind == TokKind::Ident && t[k + 2].text == anggota) {
                masalah.push_back({t[k].line, t[k].col,
                                   "anggota '" + objek + "." + anggota +
                                       "' dipakai setelah dipindah (std::move) — isinya tidak dapat diandalkan"});
                break;
            }
        }
    }
    return masalah;
}

// ── 8) ukuran salinan melewati ukuran tujuan ─────────────────────────────
// memcpy(dst, src, 1000) ke dst yang ukurannya 64 → limpah pasti.
Temuan periksa_ukuran_salin(const std::vector<Token>& t) {
    Temuan masalah;

    struct Sasaran {
        std::string name;
        std::size_t size;
    };
    std::vector<Sasaran> sasaran;
    for (const ArrayDecl& d : kumpulkan_array_c(t)) {
        if (d.size > 0) sasaran.push_back({d.name, d.size});
    }
    for (const WadahDecl& d : kumpulkan_wadah(t)) {
        if (d.size > 0) sasaran.push_back({d.name, d.size});
    }
    if (sasaran.empty()) return masalah;

    for (std::size_t i = 0; i + 3 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        if (!(t[i].text == "memcpy" || t[i].text == "memmove" || t[i].text == "strncpy" ||
              t[i].text == "snprintf")) {
            continue;
        }
        if (!is_punct(t[i + 1], "(")) continue;

        // tujuan: Ident atau &Ident
        std::size_t dst = i + 2;
        if (dst < t.size() && is_punct(t[dst], "&")) ++dst;
        if (dst >= t.size() || t[dst].kind != TokKind::Ident) continue;

        std::size_t ukuran_tujuan = 0;
        for (const Sasaran& s : sasaran) {
            if (s.name == t[dst].text) ukuran_tujuan = s.size;
        }
        if (ukuran_tujuan == 0) continue;
        // ukuran tujuan bisa berubah lebih dulu → jangan menuduh dari ukuran lama
        const std::size_t batas = baris_pengubah_ukuran(t, t[dst].text);
        if (batas != 0 && t[i].line >= batas) continue;

        // posisi angka ukuran: snprintf(buf, N, ...) = argumen ke-2;
        // memcpy/memmove/strncpy(dst, src, N) = argumen ke-3.
        const std::size_t geser = (t[i].text == "snprintf") ? 2 : 3;
        std::size_t arg = i + 2 + 1;  // melewati '(' dan nama tujuan
        std::size_t hitung = 1;
        int kedalaman = 0;
        while (arg < t.size()) {
            if (is_punct(t[arg], "(")) ++kedalaman;
            else if (is_punct(t[arg], ")")) {
                if (kedalaman == 0) break;
                --kedalaman;
            } else if (is_punct(t[arg], ",") && kedalaman == 0) {
                ++hitung;
            } else if (hitung == geser && t[arg].kind == TokKind::Number) {
                const std::size_t n = angka_dari(t[arg].text);
                if (n > ukuran_tujuan) {
                    masalah.push_back({t[arg].line, t[arg].col,
                                       "menyalin " + t[arg].text + " ke '" + t[dst].text +
                                           "' yang ukurannya hanya " + std::to_string(ukuran_tujuan)});
                }
                break;
            }
            ++arg;
        }
    }
    return masalah;
}

// ══════════════════════════════════════════════════════════════════════════
// Detektor Fase 7: keamanan memori statis (tanpa ASan)
// ══════════════════════════════════════════════════════════════════════════

// alokasi satu variabel: T* p = new T;  atau  void* p = malloc(n);
struct AlokasiTitik {
    std::string variabel;
    std::size_t baris = 0;
    std::size_t col = 0;
    std::string jenis;   // "new", "new[]", "malloc", "calloc", "realloc", "stack-addr"
    std::size_t ukuran = 0;
};

// deteksi deklarasi alokasi: T* p = new T;  int* p = malloc(n);
// Hanya tangkap pola yang benar-benar alokasi heap: [tipe] * nama = new/malloc(...)
// Bukan operator delete atau referensi.
// Lewati "static T* nama = new T();" (singleton masa-hidup-proses, aman).
std::vector<AlokasiTitik> kumpulkan_alokasi(const std::vector<Token>& t) {
    std::vector<AlokasiTitik> out;
    for (std::size_t i = 0; i + 4 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;           // tipe (int, void, char, dll.)
        if (!is_punct(t[i + 1], "*")) continue;              // pointer
        if (t[i + 2].kind != TokKind::Ident) continue;       // nama variabel
        if (!is_punct(t[i + 3], "=")) continue;              // assignment

        // Lewati "static T* nama = new T();" (singleton, aman)
        if (i > 0 && t[i - 1].kind == TokKind::Ident && t[i - 1].text == "static") continue;

        // cari kata kunci alokasi di sisi kanan '=' (lewati cast seperti (int*))
        std::size_t j = i + 4;
        while (j < t.size() && (is_punct(t[j], " ") || is_punct(t[j], "("))) ++j;
        // Lewati tipe dalam cast: ( int * )
        if (j + 2 < t.size() && t[j].kind == TokKind::Ident && is_punct(t[j + 1], "*") && is_punct(t[j + 2], ")")) {
            j += 3;
            while (j < t.size() && is_punct(t[j], " ")) ++j;
        }
        if (j >= t.size()) continue;

        std::string jenis;
        if (t[j].kind == TokKind::Ident && t[j].text == "new") {
            jenis = "new";
            if (j + 1 < t.size() && is_punct(t[j + 1], "[")) jenis = "new[]";
        } else if (t[j].kind == TokKind::Ident &&
                   (t[j].text == "malloc" || t[j].text == "calloc" ||
                    t[j].text == "realloc")) {
            jenis = t[j].text;
        } else {
            continue;  // bukan alokasi heap
        }

        out.push_back({t[i + 2].text, t[i + 2].line, t[i + 2].col, jenis, 0});
    }
    return out;
}

// deteksi pembebasan: delete p;  free(p);  delete[] p;
// Hanya tangkap delete/free pada variabel pointer, bukan operator delete
// atau destructor = delete.
struct BebasTitik {
    std::size_t baris = 0;
    std::size_t col = 0;
    std::size_t index = 0;   // posisi token di vektor, untuk scan antar-freed
    std::string variabel;
};
std::vector<BebasTitik> kumpulkan_bebaskan(const std::vector<Token>& t) {
    std::vector<BebasTitik> out;
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        if (t[i].text != "delete" && t[i].text != "free") continue;

        // Lewati "operator delete" (overload bawaan C++, bukan pengosongan memori manual)
        if (i > 0 && t[i - 1].kind == TokKind::Ident && t[i - 1].text == "operator") continue;

        // Lewati "= delete" (fungsi anggota terhapus, bukan ekspresi delete)
        if (i > 0 && is_punct(t[i - 1], "=")) continue;

        // Ambil argumen variable yang dibebaskan:
        //   delete p;        -> t[i+1] adalah Ident (p)
        //   delete (p);      -> t[i+1] adalah "("
        //   delete[] p;      -> t[i+1] adalah "[", t[i+2] adalah "]"
        std::size_t arg = i + 1;
        if (is_punct(t[arg], "(")) {
            // delete (p)
            ++arg;
        } else if (is_punct(t[arg], "[")) {
            // delete[] p — lewati "[]"
            if (arg + 1 < t.size() && is_punct(t[arg + 1], "]")) arg += 2;
            else continue;  // tidak valid: "[" tanpa "]"
        }
        while (arg < t.size() && (t[arg].kind == TokKind::Punct && t[arg].text == " ")) ++arg;
        if (arg >= t.size() || t[arg].kind != TokKind::Ident) continue;
        if (t[arg].line != t[i].line) continue;
        out.push_back({t[arg].line, t[arg].col, i, t[arg].text});
    }
    return out;
}

// deteksi dereferensi: *p, p->x, p[i]
// mengembalikan (baris, kolom, nama_variabel)
struct DerefTitik {
    std::size_t baris = 0;
    std::size_t col = 0;
    std::string variabel;
};
std::vector<DerefTitik> kumpulkan_dereferensi(const std::vector<Token>& t) {
    std::vector<DerefTitik> out;
    for (std::size_t i = 0; i + 1 < t.size(); ++i) {
        if (is_punct(t[i], "*") && i + 1 < t.size() && t[i + 1].kind == TokKind::Ident) {
            out.push_back({t[i + 1].line, t[i + 1].col, t[i + 1].text});
            continue;
        }
        if (t[i].kind == TokKind::Ident && i + 1 < t.size() && is_punct(t[i + 1], "->")) {
            out.push_back({t[i].line, t[i].col, t[i].text});
            continue;
        }
        if (t[i].kind == TokKind::Ident && i + 1 < t.size() && is_punct(t[i + 1], "[")) {
            out.push_back({t[i].line, t[i].col, t[i].text});
            continue;
        }
    }
    return out;
}

// deteksi return &variabel_lokal atau simpan ke heap: return &x;  heap_ptr = &x;
// Hanya tangkap pola yang jelas, bukan setiap & dalam ekspresi seperti c.bans.back().

// Cek apakah variabel `name` dideklarasikan sebagai `static` di mana saja sebelum pos.
bool is_static_var(const std::vector<Token>& t, std::size_t pos, const std::string& name) {
    for (std::size_t i = pos; i-- > 0;) {
        if (t[i].kind != TokKind::Ident || t[i].text != "static") continue;
        // static diikuti oleh [tipe] [*] name — verifikasi tidak ada ; atau } di antaranya
        bool found_name = false;
        for (std::size_t j = i + 1; j < pos; ++j) {
            if (is_punct(t[j], ";") || is_punct(t[j], "}")) break;  // lewat scope
            if (t[j].kind == TokKind::Ident && t[j].text == name) { found_name = true; break; }
        }
        if (found_name) return true;
    }
    return false;
}
struct EscapeTitik {
    std::size_t baris = 0;
    std::size_t col = 0;
    std::string variabel;
};
// Cek apakah nama variabel adalah parameter fungsi dalam return &x;
// jika iya, aman (mengembalikan alamat parameter yang milik pemanggil).
bool is_param_name(const std::vector<Token>& t, std::size_t ret_idx, const std::string& name) {
    for (std::size_t i = ret_idx; i-- > 0;) {
        if (is_punct(t[i], "(")) {
            // Cari nama dalam parameter list antara ( dan )
            for (std::size_t j = i + 1; j < ret_idx; ++j) {
                if (t[j].kind == TokKind::Ident && t[j].text == name) return true;
                if (is_punct(t[j], ")")) break;
            }
            // Jika tidak ditemukan di parameter list ini, lanjutkan scanning
            // mundur untuk mencari ( yang lebih awal (kasus nested parens)
        }
    }
    return false;
}

std::vector<EscapeTitik> kumpulkan_stack_escape(const std::vector<Token>& t) {
    std::vector<EscapeTitik> out;
    for (std::size_t i = 0; i + 3 < t.size(); ++i) {
        // return &variabel;
        if (t[i].kind == TokKind::Ident && t[i].text == "return" &&
            i + 2 < t.size() && is_punct(t[i + 1], "&") &&
            t[i + 2].kind == TokKind::Ident &&
            i + 3 < t.size() && is_punct(t[i + 3], ";")) {
            if (is_param_name(t, i, t[i + 2].text)) continue;
            if (is_static_var(t, i + 2, t[i + 2].text)) continue;
            out.push_back({t[i + 2].line, t[i + 2].col, t[i + 2].text});
            continue;
        }
        // variabel = &variabel_lokal;
        if (t[i].kind == TokKind::Ident && i + 2 < t.size() && is_punct(t[i + 1], "=") &&
            i + 3 < t.size() && is_punct(t[i + 2], "&") &&
            t[i + 3].kind == TokKind::Ident &&
            i + 4 < t.size() && is_punct(t[i + 4], ";")) {
            if (is_param_name(t, i, t[i + 3].text)) continue;
            if (is_static_var(t, i + 3, t[i + 3].text)) continue;
            // Pastikan setelah variabel target ada ; , ) atau } (bukan . atau :: atau ()
            if (i + 5 < t.size() &&
                (is_punct(t[i + 5], ".") || is_punct(t[i + 5], ":") ||
                 is_punct(t[i + 5], "("))) {
                continue;
            }
            out.push_back({t[i + 3].line, t[i + 3].col, t[i + 3].text});
        }
    }
    return out;
}

// ── detektor: use-after-free ──────────────────────────────────────────────
// pakai pointer setelah delete/free
Temuan periksa_use_after_free(const std::vector<Token>& t) {
    Temuan masalah;
    auto alokasi = kumpulkan_alokasi(t);
    auto bebas = kumpulkan_bebaskan(t);
    auto deref = kumpulkan_dereferensi(t);

    for (const auto& d : deref) {
        const std::string& v = d.variabel;
        for (const auto& a : alokasi) {
            if (a.variabel != v) continue;
            for (const auto& f : bebas) {
                if (f.variabel != v) continue;
                if (f.baris < d.baris && a.baris < f.baris) {
                    masalah.push_back(Bahaya{d.baris, d.col,
                                       "variabel '" + v + "' dialokasi di baris " +
                                       std::to_string(a.baris) +
                                       ", dibebaskan di baris " +
                                       std::to_string(f.baris) +
                                       ", tetapi dipakai lagi di baris " +
                                       std::to_string(d.baris)});
                    break;
                }
            }
        }
    }
    return masalah;
}

// ── detektor: double-free ─────────────────────────────────────────────────
// delete p; delete p;
// Lewati jika di antaranya ada `p = nullptr` (idiom penjaga yang aman).
bool ada_null_antara(const std::vector<Token>& t, std::size_t dari, std::size_t sampai,
                     const std::string& var) {
    for (std::size_t k = dari + 1; k < sampai; ++k) {
        if (t[k].kind != TokKind::Ident || t[k].text != var) continue;
        if (k + 1 < t.size() && is_punct(t[k + 1], "=")) {
            // cari nullptr / NULL / 0 setelah '='
            std::size_t m = k + 2;
            while (m < t.size() && (t[m].kind == TokKind::Punct && t[m].text == " ")) ++m;
            if (m < t.size() && t[m].kind == TokKind::Ident &&
                (t[m].text == "nullptr" || t[m].text == "NULL" || t[m].text == "0")) {
                return true;
            }
        }
    }
    return false;
}

Temuan periksa_double_free(const std::vector<Token>& t) {
    Temuan masalah;
    auto bebas = kumpulkan_bebaskan(t);
    for (std::size_t i = 0; i < bebas.size(); ++i) {
        for (std::size_t j = i + 1; j < bebas.size(); ++j) {
            if (bebas[i].variabel != bebas[j].variabel) continue;
            // Idiom penjaga: p = nullptr di antaranya → tidak double-free nyata
            if (ada_null_antara(t, bebas[i].index, bebas[j].index, bebas[i].variabel)) continue;
            masalah.push_back(Bahaya{bebas[j].baris, bebas[j].col,
                               "memori variabel '" + bebas[j].variabel +
                                   "' dibebaskan di baris " +
                                   std::to_string(bebas[i].baris) +
                                   " dan lagi di baris " +
                                   std::to_string(bebas[j].baris)});
            break;
        }
    }
    return masalah;
}

// ── detektor: stack-address-escape ────────────────────────────────────────
// return &x;  heap_ptr = &x;
Temuan periksa_stack_escape(const std::vector<Token>& t) {
    Temuan masalah;
    auto escape = kumpulkan_stack_escape(t);
    for (const auto& e : escape) {
        masalah.push_back(Bahaya{e.baris, e.col,
                           "alamat variabel lokal '" + e.variabel +
                               "' dikembalikan atau disimpan — variabel lenyap setelah fungsi selesai"});
    }
    return masalah;
}

// ── detektor: buffer-overflow-static ──────────────────────────────────────
// a[10] = 1;  di mana array hanya ukuran 3
Temuan periksa_overflow_statis(const std::vector<Token>& t) {
    Temuan masalah;
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        if (!is_punct(t[i + 1], "[")) continue;
        // Hanya tangkap deklarasi array C murni: T nama[N]
        // JANGAN tangkap: std::vector<T> nama{N}, std::array<T, N>, T nama{N}
        std::size_t nama_idx = i;
        while (nama_idx > 0 && t[nama_idx - 1].kind == TokKind::Ident) --nama_idx;
        if (nama_idx == i || !is_type_keyword(t[nama_idx].text)) continue;
        // Pastikan tipe tidak diikuti oleh < (template seperti std::vector<int>)
        if (nama_idx + 1 < t.size() && is_punct(t[nama_idx + 1], "<")) continue;
        // Pastikan variabel tidak dideklarasikan sebagai std::vector<...>
        bool is_vector = false;
        for (std::size_t k = 0; k + 2 < t.size(); ++k) {
            if (t[k].kind == TokKind::Ident && t[k].text == "std" &&
                k + 1 < t.size() && is_punct(t[k + 1], "::") &&
                k + 2 < t.size() && t[k + 2].kind == TokKind::Ident &&
                t[k + 2].text == "vector") {
                std::size_t m = k + 3;
                while (m < t.size() && t[m].kind != TokKind::Ident) ++m;
                if (m < t.size() && t[m].kind == TokKind::Ident && t[m].text == t[i].text) {
                    is_vector = true;
                    break;
                }
            }
        }
        if (is_vector) continue;
        std::string nama_var = t[i].text;
        std::size_t ukuran = 0;
        if (i + 2 < t.size() && t[i + 1].kind == TokKind::Punct && t[i + 1].text == "[" &&
            i + 3 < t.size() && t[i + 2].kind == TokKind::Number &&
            i + 4 < t.size() && is_punct(t[i + 3], "]")) {
            ukuran = angka_dari(t[i + 2].text);
        }
        if (ukuran == 0) continue;

        for (std::size_t j = i + 1; j < t.size(); ++j) {
            if (t[j].kind != TokKind::Ident || t[j].text != nama_var) continue;
            if (j + 1 < t.size() && is_punct(t[j + 1], "[") &&
                j + 2 < t.size() && t[j + 2].kind == TokKind::Number) {
                std::size_t idx = angka_dari(t[j + 2].text);
                if (idx >= ukuran) {
                    masalah.push_back(Bahaya{t[j].line, t[j].col,
                                       "indeks " + t[j + 2].text + " melewati ukuran array '" +
                                           nama_var + "' (" + std::to_string(ukuran) + ")"});
                }
            }
        }
    }
    return masalah;
}

// ── detektor: invalid-free ────────────────────────────────────────────────
// free(&x);  delete &x;
Temuan periksa_invalid_free(const std::vector<Token>& t) {
    Temuan masalah;
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident) continue;
        if (t[i].text != "free" && t[i].text != "delete") continue;
        if (!is_punct(t[i + 1], "(")) continue;
        std::size_t arg = i + 2;
        if (arg < t.size() && is_punct(t[arg], "&")) ++arg;  // lewati & jika ada
        if (arg >= t.size() || t[arg].kind != TokKind::Ident) continue;
        if (arg + 1 < t.size() && is_punct(t[arg + 1], ")") && arg > 0 &&
            is_punct(t[arg - 1], "&")) {
            masalah.push_back(Bahaya{t[arg].line, t[arg].col,
                               "free/delete alamat variabel lokal '" + t[arg].text +
                                   "' — hanya free/delete hasil malloc/new"});
        }
    }
    return masalah;
}

// ── detektor: memory-leak-func ────────────────────────────────────────────
// new/malloc dalam fungsi tanpa delete/free yang sesuai

// Deteksi transfer kepemilikan pointer ke pthread_create (argumen ke-4)
// pthread_create(&thread, attr, start_routine, arg)
// Jika arg adalah pointer yang dialokasi di fungsi ini, kepemilikan ditransfer
// ke thread worker yang bertanggung jawab memfree-nya.
std::unordered_set<std::string> kumpulkan_transfer_pthread(const std::vector<Token>& t) {
    std::unordered_set<std::string> transfer;
    for (std::size_t i = 0; i + 5 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || t[i].text != "pthread_create") continue;
        if (!is_punct(t[i + 1], "(")) continue;

        // Parse argumen pthread_create: (thread, attr, start_routine, arg)
        std::size_t arg = i + 2;
        int kedalaman = 0;
        int arg_num = 0;
        while (arg < t.size()) {
            if (is_punct(t[arg], "(")) ++kedalaman;
            else if (is_punct(t[arg], ")")) {
                if (kedalaman == 0) break;
                --kedalaman;
            } else if (is_punct(t[arg], ",") && kedalaman == 0) {
                ++arg_num;
            } else if (arg_num == 3 && kedalaman == 0 && t[arg].kind == TokKind::Ident) {
                // Argumen ke-4 (indeks 3) adalah pointer yang ditransfer
                transfer.insert(t[arg].text);
                break;
            }
            ++arg;
        }
    }
    return transfer;
}

// Deteksi variabel yang dikembalikan oleh fungsi (factory/allocator):
// pola `return <var>;` di mana <var> dialokasi di fungsi yang sama.
// Kepemilikan pindah ke pemanggil → bukan memory leak.
std::unordered_set<std::string> kumpulkan_factory_return(const std::vector<Token>& t) {
    std::unordered_set<std::string> returned;
    for (std::size_t i = 0; i + 3 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || t[i].text != "return") continue;
        // `return;` (tanpa nilai) → lewati
        if (i + 1 < t.size() && is_punct(t[i + 1], ";")) continue;
        // `return <var>;` — var di t[i+1]
        if (i + 1 >= t.size() || t[i + 1].kind != TokKind::Ident) continue;
        if (i + 2 >= t.size() || !is_punct(t[i + 2], ";")) continue;
        returned.insert(t[i + 1].text);
    }
    return returned;
}

Temuan periksa_memori_bocor(const std::vector<Token>& t) {
    Temuan masalah;
    auto alokasi = kumpulkan_alokasi(t);
    auto bebas = kumpulkan_bebaskan(t);
    auto transfer_pthread = kumpulkan_transfer_pthread(t);
    auto factory_return = kumpulkan_factory_return(t);
    // fprintf(stderr, "DEBUG factory_return: ");
    // for (const auto& s : factory_return) fprintf(stderr, "%s ", s.c_str());
    // fprintf(stderr, "\n");

    for (const auto& a : alokasi) {
        bool dibebaskan = false;
        for (const auto& f : bebas) {
            if (f.variabel == a.variabel) { dibebaskan = true; break; }
        }
        // Jika pointer ditransfer ke pthread, anggap dibebaskan oleh thread worker
        if (!dibebaskan && transfer_pthread.count(a.variabel) > 0) {
            dibebaskan = true;
        }
        // Jika pointer dikembalikan (factory), kepemilikan pindah ke pemanggil
        if (!dibebaskan && factory_return.count(a.variabel) > 0) {
            dibebaskan = true;
        }
        if (!dibebaskan) {
            masalah.push_back(Bahaya{a.baris, a.col,
                               "memori variabel '" + a.variabel +
                                   "' dialokasi (" + a.jenis + ") tetapi tidak pernah dibebaskan"});
        }
    }
    return masalah;
}

// ── detektor: reinterpret-cast ────────────────────────────────────────────
// Tangkap reinterpret_cast berbahaya, TAPI lewati:
//   - reinterpret_cast<char*>(ptr) / reinterpret_cast<const char*>(ptr)   (inspect bytes)
//   - reinterpret_cast<T*>(char_ptr) / reinterpret_cast<const T*>(char_ptr)  (byte access)
//   - reinterpret_cast<uint8_t*>(char_ptr) / sebaliknya  (byte access)
// Ini pola yang AMAN dan umum untuk akses byte-wise.
bool is_tipe_karakter(const std::string& nama) {
    return nama == "char" || nama == "signed char" || nama == "unsigned char" ||
           nama == "uint8_t" || nama == "int8_t" || nama == "uint8_t*" ||
           nama == "int8_t*" || nama == "const uint8_t*" || nama == "const int8_t*";
}

bool is_tipe_karakter_dengan_bintang(const std::string& nama) {
    return nama == "char*" || nama == "signed char*" || nama == "unsigned char*" ||
           nama == "const char*" || nama == "const signed char*" ||
           nama == "const unsigned char*" || nama == "uint8_t*" ||
           nama == "int8_t*" || nama == "const uint8_t*" || nama == "const int8_t*";
}

Temuan periksa_reinterpret_cast(const std::vector<Token>& t) {
    Temuan masalah;
    for (std::size_t i = 0; i + 4 < t.size(); ++i) {
        if (t[i].kind != TokKind::Ident || t[i].text != "reinterpret_cast") continue;
        if (!is_punct(t[i + 1], "<")) continue;

        // Cari tipe tujuan di antara < dan >
        std::size_t j = i + 2;
        std::string tipe_tujuan;
        while (j < t.size() && !is_punct(t[j], ">")) {
            if (t[j].kind == TokKind::Ident || t[j].kind == TokKind::Punct) {
                tipe_tujuan += t[j].text;
            }
            ++j;
        }
        if (j >= t.size() || !is_punct(t[j], ">")) continue;  // tidak valid

        // Cari argumen dalam ( )
        std::size_t k = j + 1;
        if (k >= t.size() || !is_punct(t[k], "(")) continue;
        ++k;
        while (k < t.size() && (t[k].kind == TokKind::Punct && t[k].text == " ")) ++k;

        std::string arg_tipe;
        int kurung = 1;
        while (k < t.size() && kurung > 0) {
            if (is_punct(t[k], "(")) ++kurung;
            else if (is_punct(t[k], ")")) --kurung;
            if (kurung > 0) {
                if (t[k].kind == TokKind::Ident || is_punct(t[k], "*") ||
                    is_punct(t[k], "&")) {
                    arg_tipe += t[k].text;
                }
            }
            ++k;
        }

        // Lewati cast dari/ke tipe karakter (aman untuk byte access)
        if (is_tipe_karakter(tipe_tujuan) || is_tipe_karakter(arg_tipe)) continue;
        if (is_tipe_karakter_dengan_bintang(tipe_tujuan) ||
            is_tipe_karakter_dengan_bintang(arg_tipe)) continue;

        masalah.push_back(Bahaya{t[i].line, t[i].col,
                           "reinterpret_cast dari '" + arg_tipe +
                               "' ke '" + tipe_tujuan +
                               "' — pemaksaan tipe berisiko, gunakan zona unsafe jika memang sengaja"});
    }
    return masalah;
}

}  // namespace

bool line_in_zone(std::size_t line, const std::vector<Zone>& zones) {
    for (const Zone& z : zones) {
        if (line >= z.start_line && line <= z.end_line) return true;
    }
    return false;
}

// Dibangun SEKALI dari semua berkas projek, lalu dipakai tiap pemindaian.
ProjectIndex bangun_indeks(const BerkasSumber& berkas) {
    ProjectIndex indeks;
    for (const auto& b : berkas) {
        const std::vector<Token> toks = lex(b.second);
        indeks_satu_berkas(b.first, toks, indeks);
    }
    return indeks;
}

FileScan scan_file(const std::string& path, const std::string& source, const Config& cfg,
                   const ProjectIndex* indeks) {
    FileScan scan;
    scan.file = path;

    const std::vector<Token> toks = lex(source);
    const std::vector<std::string> lines = split_lines(source);
    scan.total_lines = lines.size();

    // ── 1) zona unsafe ─────────────────────────────────────────────────────
    std::vector<std::pair<std::size_t, std::string>> open;  // (baris mulai, alasan)
    const Seq attr = zone_attribute_pattern();

    for (std::size_t i = 0; i < toks.size(); ++i) {
        const Token& t = toks[i];

        if (t.kind == TokKind::Ident && t.text == kZoneBegin) {
            open.push_back({t.line, reason_after_begin(toks, i)});
            continue;
        }
        if (t.kind == TokKind::Ident && t.text == kZoneEnd) {
            if (open.empty()) continue;
            Zone z;
            z.start_line = open.back().first;
            z.end_line = t.line;
            z.reason = open.back().second;
            z.has_reason = !z.reason.empty();
            open.pop_back();
            scan.zones.push_back(z);
            continue;
        }
        if (match_seq(toks, i, attr)) {
            const std::string reason = unquote(toks[i + 6].text);
            std::size_t j = i + attr.size();
            std::size_t end_line = toks[j - 1].line;
            while (j < toks.size()) {
                const Token& tk = toks[j];
                if (tk.kind == TokKind::Punct && tk.text == "{") {
                    int depth = 1;
                    ++j;
                    while (j < toks.size() && depth > 0) {
                        if (toks[j].kind == TokKind::Punct) {
                            if (toks[j].text == "{") ++depth;
                            else if (toks[j].text == "}") --depth;
                        }
                        if (depth == 0) { end_line = toks[j].line; break; }
                        ++j;
                    }
                    break;
                }
                if (tk.kind == TokKind::Punct && tk.text == ";") { end_line = tk.line; break; }
                ++j;
            }
            Zone z;
            z.start_line = t.line;
            z.end_line = end_line > t.line ? end_line : t.line;
            z.reason = reason;
            z.has_reason = !reason.empty();
            scan.zones.push_back(z);
            i = j;
        }
    }
    // blok BEGIN yang lupa ditutup END → tutup paksa di akhir berkas
    while (!open.empty()) {
        Zone z;
        z.start_line = open.back().first;
        z.end_line = scan.total_lines;
        z.reason = open.back().second;
        z.has_reason = !z.reason.empty();
        scan.zones.push_back(z);
        open.pop_back();
    }

    // hitung baris unsafe tanpa menghitung ganda
    std::vector<char> marked(scan.total_lines + 2, 0);
    for (const Zone& z : scan.zones) {
        for (std::size_t l = z.start_line; l <= z.end_line && l <= scan.total_lines; ++l) {
            marked[l] = 1;
        }
    }
    for (std::size_t l = 1; l <= scan.total_lines; ++l) {
        if (marked[l]) ++scan.unsafe_lines;
    }

    // ── 2) penangguhan ─────────────────────────────────────────────────────
    scan.suppressions = parse_suppressions(toks);
    for (const Suppression& s : scan.suppressions) {
        if (s.expired) ++scan.debt;
    }

    // ── 3) aturan cocok-token (new/delete, fungsi C berbahaya, malloc, union) ──
    const std::vector<char> preprosesor = baris_preprosesor(toks);
    for (std::size_t i = 0; i < toks.size(); ++i) {
        const Token& t = toks[i];
        if (t.kind != TokKind::Ident) continue;
        if (t.line < preprosesor.size() && preprosesor[t.line]) continue;  // baris #directive
        const BanRule* aturan = nullptr;
        for (const BanRule& r : cfg.bans) {
            if (r.pattern_only) continue;  // ditangani detektor di bawah
            bool matched = false;
            for (const std::string& m : r.match) {
                if (t.text == m) matched = true;
            }
            // "operator new/delete" adalah overload bawaan C++ yang sah — bukan
            // manajemen memori manual. Jangan dikaku.
            if (matched && r.id == "raw-new-delete" && i > 0 && toks[i - 1].kind == TokKind::Ident &&
                toks[i - 1].text == "operator") {
                matched = false;
            }
            // "= delete" (fungsi anggota terhapus) BUKAN ekspresi delete
            if (matched && t.text == "delete" && i > 0 && is_punct(toks[i - 1], "=")) {
                matched = false;
            }
            if (matched) { aturan = &r; break; }
        }
        if (!aturan) continue;
        if (aturan->allow_inside_unsafe && line_in_zone(t.line, scan.zones)) continue;

        bool ditangguhkan = false;
        for (const Suppression& s : scan.suppressions) {
            if (s.expired) continue;
            bool id_ok = s.ids.empty();
            for (const std::string& id : s.ids) {
                if (id == aturan->id) id_ok = true;
            }
            if (!id_ok) continue;
            if (s.line == t.line || s.line + 1 == t.line) { ditangguhkan = true; break; }
        }
        if (ditangguhkan) { ++scan.suppressed; continue; }
        if (sudah_tercatat(scan, t.line, aturan->id)) continue;  // satu sebab per baris
        // Dedupe lintas-aturan: jika baris+kolom sama dengan pelanggaran lain,
        // tampilkan hanya satu (mencegah raw-c-array + buffer-overflow-static dobel)
        bool duplikat_kolom = false;
        for (const Violation& v : scan.violations) {
            if (v.line == t.line && v.col == t.col) { duplikat_kolom = true; break; }
        }
        if (duplikat_kolom) continue;

        Violation v;
        v.file = path;
        v.line = t.line;
        v.col = t.col;
        v.rule_id = aturan->id;
        v.severity = aturan->severity;
        v.code_line = (t.line >= 1 && t.line <= lines.size()) ? lines[t.line - 1] : "";
        v.message = aturan->message;
        v.label = "ditemukan: " + t.text;
        v.suggest = aturan->suggest;
        if (v.rule_id == "raw-new-delete") {
            const bool bentuk_array = v.code_line.find('[') != std::string::npos;
            v.suggest += bentuk_array ? "  Contoh: auto buf = std::make_unique<Tipe[]>(jumlah);"
                                      : "  Contoh: auto p = std::make_unique<Tipe>(argumen);";
        }
        scan.violations.push_back(v);
    }

    // ── 4) aturan pola ("periksa dulu") ─────────────────────────────────
    struct Pola {
        const char* id;
        Temuan temuan;
    };
    const std::vector<Pola> pola = {
        {"raw-c-array", periksa_array_c(toks, indeks)},
        {"c-malloc-free", periksa_malloc_free(toks, indeks)},
        {"union", periksa_union(toks)},
        {"vector-bounds", periksa_wadah(toks)},
        {"dangling-return", periksa_return_lokal(toks)},
        {"uninitialized-use", periksa_uninit(toks, indeks)},
        {"null-deref", periksa_null(toks)},
        {"copy-size", periksa_ukuran_salin(toks)},
        {"container-resize", periksa_wadah_geser(toks)},
        {"iterator-invalidation", periksa_iterator_invalid(toks)},
        {"use-after-move", periksa_setelah_pindah(toks)},
        {"use-after-free", periksa_use_after_free(toks)},
        {"double-free", periksa_double_free(toks)},
        {"stack-address-escape", periksa_stack_escape(toks)},
        {"buffer-overflow-static", periksa_overflow_statis(toks)},
        {"invalid-free", periksa_invalid_free(toks)},
        {"memory-leak-func", periksa_memori_bocor(toks)},
        {"reinterpret-cast", periksa_reinterpret_cast(toks)},
    };

    for (const Pola& p : pola) {
        const BanRule* aturan = find_rule(cfg, p.id);
        if (!aturan) continue;
        for (const Bahaya& isi : p.temuan) {
            const std::size_t line = isi.line;
            if (line < preprosesor.size() && preprosesor[line]) continue;  // baris #directive
            if (aturan->allow_inside_unsafe && line_in_zone(line, scan.zones)) continue;

            bool ditangguhkan = false;
            for (const Suppression& s : scan.suppressions) {
                if (s.expired) continue;
                bool id_ok = s.ids.empty();
                for (const std::string& id : s.ids) {
                    if (id == aturan->id) id_ok = true;
                }
                if (!id_ok) continue;
                if (s.line == line || s.line + 1 == line) { ditangguhkan = true; break; }
            }
            if (ditangguhkan) { ++scan.suppressed; continue; }
            if (sudah_tercatat(scan, line, aturan->id)) continue;  // satu sebab per baris
            // Dedupe lintas-aturan: jika baris+kolom sama dengan pelanggaran lain,
            // tampilkan hanya satu (mencegah raw-c-array + buffer-overflow-static dobel)
            bool duplikat_kolom = false;
            for (const Violation& v : scan.violations) {
                if (v.line == line && v.col == isi.col) { duplikat_kolom = true; break; }
            }
            if (duplikat_kolom) continue;

            Violation v;
            v.file = path;
            v.line = line;
            v.col = isi.col;
            v.rule_id = aturan->id;
            v.severity = aturan->severity;
            v.code_line = (line >= 1 && line <= lines.size()) ? lines[line - 1] : "";
            v.message = aturan->message;
            v.label = isi.detail;
            v.suggest = aturan->suggest;
            scan.violations.push_back(v);
        }
    }

    return scan;
}

}  // namespace tcpp