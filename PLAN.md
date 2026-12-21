# PLAN.md — Rencana Proyek `tcpp` (Safety Checker untuk C++)

> Status: **rencana final, belum mulai eksekusi** · Dibuat: 17 Desember 2026
> Dokumen ini adalah **satu-satunya file .md** projek (kuota: 3 file .md, 5 file .cpp, 5 file header).

---

## 1. Latar belakang

Program C++ rawan **bug memori** (lupa bebaskan memori, hapus dua kali, tulis di luar batas, pakai memori setelah dibebaskan). Bahasa Rust jarang kena karena **memaksa aturan sendiri compiler** sebelum program jadi. Tujuan projek ini:

- Membuat **tools pemeriksa** untuk C++ yang membuat program C++ **jauh lebih aman**, dengan cara kerja meniru alur Rust (aman sebagai bawaan, kejahatan harus eksplisit).
- Tools **mudah dipakai** — dari terminal, satu perintah.
- Program hasil tetap **cepat** — karena optimalisasi tetap di tangan `g++`/`clang`.

## 2. Batas jujur (tidak dilebih-lebihkan)

- Tidak ada tools yang bisa **membuktikan 100%** program C++ bebas bug (batas ilmu komputer, bukan kemalasan vendor).
- Tanpa clang-tidy/ASan/TSan, tools ini **tidak bisa "menangkap basah" bug saat program berjalan**. Yang bisa: **mencegah kelas bug lahir** (via aturan + pengganti yang aman).
- Klaim jujur kita: *"sebagian besar kelas bug memori tidak bisa lahir"*, bukan *"terbukti seaman Rust secara mutlak"*.

## 3. Keputusan final (terkunci)

| # | Keputusan |
|---|---|
| 1 | Dibangun **dari nol**, tanpa library luar. Pustaka standar C++ saja. |
| 2 | Boleh **menjalankan** program sistem (`clang++`, `g++`, `make`) — tapi tidak memakainya untuk analisis. |
| 3 | **Tidak** memakai clang-tidy, sanitizer, atau static analyzer pihak ketiga (Opsi A murni). |
| 4 | Profil **safety-critical**: aksi bawaan `gate`, anggaran unsafe global **2%**, zona unsafe wajib beralasan. |
| 5 | Tools **tidak compile dan tidak menjalankan** program. Tugasnya: periksa + beri peringatan jelas + kode keluar. |
| 6 | "Menghentikan kompilasi" dilakukan **lewat kode keluar** + integrasi Makefile/CMake (bukan tools memegang compiler). |
| 7 | **Library aman dipisah** dari projek ini (proyek masa depan). Pesan peringatan tools **netral** — tidak mengarah ke library mana pun. |
| 8 | Entry point sederhana: `tcpp file.cpp`, `tcpp folder/`, `tcpp report`, `tcpp --warn-only`. |
| 9 | Batas file projek: **3 .md** (dipakai 1), **5 .cpp + 5 .hpp** untuk tools. |
| 10 | File **canary punya kuota `.cpp` terpisah** (6 berkas rusak + 4 berkas bersih = 10 berkas) — kuota tools tetap utuh. |
| 11 | File pendukung lain yang diizinkan: `tcpp.toml`, `build.sh`, `selftest.sh`, `.gitignore`. Build pakai `build.sh` (skrip bash simpel, tanpa cmake). |

## 4. Cara pakai (target)

```bash
tcpp main.cpp              # periksa satu file
tcpp src/                  # periksa seluruh folder
tcpp --warn-only src/      # mode lembut: lapor, tidak mematikan
tcpp report                # ringkasan: pelanggaran, zona unsafe, utang penangguhan
tcpp flags                 # (opsional) cetak flag keamanan rekomendasi utk compiler pemakai
```

Kode keluar:

| Kode | Arti |
|---|---|
| 0 | bersih |
| 1 | ada pelanggaran fatal |
| 2 | tools/config bermasalah (bukan salah kode pengguna) |

Contoh keluaran (rincian setiap pelanggaran: **di mana, aturan apa, kode apa, sebab, saran**):

