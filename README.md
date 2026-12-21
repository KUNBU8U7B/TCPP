# tcpp — Satpam Gerbang untuk C++

`tcpp` memeriksa kode C++ dan **menghentikan build** kalau menemukan pola yang
membuat bug memori lahir. Dia **bukan compiler**: dia tidak meng-compile, tidak
menjalankan program, dan tidak mengubah perintah build kamu. Optimalisasi tetap
urusan `clang++`/`g++` — `tcpp` cuma menjaga pintu.

---

## 1. Mulai cepat

```bash
./build.sh                 # bangun tcpp sekali saja (clang++ → g++ otomatis)
./tcpp hello.cpp           # periksa satu berkas
./tcpp src/                # periksa seluruh folder
./tcpp report src/         # laporan lengkap (zona, utang, rasio)
./tcpp flags               # saran flag keamanan untuk compiler-mu
./tcpp --explain <aturan>  # penjelasan satu aturan + contoh aman & berbahaya
./tcpp --json src/         # keluaran JSON (untuk editor/CI)
./tcpp --color=always src/ # paksa warna (default: hanya ke terminal)
./selftest.sh              # buktikan alat ini bekerja (85 tes)
```

## Bentuk pesan (contoh)

```
x PELANGGARAN  src/main.cpp:4:12  [dangling-return] severity: error
   kode     :     return lokal;
   tanda    :            ^^^^^  fungsi 'ambil' mengembalikan referensi ke variabel lokal 'lokal'
   sebab    : pengembalian menggantung
   perbaiki : kembalikan menurut nilai (T, bukan T&/T*)
```

Empat baris itu masing-masing menjawab: **di mana** (baris:kolom + tanda selebar
token), **apa yang salah di titik itu** (label di tanda `^`), **kenapa** (sebab),
dan **bagus jadi apa** (perbaikan konkret — bukan hanya prosa).

Kode keluar (pentuk untuk Makefile/CI):

| Kode | Arti |
|---|---|
| `0` | bersih |
| `1` | ada pelanggaran fatal |
| `2` | masalah alat/aturan (mis. berkas aturan rusak) |

## 2. Enam aturan

**Larang langsung** (kata terlarang tidak boleh muncul di luar zona unsafe):

| Aturan | Menangkap |
|---|---|
| `raw-new-delete` | `new`, `delete` — manajemen memori manual |
| `dangerous-c-functions` | `strcpy`, `sprintf`, `gets`, `strcat`, `alloca` |
| `reinterpret-cast` | `reinterpret_cast` — paksa ubah tipe |

**Periksa dulu** (pemakaian aman dilepas, pola berbahaya ditahan):

| Aturan | Dilarang ketika | Dilepas ketika |
|---|---|---|
| `raw-c-array` | array dikirim ke fungsi/direturn/disalin, atau indeks melewati ukuran | dipakai lokal dengan indeks dalam batas; ukuran dikirim eksplisit (`snprintf(buf, 64, …)`) |
| `c-malloc-free` | malloc tanpa free, free ganda, dipakai setelah free | malloc–free seimbang, sekali; free oleh helper di berkas sama |
| `union` | dibaca anggota yang tidak sedang aktif | dibaca sesuai anggota terakhir ditulis |
| `vector-bounds` | indeks `v[10]` padahal ukuran wadah 3 | indeks dalam batas, `.at()`, atau ukuran sudah berubah (`push_back` lebih dulu) |
| `dangling-return` | `return lokal;` di fungsi yang mengembalikan `&`/`*` | mengembalikan parameter/static/nilai |
| `uninitialized-use` | `int x;` lalu `x` dibaca sebelum diisi | sudah diisi, `sizeof(x)`, `&x`, atau `isi(&x)` |
| `null-deref` | penunjuk `nullptr` di-dereference tanpa diperiksa | sudah diperiksa (`if (p)`, `p && p->…`) atau diisi ulang |
| `copy-size` | `memcpy(dst, src, 1000)` padahal `dst` berukuran 8 | ukuran `sizeof dst`, atau ukuran cukup |
| `container-resize` | referensi/pointer elemen dipakai setelah `push_back`/`erase`/`insert`/`resize` | referensi tidak dipakai lagi setelah penggeser |
| `use-after-move` | objek dibaca setelah `std::move` | sudah diisi ulang, atau tidak dipakai lagi |

Tiap pelanggaran menunjukkan **baris:kolom** dan tanda `^` di bawah token
yang salah, sehingga letak kesalahan langsung terlihat:

```
x PELANGGARAN  a1_vector_oob.cpp:5:5   [vector-bounds] severity: error
   kode     :     v[10] = 99;
   tanda    :     ^  <-- letak kesalahan
   sebab    : indeks berlebih — indeks 10 melewati ukuran wadah 'v' (3)
   saran    : pakai indeks di bawah ukuran, atau .at() agar diperiksa saat jalan
```

## 3. Zona unsafe (jalur keluar resmi)

```cpp
TCPP_UNSAFE_BEGIN("kontrak biner vendor: bit float harus dibaca mentah")
int* bit = reinterpret_cast<int*>(&nilai);
TCPP_UNSAFE_END

// atau:
[[tcpp::unsafe("peta register MMIO — wajib akses alamat tetap")]]
void speaker_on();
```

Zona **wajib beralasan**, dihitung, dan tidak boleh melewati anggaran 2% baris.
Melewati anggaran → diberitahukan; hentikan build dengan `--strict-budget`.

## 4. Penangguhan bertenggat (utang keamanan)

```cpp
// tcpp:suppress(raw-new-delete, reason="FFI UART vendor, migrasi rencana Maret", until="2027-03-01")
auto* buf = new char[4096];
```

Wajib ada **alasan** dan **tanggal kedaluwarsa**. Lewat tanggal → pelanggaran
muncul lagi dan tercatat sebagai utang di `tcpp report`.

## 5. Mengubah aturan

Tanpa `tcpp.toml`, aturan bawaan yang dipakai. Buat `tcpp.toml` (lihat berkas
`tcpp.toml` di repo ini sebagai contoh) untuk mengubah severity, pesan, aturan,
mode (`gate`/`warn`/`warn-error`/`off`), dan anggaran.

```bash
./tcpp --warn-only src/        # lapor saja, jangan matikan
./tcpp --gate src/             # ketat (bawaan)
./tcpp --strict-budget src/    # anggaran unsafe juga menghentikan
./tcpp --config aturan-saya.toml src/
```

## 6. Pakai di Makefile / CMake

```make
app: src/*.cpp
	./tcpp src/*.cpp                    # fatal → berhenti, compiler tak jalan
	clang++ -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 src/*.cpp -o app
```

```cmake
# CMakeLists.txt
add_custom_target(pemeriksa ALL
    COMMAND tcpp ${CMAKE_SOURCE_DIR}/src
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_dependencies(app pemeriksa)
```

## 7. Batas jujur (baca sebelum percaya)

- Ekstensi yang dipindai: `.cpp .cc .cxx .c .C .hpp .hh .h` **dan**
  `.inc .hxx .ipp .inl .tpp .c++` (berkas tulisan tangan yang sering justru
  bukan hasil generator). Berkas dengan ekstensi lain **dilewati dengan
  peringatan**, bukan diam-diam.

## 7a. Pengecualian berkas/direktori (`--exclude`, `[[exclude]]`)

Pustaka pihak ketiga (`vendor/`, `third_party/`) tidak harus dipindai:

```toml
# tcpp.toml
[[exclude]]
paths = "vendor/", "third_party/", "build/"
```

atau dari baris perintah:

```bash
tcpp --exclude vendor/ --exclude build/ src/
```

Path yang mengandung pola tersebut akan dilewati sepenuhnya.
- Satu sebab per (baris, aturan): laporan tidak berganda.
- `tcpp` memeriksa **pola lokal** plus satu lapis **lintas-berkas** (indeks
  fungsi: siapa yang membebaskan, siapa yang mengalokasi, siapa yang tahu
  ukuran). Ia tidak membuktikan program bebas bug.
- `a[i]` dengan `i` dinamis **tidak bisa diverifikasi** ukurannya → dilepas.
- Baris `#define`/makro **tidak diperiksa** — kata terlarang di makro bukan
  pelanggaran.
- Nama sama di lingkup/berkas berbeda tidak saling dituduh (definisi lokal
  dan lingkup fungsi diprioritaskan).