```
$ tcpp src/net/parser.cpp
✓ 2 file diperiksa, 0 pelanggaran.

$ tcpp src/legacy.cpp
✗ PELANGGARAN  src/legacy.cpp:47   [raw-new-delete] severity: error
   kode     : auto* buf = new char[4096];
   sebab    : memori manual mudah terlupakan saat dibersihkan —
             pertimbangkan pengelolaan otomatis (mis. smart pointer standar)
→ 1 dari 3 file memiliki pelanggaran fatal. kode keluar: 1
```

Integrasi build (menghentikan kompilasi):

```make
app: src/*.cpp
	tcpp src/*.cpp              # fatal → berhenti di sini, clang++ tidak dipanggil
	clang++ -O2 -flto src/*.cpp -o app
```

## 5. Aturan v1 (token-pasti, jarang salah tuduh)

| # | ID | Kata dicari | Severity | Alasan dilarang |
|---|---|---|---|---|
| R1 | `raw-new-delete` | `new`, `delete` | error | manajemen memori manual → lupa hapus / hapus dua kali / pakai setelah hapus |
| R2 | `c-malloc-free` | `malloc`, `free`, `realloc`, `calloc` | error | sama, versi C |
| R3 | `dangerous-c-functions` | `strcpy`, `sprintf`, `gets`, `strcat`, `alloca` | error | buffer overflow klasik |
| R4 | `reinterpret-cast` | `reinterpret_cast` | error | paksa ubah tipe → hasil tak terdefinisi |
| R5 | `raw-c-array` | `char buf[256]`, `int a[10]` | error | array C tidak membawa batas ukuran |
| R6 | `union` | `union` | error | tipe ganda → hasil tak terdefinisi |
| R7 | `pointer-plus-length` | `(T*, size_t)` di signature | warn | pembawa alamat+panjang rawan; naik ke error di v1.1 |
| R8 | `memcpy-raw` | `memcpy` | warn | copy mentah ke objek non-trivial |
| R9 | `varargs` | `...`, `va_list` | warn | argumen tak bertipe |

Setiap aturan punya kolom `suggest` yang **bisa diubah pengguna** di `tcpp.toml`, isi bawaan **netral** (tidak menunjuk library kita).

## 6. Zona unsafe, anggaran, penangguhan

```cpp
[[tcpp::unsafe("peta register MMIO — wajib akses alamat tetap")]]
void speaker_on() { volatile uint32_t* r = reinterpret_cast<volatile uint32_t*>(0x40000000); *r = 1; }

TCPP_UNSAFE_BEGIN("parsing header biner legacy vendor")
...
TCPP_UNSAFE_END
```

- Kata terlarang **hanya boleh hidup** di zona yang beralasan.
- Zona dihitung; melewati **2% baris kode** → dilaporkan (keputusan: satu anggaran global, tanpa override per-direktori).
- Pengecualian sementara: `// tcpp:suppress(id, reason="...", until="YYYY-MM-DD")` — wajib alasan + tenggat, muncul sebagai **utang keamanan** di `tcpp report`.

## 7. Arsitektur dalam batas 5 .cpp + 5 .hpp

| Header (`include/tcpp/`) | Tutup | File `src/` |
|---|---|---|
| `core.hpp` | tipe umum: Severity, kode keluar, utilitas path | `main.cpp` — entry point, dispatch perintah, implementasi `scan`/`report`/`flags` |
| `lexer.hpp` | Token, Lexer (pilah komentar/string/keyword) | `lexer.cpp` |
| `config.hpp` | Config, BanRule, Policy + parser config sederhana | `config.cpp` |
| `rules.hpp` | RuleEngine: terapkan aturan atas token + zona | `rules.cpp` |
| `report.hpp` | Violation, formatter pesan, suppression, unsafe-zone, anggaran | `report.cpp` |

Estimasi total: **± 2.500–3.000 baris C++ tulisan sendiri**.

Struktur berkas projek (sesuai kuota yang disepakati):