- Indeks antar-fungsi bekerja berdasarkan **nama**; dua fungsi bernama sama
  dengan perilaku berbeda bisa membingungkan (definisi lokal menang).

## 7b. Batas "cocok berdasarkan nama"

Beberapa aturan `tcpp` menggunakan **cocok berdasarkan nama** (name-based
matching): mencari kata kunci atau nama pola dalam aliran token, bukan
menganalisis tipe secara penuh (karena `tcpp` bukan compiler dan tidak
memiliki tabel simbol). Ini berimplikasi:

- Nama variabel, fungsi, atau parameter yang sama dengan kata terlarang bisa
  ditangkap meski sebenarnya aman. Contoh: variabel bernama `delete` atau
  fungsi bernama `strcpy` dapat ditangkap oleh `raw-new-delete` atau
  `dangerous-c-functions`.
- Alias / `typedef` / `using` yang menyamarkan tipe sebenarnya mungkin tidak
  dikenali sebagai pola yang sama.
- Karena mencocokkan nama bukan tipe, beberapa kasus kebalikan (false positive)
  dan kebalikannya (false negative) masih mungkin terjadi.

Solusi praktis kalau tertangkap salah:
- Tandai eksplisit sebagai zona unsafe:
  `TCPP_UNSAFE_BEGIN("alasan") … TCPP_UNSAFE_END`, atau atribut
  `[[tcpp::unsafe("alasan")]]`.
- Gunakan penangguhan bertenggat: `// tcpp:suppress(id, reason="…", until="…")`.
- Ganti nama variabel/fungsi agar tidak mengandung kata terlarang.
- Atur severity ke `warn` (bukan `gate`) di `tcpp.toml` untuk pola yang
  masih perlu dievaluasi.

- Data race antar-thread, overflow bertanda, dan UB halus butuh sanitizer
  (di luar lingkup, sesuai keputusan projek).
- Aturan "periksa dulu" bisa keliru melepaskan bug yang bentuknya tak terduga;
  di sinilah `canary/` (19 rusak + 35 aman) dan `selftest.sh` menjaga alatnya.
- Data race antar-thread, overflow bertanda, dan UB halus butuh sanitizer
  (di luar lingkup, sesuai keputusan projek).

## 8. Kualitas: pembuktian, bukan klaim

`./selftest.sh` (85 tes) menjaga delapan hal sekaligus:

1. 19 canary rusak harus tertangkap di baris yang tepat.
2. 41 canary aman **tidak boleh** salah tuduh (termasuk `operator new`,
   `= delete`, parameter keluaran, `snprintf` berukuran eksplisit, `sizeof`,
   `&x`, makro, structured binding, helper free, `append(buf, len)`,
   penjaga anggota, referensi sebelum `push_back`, variabel yang
   dideklarasikan ulang, …).
3. Zona unsafe (blok + atribut).
4. Makefile berhenti sebelum compile.
5. `report`, `flags`, `--explain`.
6. Anggaran unsafe (`--strict-budget`).
7. **Uji-diri**: `tcpp` harus bersih saat memeriksa kodenya sendiri.
8. **Lintas-berkas**: memori dari fungsi pengalokasi di berkas lain yang
   tidak dibebaskan harus tertangkap; alokasi & free lintas-berkas seimbang;
   array ke fungsi yang tahu ukurannya tidak dituduh.

## 9. Cara kerja lintas-berkas

`tcpp` membaca **semua berkas yang diminta** lebih dulu, membangun **indeks
fungsi** (nama fungsi → membebaskan? mengalokasi? tahu ukuran?), lalu memindai
tiap berkas dengan indeks itu. Contoh: `buat()` di `a.cpp` mengalokasi, dan
`main.cpp` lupa membebaskan hasilnya → bocor tersebut **tetap tertangkap**.
7. **Uji-diri**: `tcpp` harus bersih saat memeriksa kodenya sendiri.

## 8. Berkembang

```
build.sh        bangun   ·  selftest.sh  26 tes pembuktian
PLAN.md         rencana & catatan keputusan
src/ include/   5 .cpp + 5 .hpp (inti alat)
canary/rusak/   10 berkas rusak   (harus tertangkap)
canary/bersih/  8 berkas bersih   (tidak boleh salah tuduh)
```