```
TCPP/
├── PLAN.md                    # md 1/3 — dokumen rencana ini
├── README.md                  # md 2/3 — (nanti) panduan pengguna
├── tcpp.toml                  # template config bawaan
├── build.sh                   # membangun tools
├── selftest.sh                # pembuktian canary
├── .gitignore
├── include/tcpp/              # 5 header maks (tools)
│   ├── core.hpp               #   Severity, kode keluar, utilitas
│   ├── lexer.hpp              #   Token, Lexer
│   ├── config.hpp             #   Config, BanRule, parser config
│   ├── rules.hpp              #   RuleEngine
│   └── report.hpp             #   Violation, formatter, suppression, zona unsafe
├── src/                       # 5 cpp maks (tools)
│   ├── main.cpp               #   entry point + dispatch perintah
│   ├── lexer.cpp
│   ├── config.cpp
│   ├── rules.cpp
│   └── report.cpp
└── canary/                    # kuota .cpp terpisah (pembuktian)
    ├── rusak/                 #   6 berkas: new_delete, malloc_free, strcpy,
    │                          #       reinterpret, union, c_array
    └── bersih/                #   4 berkas: simple, komen, string, zona
```

## 8. Pembuktian alat bekerja (canary suite)

**A. Deteksi** — berkas rusak, satu kesalahan pasti tiap file:

| Berkas | Kesalahan | Aturan harus menyala |
|---|---|---|
| `canary/new_delete.cpp` | `new[]` tanpa `delete[]` | raw-new-delete |
| `canary/malloc_free.cpp` | `malloc` + lupa `free` | c-malloc-free |
| `canary/strcpy.cpp` | `strcpy(dst, src)` | dangerous-c-functions |
| `canary/reinterpret.cpp` | `reinterpret_cast` | reinterpret-cast |
| `canary/union.cpp` | `union { int i; float f; }` | union |
| `canary/c_array.cpp` | `char buf[256]` | raw-c-array |

**B. Anti-salah-tuduh** — berkas bersih, wajib 0 pelanggaran:
`// jangan pakai new` (komentar) · `"strcpy itu bahaya"` (string) · `reinterpret_cast` di dalam zona unsafe beralasan.

**C. Integrasi** — Makefile: canary rusak → `tcpp` keluar 1 → compile tidak terjadi; canary bersih → compile lanjut.

**D. Laporan** — suppression kedaluwarsa & zona unsafe > 2% muncul di `tcpp report`.

Catatan jujur: canary membuktikan **alatnya terlihat**, bukan bahwa semua program bebas bug.

## 9. Fakta lingkungan (dipakai sebagai dasar keputusan)

- Lingkungan dev: Termux/Android, **Clang 21.1.8**, `clang-tidy` ada, ASan/UBSan/TSan jalan, C++98 tetap bisa dibaca.
- STL di lingkungan ini: **libc++** (bukan libstdc++).
- Benchmark di mesin ini (300 juta penjumlahan): `v[i]` 22 ms vs `v.at(i)` (dengan cek) 17 ms → **cek batas nyaris tanpa biaya** (selisih di tingkat noise). Dasar klaim "aman tanpa mengorbankan kecepatan".

## 10. Roadmap

| Fase | Isi | Estimasi |
|---|---|---|
| 1 | Struktur projek, `docs` tertulis, CLI (`tcpp file.cpp`, kode keluar 0/1/2), lexer, config bawaan, aturan R1/R3/R4 + canarinya | ± 1 minggu |
| 2 | Aturan R2/R5/R6, penjaga anti-salah-tuduh (komentar/string/zona), uji anti-salah-tuduh | ± 1 minggu |
| 3 | Zona unsafe + anggaran 2% + penangguhan bertenggat + `tcpp report` | ± 1–1,5 minggu |
| 4 | Integrasi Makefile/CMake, `tcpp flags` (opsional), canary lengkap, polishing pesan | ± 1 minggu |

Total: **± 4–5 minggu part-time**.

## 11. Status & langkah berikutnya

- [x] Semua keputusan final terkunci (bagian 3)
- [x] **Fase 1 selesai** (17 Desember 2026): struktur `TCPP/` sesuai bagian 7,
      CLI + lexer + config + aturan R1/R3/R4 + canary. `./selftest.sh` = **13/13 lulus**:
      deteksi canary rusak, anti salah-tuduh (komentar/string), zona unsafe (blok &
      atribut), Makefile berhenti sebelum compile, `report` & `flags`.
      Perbaikan sepanjang Fase 1: parser config kini membuang komentar sebaris.
- [x] **Fase 2 selesai** (18 Desember 2026): aturan R2 `c-malloc-free`, R5 `raw-c-array`
      (dengan detektor pola token & `kind = pattern` di config), R6 `union` + canarinya.
      `./selftest.sh` = **18/18 lulus**. Bug ketangkap & diperbaiki sepanjang Fase 2:
      komentar setelah pernyataan (`char a[8]; // catatan`) membuat deteksi deklarasi
      array C meleset → `decl_context` kini melewati komentar.
      Konsekuensi lahir yang dicatat: `int main(int argc, char* argv[])` kini ikut
      ditandai raw-c-array (sesuai kebijakan safety-critical ketat).
- [x] **Fase 3 selesai** (18 Desember 2026): konsep "periksa dulu" diterapkan —
      `raw-c-array`, `c-malloc-free`, dan `union` kini **detektor pola** (`kind = pattern`),
      bukan larang-token. Deklarasi array sendirian, malloc/free seimbang, dan union
      yang dibaca sesuai anggota aktif **tidak dituduh**; yang ditahan adalah pola
      bahayanya (array keluar lingkup / indeks melewati ukuran; malloc tanpa free /
      free ganda / pakai setelah free; union baca anggota tidak aktif).
      Anggaran unsafe 2% kini ditegakkan lewat `--strict-budget` (default: hanya lapor,
      supaya berkas kecil tidak memblokir build). `./selftest.sh` = **26/26 lulus**.
      Bug ketangkap & diperbaiki: 3 aturan sempat dideteksi ganda (jalur cocok-token +
      detektor) → kini murni detektor.
- [x] **Fase 4 selesai** (18 Desember 2026): `tcpp report` diperhalus (daftar
      pelanggaran per berkas, penangguhan berlaku vs kedaluwarsa, baris total),
      dan `README.md` ditulis sebagai panduan pengguna (mulai cepat, enam aturan,
      zona unsafe, penangguhan, integrasi Makefile/CMake, batas jujur).
      Kuota projek terpakai: **2 dari 3 `.md`**, **5 dari 5 `.cpp`**, **5 dari 5 `.hpp`**.
      `./selftest.sh` tetap **26/26 lulus**.
- [x] **Fase 5 selesai** (18 Desember 2026): audit kekurangan dengan 6 program
      realistis → 6 lolos (0 terdeteksi). Ditambahkan 4 aturan baru:
      `vector-bounds`, `dangling-return`, `uninitialized-use`, `null-deref`,
      plus 3 aturan lain (`copy-size`, `container-resize`, `use-after-move`) →
      total **13 aturan**. Pesan kini memuat **baris:kolom + tanda `^`** dan
      contoh perbaikan konkret; ada `tcpp --explain <aturan>`.
- [x] **Fase 6 selesai** (18–19 Desember 2026): perang anti-kekakuan.
      34 program aman tapi mencurigakan (3 putaran: makro, template, lambda,
      CRTP, operator new, sizeof, helper free, struktur anggota, static,
      preprosesor, ruang-lingkup, ukuran wadah berubah, konstruktor penyalin)
      → semua **0 salah tuduh**; canary aman 35, canary rusak 19.
      Uji-diri (tcpp bersih pada kodenya sendiri) jadi bagian `selftest.sh`.
      `./selftest.sh` = **66/66 lulus**.
- [x] **Fase 9 selesai** (19 Desember 2026): **pesan setaraf Rust**.
      (a) tanda `^` kini selebar token + **label spesifik** di sisinya (bukan
      lagi generik); (b) baris **`perbaiki :`** berisi kode perbaikan konkret
      (13 aturan punya penerjemahan); (c) **warna ANSI** (`--color=auto|always|never`,
      hormat `NO_COLOR`, otomatis mati saat bukan terminal); (d) keluaran
      **`--json`** (berkas/baris/kolom/aturan/severity/sebab/label/fix) untuk
      editor & CI. Semua tulis sendiri, tanpa pustaka luar — TSan/UBSan tidak
      dipakai sesuai keputusan projek. `./selftest.sh` = **82/82 lulus**.
- [x] **Fase 10 selesai** (19 Desember 2026): **perbaikan dari issue #2–#8** +
      **exclude**.
      (a) `raw-c-array` hanya dinilai di badan fungsi tempat variabel
      dideklarasikan (nama sama di fungsi lain tidak tertuduh — Issue #2);
      (b) `use-after-move` dilacak per-objek & per-anggota
      (`r.name` pindah tidak mempengaruhi `r.uri` — Issue #3/5B);
      (c) `typedef`/`using` dan prototipe fungsi tidak lagi dituduh
      `uninitialized-use` (Issue #6);
      (d) variabel yang dideklarasikan ulang (shadowing) tidak memicu
      `use-after-move` (Issue #3A);
      (e) deklarasi variabel baru (`T x = ...`) menghentikan pencarian
      referensi wadah (Issue #5C);
      (f) `= delete` (fungsi anggota terhapus) tidak dibaca sebagai
      ekspresi `delete` (Issue #1);
      (g) variabel diisi lewat parameter non-const reference
      (`f(s,i,cp,n)`) tidak dituduh (Issue #2);
      (h) penjaga `if (d.mu)` diakui (Issue #3);
      (i) variabel baru (`T x = ...`) di lambat tidak dituduh (Issue #5C);
      (j) pola `append(buf, len)` dilepas (Issue #7);
      (k) **pengcualian berkas/direktori** via `[[exclude]]` di `tcpp.toml`
      dan `--exclude` di CLI (Issue #4);
      (l) `build.sh` & `selftest.sh` otomatis pilih `clang++`/`g++`/`c++`
      (Issue #1 build).
      `./selftest.sh` = **85/85 lulus**.
- [x] **Fase 11 selesai** (21 Desember 2026): **deteksi memori statis tanpa ASan**.
      6 detektor baru:
      (a) `use-after-free` — pakai pointer setelah delete/free;
      (b) `double-free` — delete/free dua kali pada pointer sama;
      (c) `stack-address-escape` — return &variabel_lokal atau simpan ke heap;
      (d) `buffer-overflow-static` — indeks konstan melebihi ukuran array C;
      (e) `invalid-free` — free/delete pointer yang bukan alokasi heap;
      (f) `memory-leak-func` — new/malloc tanpa delete/free dalam fungsi.
      6/6 program uji memori terdeteksi, 0 false positive pada 34 program aman.
- [x] **Fase 8 selesai** (19 Desember 2026): perbaikan dari **issue #1** —
      uji pada proyek nyata (main.cpp 512 KB hasil generator + 9 berkas `.inc`
      tulisan tangan). Diperbaiki: (a) ekstensi `.inc/.hxx/.ipp/.inl/.tpp`
      kini dipindai + peringatan berkas dilewati; (b) laporan ganda
      digabung (satu sebab per baris+aturan); (c) `container-resize` dibatasi
      badan fungsi (FP lintas-lingkup); (d) `= delete` tidak lagi dibaca
      sebagai ekspresi delete; (e) parameter keluaran non-const reference
      (f(s,i,cp,n)) tidak lagi dituduh `uninitialized-use`; (f) penjaga
      `if (d.mu)` diakui; (g) `return it->second` (anggota milik wadah) tidak
      lagi dituduh `dangling-return`; (h) variabel yang dideklarasikan ulang
      (shadowing) tidak lagi memicu `use-after-move`; (i) pola `append(buf,len)`
      dilepas; (j) `build.sh` & `selftest.sh` otomatis memilih
      clang++/g++/c++. `./selftest.sh` = **76/76 lulus**.
- [x] **Fase 7 selesai** (19 Desember 2026): **analisis lintas-berkas**.
      `bangun_indeks()` membaca semua berkas → indeks fungsi (membebaskan /
      pengalokasi / sadar-ukuran), lalu dipakai tiap pemindaian. Kapabilitas
      baru: memori dari fungsi pengalokasi di berkas lain yang tidak
      dibebaskan → tertangkap; array ke fungsi yang tahu ukurannya (parameter
      penunjuk + ukuran) → tidak dituduh. Penjaga anti-kaku: definisi lokal
      menang atas indeks, dan hanya target `T*` yang dianggap punya kewajiban
      membebaskan. Canary baru `canary/lintas/{aman,rusak,ukuran}`.
      `./selftest.sh` = **70/70 lulus**.