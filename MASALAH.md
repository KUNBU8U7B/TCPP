# MASALAH.md — Audit Kekurangan TCPP

> Tanggal audit: 23 Desember 2026 · Metode: baca seluruh sumber (3.526 baris)
> + **23 uji empiris** (berkas uji nyata dijalankan dengan `./tcpp`).
> Setiap temuan diberi status: **[TERVERIFIKASI]** (dibuktikan dengan uji) atau
> **[KODE]** (terlihat jelas dari source, dengan nomor baris).
> File ini adalah `.md` ke-3 dari kuota 3 (PLAN.md keputusan #9).
>
> **Sesi 2 (pendalaman, hari sama)**: 20+ uji tambahan memverifikasi hipotesis
> `[KODE]` menjadi `[TERVERIFIKASI]`, menemukan **4 masalah baru** (B8 union-FP,
> C8 container-resize FN, C9 null-deref sempit, D13 config menghapus aturan),
> menguji **ketahanan alat** dan hal-hal yang **sudah benar** (lihat F),
> plus verifikasi silang temuan sesi 1 (B6, C4, C6, C7, D4 kini
> `[TERVERIFIKASI]`). Ditandai `[sesi 2]` bila temuan baru/terbaru.

---

## Ringkasan eksekutif

TCPP punya ide yang bagus (gerbang keamanan memori untuk C++ ala "aman sebagai
bawaan") dan dokumentasi yang jujur. Namun audit menemukan **4 kelemahan
KRITIS** yang saling berkaitan:

1. Detektor memori Fase 7 **buta terhadap sintaks `delete p;` dan
   `delete[] p;`** — sintaks yang dipakai 99% kode nyata. Akibatnya alat
   menuduh **kode yang benar sebagai bocor** (false positive) dan
   **melewatkan double-free / use-after-free yang nyata** (false negative).
2. **Config bawaan tidak identik dengan `tcpp.toml`** — aturan
   `reinterpret-cast` hilang diam-diam bila pengguna tidak punya `tcpp.toml`.
3. **Performa kuadratik**: 10× berkas → 97× waktu. Tidak layak untuk proyek
   besar atau berkas generator (yang justru disebut di PLAN.md).
4. **7 dari 20 aturan tidak punya satu pun tes** di `selftest.sh` — inilah
   yang membiarkan temuan #1 lolos dengan jargon "85/85 lulus".

Di bawahnya ada puluhan kekurangan tingkat tinggi/sedang/rendah (false
positive/negative lain, batas lexer, config, CLI, zona unsafe, drift
dokumentasi). Detail + bukti + akar masalah + saran perbaikan per temuan.

---

## A. KRITIS

### A1. Detektor memori Fase 7 buta terhadap `delete p;` / `delete[] p;` [TERVERIFIKASI]

**Akar masalah** — `src/rules.cpp:1608` (`kumpulkan_bebaskan`):

```cpp
if (!is_punct(t[i + 1], "(") && !is_punct(t[i + 1], "[")) continue;
```

Fungsi pengumpul "pembebasan" hanya recognize `delete(p)` / `delete[p...]`
(dengan tanda kurung/siku) — padahal sintaks normal adalah `delete p;`
(berikutnya Ident) dan `delete[] p;` (berikutnya `]` → juga terlewat di
`rules.cpp:1613`). Hanya `free(p)` yang bekerja.

**Dampak terukur** (semua aturan Fase 7 yang bergantung `kumpulkan_bebaskan`:
`use-after-free`, `double-free`, `invalid-free`, `memory-leak-func`):

| Uji | Kode | Harapan | Hasil nyata |
|---|---|---|---|
| t11 | `int* p = new int(5); *p = 10; delete p;` (seimbang, BENAR) | bersih | ❌ **dituduh `memory-leak-func`** "tidak pernah dibebaskan" |
| t12 | `delete p; delete p;` (double-free NYATA) | tertangkap `double-free` | ❌ lolos (hanya raw-new-delete token) |
| t23 | `delete p; *p = 1;` (use-after-free NYATA) | tertangkap `use-after-free` | ❌ lolos |
| t8 | pointer heap sebagai anggota kelas (`p = new int(5)` di ctor) | terlacak | ❌ tidak terlacak sama sekali |

**Kenapa ini fatal**: t11 adalah **false positive pada kode yang benar** —
dalam mode `gate` (bawaan), ini **memblokir build proyek yang sehat**.
Kombinasi FP (t11) + FN (t12, t23) membuat aturan Fase 7 lebih berbahaya
daripada tidak ada untuk sintaks targetnya: menuduh kode yang benar
sekaligus membiarkan bug yang nyata.

**Kenapa selftest tidak menangkapnya**: tidak ada canary yang memakai
`delete p;`/`delete[] p;` seimbang, dan tidak ada canary rusak untuk
use-after-free/double-free dengan sintaks itu. Canary memori yang ada
(`malloc_dobel.cpp`, `malloc_setelah.cpp`) semuanya memakai `free(...)`
berkurung. Lihat juga D4.

**Perbaikan**: di `kumpulkan_bebaskan`, terima `delete` diikuti Ident
(`delete p;`), dan lewati `]` untuk `delete[] p;`. Tambahkan canary rusak
+ bersih untuk kedua sintaks.

---

### A2. Config bawaan kehilangan aturan `reinterpret-cast` (19 vs 20 aturan) [TERVERIFIKASI]

**Akar masalah** — `src/config.cpp:39-119` (`default_config()`): tidak pernah
mem-push aturan `reinterpret-cast`, padahal:

- `tcpp.toml:27-33` mendefinisikannya, dan
- komentar `tcpp.toml:4-5` mengklaim: *"Kalau berkas ini TIDAK ada, tcpp
  memakai aturan bawaan (**identik dengan isi berkas ini**)"* — **klaim ini
  palsu**.

**Bukti**:

```text
$ tcpp canary/rusak/reinterpret.cpp        # dari folder dengan tcpp.toml
x PELANGGARAN ... [reinterpret-cast] ...   # tertangkap ✓

$ cd /folder/tanpa-tcpp.toml
$ tcpp /path/TCPP/canary/rusak/reinterpret.cpp
kebijakan: 19 aturan | sumber: (bawaan)
v 1 berkas diperiksa, 0 pelanggaran.       # LOLOS ✗
```

**Dampak**: pengguna yang menjalankan `tcpp` di direktori mana pun tanpa
salinan `tcpp.toml` (perilaku normal!) **kehilangan deteksi pola UB paling
klasik** secara diam-diam. Drift antara `default_config()` dan `tcpp.toml`
terbukti nyata — dua sumber kebenaran yang tidak sinkron.

**Perbaikan**: satu-satunya sumber kebenaran (generate `tcpp.toml` dari
`default_config()`, atau paksakan keduanya sama di CI + selftest yang
membandingkan jumlah/ID aturan).

---

### A3. Performa kuadratik — tidak layak untuk berkas/proyek besar [TERVERIFIKASI]

**Bukti** (berkas dengan pola array+malloc+loop per fungsi, di Termux/Clang):

| Baris | Waktu | Skala |
|---|---|---|
| 2.400 | 0,18 s | 1× |
| 24.000 | 17,5 s | **10× input → 97× waktu** |

Kurva kuadratik; ekstrapolasi 240 ribu baris ≈ 30 menit. PLAN.md sendiri
menyebut pengujian pada **berkas generator 512 KB** — di alat sekelas ini itu
berarti waktu menit.

**Akar masalah** (beberapa loop bersarang atas token):
- `periksa_overflow_statis` (`rules.cpp:1780-1792`): untuk **setiap** token
  `[` memindai **seluruh berkas** mencari deklarasi `std::vector` → O(n²),
  plus loop dalam O(n) lagi.
- `badan_fungsi()` (`rules.cpp:203-233`) dipanggil per-okurensi nama dan
  memindai mundur seluruh prefix berkas → O(n) per panggilan, dipanggil di
  dalam loop detektor.
- `periksa_malloc_free` (`rules.cpp:560-576`): setiap token dicek terhadap
  **semua** MEvent → O(token × event).
- `sudah_tercatat()` (`rules.cpp:164-169`): linear atas daftar pelanggaran
  per temuan.
- Setiap berkas di-**lex dua kali** (sekali di `bangun_indeks`
  `rules.cpp:1978-1985`, sekali di `scan_file` `rules.cpp:1992`) dan semua
  isi berkas ditahan di memori (`main.cpp:205-214`).

**Perbaikan**: pre-komputasi peta nama→indeks per berkas (sekali), batasi
pencarian ke badan fungsi, cache hasil lex, dan dedupe laporan dengan
`std::set` bukan linear scan.

---

### A4. selftest nol coverage untuk 7 aturan (Fase 7/8) [TERVERIFIKASI]

**Bukti**:

```text
$ grep -cE "use-after-free|double-free|stack-address|buffer-overflow|invalid-free|memory-leak|iterator-invalidation" selftest.sh
0
```

PLAN.md Fase 11 mengklaim "6/6 program uji memori terdeteksi" — tetapi
**tes-tes itu tidak pernah masuk `selftest.sh`**, dan tidak ada canary untuk
ketujuh aturan itu (`iterator-invalidation` juga nol tes).

**Dampak**: inilah sebab A1 bisa lahir dan bertahan di balik jargon
"85/85 lulus". Klaim kualitas README/PLAN tidak dijamin oleh suite yang
ada. Contoh konkret: `canary/bersih/` tidak punya berkas `new`+`delete`
seimbang (padahal itu pola sehat paling umum), dan `canary/rusak/` tidak
punya kasus delete-ganda/use-after-free ber-sintaks `delete p;`.

**Perbaikan**: setiap aturan WAJIB punya minimal 1 canary rusak + 1 canary
bersih; selftest menolak aturan tanpa canary (mekanis, mis. tabel ID→berkas).

---

## B. TINGGI — False positive pada kode yang benar

### B1. Iterator yang diambil ulang dituduh [TERVERIFIKASI]

```cpp
auto it = v.begin();
v.push_back(9);
it = v.begin();   // iterator SAH lagi
int x = *it;      // aman
```
→ `iterator-invalidation` @ baris 8. **Penyebab**: `periksa_iterator_invalid`
(`rules.cpp:1389-1408`) tidak mengenali penugasan ulang `it = ...` sebagai
penyegaran; ia hanya berhenti pada deklarasi baru (`tampak_seperti_deklarasi`).
Pola "re-iterate setelah modifikasi" sangat umum → FP massal di kode nyata.

### B2. Variabel `static` lokal dituduh stack-address-escape [TERVERIFIKASI]

```cpp
int* f() { static int x = 5; return &x; }   // sah — hidup sepanjang program
```
→ `stack-address-escape` @ baris 4. **Penyebab**: `kumpulkan_stack_escape`
(`rules.cpp:1670-1698`) hanya memeriksa nama parameter (`is_param_name`),
tidak memeriksa `static`. Ironisnya detektor `dangling-return` SUDAH punya
logika skip-static (`rules.cpp:819-825`) — tidak dibagikan.

### B3. Kode mati `#if 0` / blok pra-prosesor dituduh [TERVERIFIKASI]

```cpp
#if 0
    int* mati = new int(5);
    delete mati;
#endif
```
→ 3 pelanggaran termasuk `memory-leak-func` pada kode yang dikompiler
tidak pernah. **Penyebab**: `baris_preprosesor` (`rules.cpp:267-277`) hanya
menandai baris yang START dengan `#`, bukan blok `#if 0 ... #endif`.
README berjanji kode di makro tidak diperiksa — janji ini separuh benar.

### B4. Lanjutan makro multi-baris dituduh [TERVERIFIKASI]

```cpp
#define BUAT() \
    new int(5)
```
→ `raw-new-delete` @ baris 3 (baris lanjutan, bukan baris `#`). Kontradiksi
langsung dengan README §7a: *"Baris `#define`/makro tidak diperiksa"*.
Kode yang benar dan sengaja dibungkus makro jadi tidak bisa dibangun dengan
mode gate.

### B5. Satu bug dilaporkan dua aturan sekaligus [TERVERIFIKASI]

```cpp
char a[3]; a[5] = 1;
```
→ `PELANGGARAN [raw-c-array]` DAN `PELANGGARAN [buffer-overflow-static]` di
baris:kolom yang SAMA. Dedupe (`sudah_tercatat`) hanya per (baris, **aturan**),
jadi dua aturan yang tumpang tindih saling meniadakan konteks. Dalam CI ini
membingungkan dan menggembungkan laporan. `periksa_overflow_statis` pada
dasarnya duplikasi sebagian `periksa_array_c` (bandingkan `rules.cpp:396-406`
dengan `1803-1814`).

### B6. double-free tanpa pemeriksaan penjaga/penugasan ulang [TERVERIFIKASI sesi 2]

`periksa_double_free` (`rules.cpp:1732-1749`) menuduh **setiap dua**
`free/delete` dengan nama variabel sama di satu berkas — tanpa memeriksa
`p = nullptr;` di antaranya, cabang `if/else` yang saling eksklusif, atau
pengisian ulang.

**Bukti sesi 2** (sintaks `delete(p)` yang KenALI detektor):

```cpp
void f(int* p) {
    delete(p);
    p = nullptr;
    if (p) delete(p);   // tidak pernah jalan — idiom penjaga yang benar
}
```
→ `PELANGGARAN [double-free]` @ 6:19. **FP pada idiom aman yang terdokumentasi
luas.** (Dengan sintaks `delete p;` saat ini tertutup diam-diam oleh A1;
**begitu A1 diperbaiki, FP ini langsung aktif** — perbaikan A1 WAJIB
disertai pemeriksaan penjaga/penugasan-ulang, atau bug-nya pindah bentuk.)

### B7. Pencarian tanpa batas fungsi pada beberapa detektor [KODE]

- `periksa_uninit` (`rules.cpp:920`): pencarian pemakaian berjalan sampai
  **akhir berkas**, bukan batas fungsi — deklarasi `int x;` di fungsi A bisa
  "diselamatkan" oleh penulisan `x` di fungsi B (nama sama, lingkup beda) →
  FN; sebaliknya berisiko FP silang.
- `periksa_wadah` (`rules.cpp:763-783`): tidak punya pembatasan badan fungsi
  (bandingkan `periksa_wadah_geser` yang SUDAH dibatasi, `rules.cpp:1251-1257`)
  → wadah bernama sama di dua fungsi dapat saling menuduh.
- `periksa_malloc_free` (`rules.cpp:560-576`): event "pemakaian" dikumpulkan
  dari seluruh berkas tanpa batas fungsi.

### B8. `[sesi 2 — BARU]` Anggota `union` dituduh uninitialized-use; nama fungsi bisa dituduh sebagai variabel

**Akar masalah**: `wilayah_tipe` (`rules.cpp:287`) hanya mengenali
`struct` dan `class` sebagai pembuka tubuh tipe — **`union` tidak ada dalam
daftar**. Akibatnya deklarasi anggota di dalam `union { ... }` (bentuk
`tipe nama;` seperti `int i;`) dibaca sebagai **deklarasi variabel lokal tanpa
nilai awal** oleh `periksa_uninit`.

**Bukti 1 — baca anggota union = FP**:

```cpp
union U { int i; float f; };
int baca(U* u) {
    return u->i;     // sah selama i anggota aktif
}
```
→ `PELANGGARAN [uninitialized-use]` @ 3:15 "variabel 'i' dipakai sebelum
diisi". **FP** — `i` adalah anggota union, bukan variabel lokal.

**Bukti 2 — nama fungsi dituduh sebagai variabel** (kaskade dari penyebab
yang sama + pencarian se-berkas, lihat B7):

```cpp
union U { int i; float f; };
void f(U* u) { u->f = 1.5f; int x = u->i; (void)x; }
```
→ `PELANGGARAN [uninitialized-use]` @ **2:6** — "variabel **'f'** dipakai
sebelum diisi", padahal `f` di baris 2 adalah **NAMA FUNGSI**. Deklarasi
anggota `float f;` (baris 1) dicocokkan dengan token fungsi `f`.

**Kenapa canary lolos**: `canary/bersih/union_aman.cpp` hanya selamat karena
KEBAHAGIAN — anggota ditulis dulu (`p.angka = 7;`) sebelum dibaca, dan tidak
ada nama anggota yang bertabrakan dengan identifier lain. Begitu anggota
dibaca lebih dulu ATAU namanya bentrok dengan nama fungsi/variabel → FP.

**Perbaikan**: tambahkan `"union"` (dan `"enum"` untuk aman) ke daftar
pembuka tubuh tipe di `wilayah_tipe`; tambahkan canary baca-anggota-dulu.

---

## C. TINGGI — False negative (bug nyata lolos)

### C1. Literal heksadesimal/biner dihancurkan oleh `angka_dari` [TERVERIFIKASI]

```cpp
char a[0x10];
a[0x15] = 1;    // 21 ≥ 16 → limpah nyata
```
→ **0 pelanggaran**. **Penyebab**: `angka_dari` (`rules.cpp:328-334`) memakai
`std::stoull(s)` basis default 10 → `"0x15"` dibaca `0`, `"0x10"` dibaca `0`
→ ukuran dianggap "tidak diketahui" → semua cek batas array/wadah mati diam-
diam. Kode embedded (yang justru target utama alat ini!) penuh literal hex
register/mask. Sama untuk `0b...` dan float (`3.14` → 3).

### C2. Penjaga null di fungsi lain "menyelamatkan" deref di fungsi ini [TERVERIFIKASI]

```cpp
void cek(int* p)  { if (p) { *p = 1; } }   // penjaga di fungsi LAIN
void pakai(int* p){ *p = 2; }              // deref tanpa penjaga — bug nyata
```
→ **0 pelanggaran**. **Penyebab**: `periksa_null` mengumpulkan `posisi_penjaga`
dari **seluruh berkas** (`rules.cpp:1002-1016`), lalu setiap penjaga yang
posisinya sebelum pemakaian menandai `sudah_cek = true`
(`rules.cpp:1020-1022`) — lintas fungsi, lintas cabang. Satu `if (p)` di mana
pun membebaskan semua deref bernama `p` setelahnya.

### C3. Pointer heap sebagai anggota kelas tidak terlacak [TERVERIFIKASI]

`p = new int(5);` (tanpa tipe di depan, bentuk `this->p`/anggota) tidak
cocok pola `kumpulkan_alokasi` yang mensyaratkan `[tipe] * [nama] =`
(`rules.cpp:1552-1556`) → use-after-free/leak pada member pointer kelas
(hampir semua kelas C++ nyata) di luar jangkauan. Hanya tertangkap oleh
aturan token `raw-new-delete` yang general.

### C4. `assert` dianggap penjaga null [TERVERIFIKASI sesi 2]

`rules.cpp:1004` menghitung `assert(p)` sebagai penjaga — padahal dengan
`NDEBUG` (release) assert hilang. Kode bisa "lolos" gate tapi crash di
produksi.

**Bukti sesi 2**:

```cpp
void f(int* p) {
    assert(p != nullptr);
    *p = 5;    // "aman" menurut tcpp → 0 pelanggaran
}
```
→ **0 pelanggaran**. Pedoman modern justru melarang assert untuk validasi
input (`CERT FIO22-C`, MISRA) karena alasan yang sama. Semantik penjaga
perlu dipertimbangkan ulang (atau minimal dicatat sebagai known limitation
di README — saat ini tidak).

### C5. Ketidakcocokan `new[]`/`delete`, `malloc`/`free` silang tidak dideteksi [KODE]

`invalid-free` (`rules.cpp:1821-1838`) hanya menangkap `free(&x)`/`delete &x`.
`free(p)` padahal `p = new int` (dan sebaliknya) — UB klasik — tidak
terdeteksi. Tidak ada pelacakan "jenis alokasi vs jenis pembebasan".

### C6. Alias tipe membypass semua detektor memori [TERVERIFIKASI sesi 2]

`using P = int*; P p = new int;` → `kumpulkan_alokasi` butuh `*` literal
setelah tipe → tidak terlacak. README §7b sudah jujur soal name-matching,
tapi implikasinya untuk detektor Fase 7 (yang diklaim "deteksi memori")
belum terungkap di dokumen.

**Bukti sesi 2 — use-after-free NYATA lewat alias lolos total**:

```cpp
using IntPtr = int*;
void f() {
    IntPtr p = new int(5);
    delete p;
    *p = 99;         // use-after-free nyata
}
```
→ hanya `raw-new-delete` (aturan token) yang menyala; **use-after-free,
double-free, memory-leak-func buta total** terhadap variabel ber-alias.
Sama untuk `typedef int* IntPtr;` dan bentuk pointer ber-alias lain.

### C7. `memory-leak-func` tidak paham perpindahan kepemilikan [TERVERIFIKASI sesi 2]

`periksa_memori_bocor` (`rules.cpp:1875-1897`) hanya melihat berkas yang
sama — tidak seperti `periksa_malloc_free` yang memakai `ProjectIndex`.
Ia tidak mengenal pola **factory/allocator**: fungsi yang sengaja
mengalokasi lalu mengembalikan kepemilikan ke pemanggil.

**Bukti sesi 2**:

```cpp
int* buat_angka() {
    int* q = new int(42);
    return q;            // kepemilikan pindah ke pemanggil — BUKAN bocor
}
```
→ `PELANGGARAN [memory-leak-func]` @ fungsi factory. **FP pada pola yang
sangat umum** (factory, allocator, `strdup`-like, pool). Pemanggil yang
benar menghapusnya pun tetap dituduh.

### C8. `[sesi 2 — BARU]` container-resize hanya menangkap 5 bentuk pemakaian

**Akar masalah**: `periksa_wadah_geser` (`rules.cpp:1284-1298`) menganggap
referensi "dipakai" hanya bila bentuknya `r[...]`, `r->...`, `*r`, `&r`, atau
`return r`. Pembacaan nilai biasa dan pengiriman sebagai argumen **tidak
dianggap pemakaian** → dangling reference yang dibaca lolos.

**Bukti sesi 2** (keduanya false negative):

```cpp
std::vector<int> v = {1, 2, 3};
int& r = v[0];
v.push_back(4);      // r bisa menggantung
pakai(r);            // bentuk argumen  → LOLOS
int z = r;           // bentuk baca nilai → LOLOS
```
→ **0 pelanggaran** untuk keduanya. Padahal membaca referensi yang menggantung
(`z = r` menyiratkan deref implisit) sama berbahayanya dengan `*r`. Canary
`ref_geser.cpp` hanya menguji bentuk `return r` — bentuk lain tak tercover
(lanjutkan ke A4: aturan tanpa canary cukup).

### C9. `[sesi 2 — BARU]` null-deref hanya melacak inisialisasi null LOKAL literal

**Akar masalah**: `periksa_null` (`rules.cpp:980-994`) hanya mengumpulkan
variabel berpola `T* p = nullptr/NULL/0` di berkas yang sama. Dua sumber
null paling umum di kode nyata tidak terlacak sama sekali.

**Bukti sesi 2**:

```cpp
void param(int* p){ *p = 1; }          // deref parameter — LOLOS
int* balik(){ return nullptr; }
void dari_fungsi(){ int* q = balik(); *q = 1; }  // null dari return — LOLOS
```
→ hanya versi `int* p = nullptr; *p = 1;` lokal yang tertangkap. Parameter
fungsi yang bisa null (kontrak API hampir selalu begitu) dan nilai kembali
fungsi tidak pernah masuk radar. Dikombinasikan dengan C2 (penjaga lintas
fungsi), aturan null-deref hanya tepat sasaran pada kasus paling sederhana.

### C10. `[sesi 2]` Tabrakan nama fungsi lintas-berkas menipu indeks "ditransfer"

README §7b sudah mengakui indeks antar-fungsi bekerja berdasarkan nama, tapi
konsekuensi konkretnya belum terdokumentasi. **Bukti sesi 2**:

```cpp
// a.cpp
void proses(int* p) { free(p); }    // versi INI membebaskan
// b.cpp
void proses(int* p) { (void)p; }    // versi INI TIDAK membebaskan
void bocor() {
    int* x = (int*)malloc(64);
    proses(x);                      // proses LOKAL tidak free → bocor nyata
}
```

Indeks (`bangun_indeks`, definisi pertama menang) menyimpan `proses` versi
a.cpp (membebaskan) → `periksa_malloc_free` menyimpulkan `x` "ditransfer ke
fungsi yang membebaskan" → **`c-malloc-free` diam saja**. Kebetulan bocor
tetap ketahuan oleh `memory-leak-func` yang lokal-per-berkas — dua aturan
untuk masalah yang sama memberi jawaban **berlawanan** pada berkas yang sama.
Overload (`void f(int*)` / `void f(double*)`) dan method (`Foo::proses`)
tidak dibedakan sama sekali oleh indeks.

---

## D. SEDANG — Zona unsafe, penangguhan, config, CLI

### D1. "Wajib beralasan" / "wajib bertenggat" tidak ditegakkan [TERVERIFIKASI + KODE]

- Zona `TCPP_UNSAFE_BEGIN()` tanpa alasan → tidak ada pelanggaran; hanya
  teks "(TANPA ALASAN)" di `report` (`report.cpp:173-176`). README §3:
  *"Zona **wajib beralasan**"* — tidak ditegakkan.
- Penangguhan tanpa `reason` dan tanpa `until` → sah selamanya
  (`rules.cpp:76-89` tidak memvalidasi). README §4: *"Wajib ada **alasan**
  dan **tanggal kedaluwarsa**"* — tidak ditegakkan. Penangguhan abadi tanpa
  alasan = lubang permanen di gerbang.
- Validasi tanggal hanya leksikal (`core.hpp:121-124`): `until="2027-99-99"`
  diterima sebagai tanggal valid.

### D2. `TCPP_UNSAFE_BEGIN` lupa `END` melebar diam-diam ke EOF [TERVERIFIKASI]

Uji t14: 6 baris, BEGIN tanpa END → zona dianggap 87,5% berkas, **tanpa
peringatan apa pun** (`rules.cpp:2049-2058` menutup paksa tanpa message).
Satu END yang terlupa = seluruh sisa berkas kebal aturan. Harus ada
pelanggaran/peringatan eksplisit.

### D3. Penangguhan hanya baris sama / baris berikutnya [TERVERIFIKASI]

- Komentar `// tcpp:suppress(...)` 2+ baris di atas pelanggaran → tidak
  berpengaruh (uji t21). Hanya `s.line == line || s.line + 1 == line`
  (`rules.cpp:2113, 2178`).
- Komentar **blok** `/* tcpp:suppress(...) */` tidak didukung sama sekali
  (uji t15; `parse_suppressions` hanya `TokKind::LineComment`,
  `rules.cpp:53`).
- Tidak ada bentuk blok (`suppress-begin`/`suppress-end`) untuk area.

### D4. Zona tidak dihitung dalam statistik penangguhan [TERVERIFIKASI sesi 2]

Pelanggaran yang dilepas karena berada di zona unsafe (`rules.cpp:2103,
2168`) di-`continue` **tanpa** menginkrementasi `scan.suppressed` — hanya
penangguhan komentar yang terhitung. Pemakaian zona jadi tidak terlihat di
ringkasan, hanya di `report`.

**Bukti sesi 2**: berkas dengan `new`/`delete` di dalam zona → ringkasan
menampilkan "0 pelanggaran" tanpa jejak bahwa 2 pelanggaran dilepas lewat
zona. Transparansi "berapa yang ditangguhkan dan kenapa" tidak utuh:
pelanggaran yang dilepas zona **hilang tanpa hitungan**, berbeda dengan
penangguhan komentar yang dihitung ("i N pelanggaran ditangguhkan").

### D5. `--json report` menghasilkan keluaran campur (JSON invalid) [TERVERIFIKASI]

`main.cpp:250-251`: laporan teks dicetak lebih dulu, lalu array JSON —
output gabungan tidak bisa diparsing mesin. JSON juga: tanpa totals/zona/
penangguhan/rasio, tanpa versi skema, `fix` kosong untuk 7 aturan baru
(usul_konkret tidak lengkap), dan karakter kontrol selain `\n`/`\t` tidak
di-escape (`report.cpp:203-212`).

### D6. `--exclude` cocok substring → over-exclude [TERVERIFIKASI]

`dicecualikan` (`main.cpp:40-46`) memakai `jalur.find(pola)`: pola
`build/` juga mengecualikan `mybuild/`, `databuild/`, dsb. Uji: mengecualikan
`build/` membuat `mybuild/` ikut hilang → "berkas/folder tidak ditemukan".
Butuh pencocokan path-anchored/glob, bukan substring bebas.

### D7. Parser config rapuh [TERVERIFIKASI + KODE]

- `#` di dalam nilai memotong nilai (`config.cpp:183-184`): pesan
  `"bahaya #C tanpa batas"` terpotong jadi `"bahaya"` (uji t19).
- Kunci tak dikenal = **hard error** exit 2 (`config.cpp:206, 227`) —
  forward-incompatible: config untuk versi masa depan merontokkan alat.
- Tidak ada string multi-baris, array TOML asli, atau nested table selain
  `[[ban]]`/`[[exclude]]`.
- Nilai `allow_inside` selain `false/no/off` diam-diam jadi `true`
  (`config.cpp:190-192`) — typo tidak ditolak.

### D8. `tcpp.toml` otomatis dimuat relatif CWD [TERVERIFIKASI]

`main.cpp:159`: `fs::exists("tcpp.toml")` — hanya CWD. Menjalankan `tcpp`
dari subdirektori proyek = aturan berbeda diam-diam (19 vs 20 aturan,
terbukti di A2). Tidak ada discovery naik-ke-akar-repo, tidak ada peringatan
berkas config yang dipakai/tidak dipakai.

### D9. Anggaran unsafe: tanpa gigi, tanpa granularitas [KODE]

- Default hanya lapor; baru menghentikan dengan `--strict-budget` DAN hanya
  saat mode `gate` (`main.cpp:256`).
- Rasio dihitung **global lintas semua berkas** (`main.cpp:239-247`) — satu
  berkas besar ber-zona mengencerkan rasio proyek kecil; sebaliknya berkas
  kecil dengan satu zona mudah "melewat anggaran" (uji t13: 60%).
- Tidak ada anggaran per-direktori/berkas.

### D10. Satpam yang gagal membaca satu berkas mematikan seluruh scan [KODE]

`main.cpp:207-211`: satu berkas tidak bisa dibaca → exit 2 untuk seluruh
run. Seharusnya: laporkan, lewati, lanjutkan (kecuali mode ketat).

### D11. Tidak ada mode baseline/diff — penghambat adopsi [KODE]

Untuk kode legacy, violations lama langsung memblokir gate; satu-satunya
jalan adalah suppress baris-per-baris (lihat D3 — rapuh). Tidak ada:
`--baseline FILE`, "hanya pelanggaran baru", per-file severity, atau
incremental (hanya berkas berubah). Ini kebutuhan #1 alat gate di proyek
nyata.

### D12. Tanpa resolusi include / compile database [KODE]

`tcpp src/` hanya memindai berkas di set path — header di `include/` tidak
tercakup kecuali disebut eksplisit; tidak ada `compile_commands.json`, tidak
ada graff include. Macro/inline di header dianalisis tanpa konteksnya.

### D13. `[sesi 2 — BARU]` Config minim diam-diam MENGHAPUS semua aturan — gerbang terbuka

`load_config` (`config.cpp:121-231`) mulai dengan `c.bans` **kosong** dan
hanya mengisi dari bagian `[[ban]]` — tidak ada penggabungan (merge) dengan
aturan bawaan. Berkas config yang sah tetapi minim:

```toml
[policy]
action = warn-error
```

→ **"kebijakan: 0 aturan"** — kedua puluh aturan hilang, kode dengan
`new`/`delete` lolos dengan "0 pelanggaran", dan **tidak ada peringatan**.
Seorang pengguna yang membuat config minimal untuk mengubah satu hal
(misalnya hanya mode) tanpa sadar **membuka seluruh gerbang**.

README memang menulis config "menggantikan aturan bawaan sepenuhnya — salin
isinya dulu" — tapi: (a) ini jebakan usability yang berbahaya justru
untuk alat keamanan; (b) alat tidak memperingatkan saat 0 aturan termuat
(pada alat gerbang, "0 aturan aktif" hampir selalu := kesalahan, bukan
keputusan); (c) tidak ada cara menyatakan "aturan bawaan + perubahan ini"
(overlay/extends). Minimal: cetak peringatan besar bila hasil config 0
aturan, atau sediakan `extends = "default"`.

---

## E. RENDAH — Dokumentasi, arsitektur, lain-lain

### E1. Drift dokumentasi [TERVERIFIKASI]

- README §2 berjudul **"Enam aturan"** padahal tabelnya memuat 13 dan
  `tcpp.toml` punya **20**.
- README baris 234: "selftest.sh **26 tes**" vs baris 21/206: "**85 tes**".
- Bullet "Data race antar-thread…" **duplikat** (README baris 197-198 dan
  201-202).
- Penomoran bagian rusak: `## 8. Kualitas` → `## 9. Cara kerja` →
  `## 8. Berkembang` (dua "8"), dan butir "7. Uji-diri" muncul dua kali
  (baris 218 & 229).
- PLAN.md status masih "rencana final, **belum mulai eksekusi**".
- `tcpp --version` mencetak "tcpp 0.1 (**Fase 1**)" (`main.cpp:94`) —
  proyek sudah Fase 11.
- `--explain` hanya mengenal **13** dari 20 aturan (`report.cpp:257-297`) —
  7 aturan Fase 7/8 + iterator-invalidation tidak punya dokumentasi
  terintegrasi.
- README menyebut canary "19 rusak + 35 aman"; `canary/bersih/` kini berisi
  44 berkas — angka dokumen tidak ikut diperbarui.

### E2. selftest.sh memuat baris tes mati [TERVERIFIKASI]

`selftest.sh:219`: `"$TCPP" --color=always "$ROOT/canary/rusak/simple"` —
berkas `canary/rusak/simple` **tidak ada** (yang ada `bersih/simple.cpp`).
Dibungkus `if ... then :; fi` sehingga gagal tanpa suara. Tes kualitas
warna/pesan jadi tidak jujur (lulus palsu).

### E3. Quota 5+5+3 memaksakan monolit [KODE]

`src/rules.cpp` = **2.199 baris (63% kode alat)** dengan 18+ detektor,
utility terduplikasi, dan magic-string ID aturan tersebar di `config.cpp`,
`rules.cpp`, `report.cpp` — drift A2 dan E1 adalah produk langsung dari
ketiadaan single-source-of-truth. Quota adalah keputusan PLAN (#9) —
konsekuensinya nyata dan belum pernah dievaluasi ulang.

### E4. Batas lexer [KODE]

- `==`, `!=`, `&&`, `||`, `<<` dipecah jadi token tunggal (`lexer.cpp:170-182`
  hanya menggabungkan `::` dan `->`) — memaksa setiap detektor menambal
  sendiri (lihat `rules.cpp:843-854`); sumber bug pola berulang.
- BOM UTF-8 di awal berkas jadi 3 token Punct; tidak ada penanganan encoding.
- Kolom dihitung per karakter → tanda `^` meleset pada baris ber-tab.
- String tak ditutup berhenti di akhir baris (dapat diterima, tapi tak
  pernah dilaporkan sebagai error sintaks).

### E5. Portabilitas & infrastruktur [KODE]

- `localtime_r` (`core.hpp:115`) = POSIX; tidak ada dukungan MSVC/Windows.
- Tidak ada CI (GitHub Actions dsb.), tidak ada target install, tidak ada
  paket/distribusi; `build.sh` tanpa `-Werror`, tanpa build sanitasi untuk
  alatnya sendiri.
- Tidak ada fuzzing, tidak ada korpus proyek nyata (OSS), tidak ada
  benchmark performa yang dijaga — hanya canary internal.

### E6. Kelas bug yang di luar jangkauan (di luar scope, tapi perlu disadari) [KODE]

Integer overflow bertanda, data race/threading, format-string
(`printf(user_fmt)` — `sprintf` dilarang tapi `printf` tidak), off-by-one
loop, slicing, virtual-destructor, exception-safety (new lalu throw → bocor
di jalur exception tidak dimodelkan), `std::move` pada const, lifetime
lambda/`std::function`. README sudah jujur sebagian; daftar ini perlu
lengkap di dokumen agar harapan pengguna tidak mengambang.

---

## F. `[sesi 2]` Ketahanan alat & hal yang SUDAH benar (catatan seimbang)

Audit hanya menyebut kekurangan, padahal beberapa aspek TCPP bekerja baik
dan layak dipertahankan — sekaligus menegaskan bahwa masalah-masalah di
atas bukan masalah "alatnya rapuh", melainkan logika detektor:

**Ketahanan (tidak crash, exit code masuk akal)** — semua diuji langsung:

| Input ekstrem | Hasil |
|---|---|
| Berkas kosong | exit 0, bersih |
| Kurung/siku tak seimbang (`(((1+2);`, `if (true {`) | exit 0, tanpa crash |
| Berkas biner (byte `\x00\xff` acak) | dipindai sebagai teks, tanpa crash |
| Komentar blok `/*` tak pernah ditutup | exit 0 |
| String tak ditutup | berhenti di akhir baris, exit 0 |
| Nesting `{}` 2000 tingkat | exit 0 |
| Satu baris 500 KB | exit 0 |
| Config rusak (`[[ban` tanpa tutup) | exit 2 + pesan per-baris yang jelas |

**Perilaku yang benar terverifikasi:**

- **use-after-move parsial per-anggota** bekerja: `std::move(r.name)` lalu
  baca `r.uri` → TIDAK dituduh; baca `r.name` → tertangkap. (Issue #3/5B
  Fase 10 terbukti masih hold.)
- **Pencocokan ID penangguhan** bekerja: `tcpp:suppress(raw-new-delete, …)`
  hanya meredam `raw-new-delete`; aturan lain di baris sama tetap aktif.
- **Klaim uji-diri hold**: `tcpp src include` → 0 pelanggaran pada 10
  berkas dirinya sendiri.
- **`--strict-budget`** bekerja: exit 1 saat rasio lewat anggaran (dengan
  bendera), exit 0 tanpanya.
- **Mode** bekerja konsisten: `--warn-only` → 0, `--gate` → 1,
  `warn-error` (config penuh) → 1.
- **Penjaga null bentuk `if (p)`, `p != nullptr`, `!p`, penjaga anggota
  `if (d.mu)`** semuanya dikenali (operator `!=`/`==` yang terpecah
  ditangani khusus di `rules.cpp:843-854, 1034`).
- **Ternary `it == end() ? nullptr : &it->second`** tidak memicu
  dangling-return palsu.
- **Array 2D anggota struct** (`m.grid[5][0]` dari `int grid[3][4]`)
  tertangkap — walau lewat mekanisme rapuh (nama anggota dibaca sebagai
  variabel lokal; lihat B7/C10 untuk kerentanannya).

Kesimpulan sesi 2: fondasi (lexer, CLI, exit code, robustness) kuat;
yang bobrok adalah **logika beberapa detektor** dan **ketiadaan tes**
untuk aturan-aturan baru — konsisten dengan temuan A1–A4.

---

## G. Rekomendasi prioritas

| Prioritas | Tindakan | Menutup temuan |
|---|---|---|
| **P0 (minggu ini)** | Perbaiki `kumpulkan_bebaskan` untuk `delete p;`/`delete[] p;` — **WAJIB sekalian** pemeriksaan penjaga/`p = nullptr`/cabang eksklusif di `periksa_double_free` (B6 aktif begitu A1 tambal); tambah canary rusak+bersih untuk delete-ganda, use-after-free, new/delete seimbang | A1, B6, A4 |
| **P0** | Sinkronkan `default_config()` ↔ `tcpp.toml` (single source of truth + tes jumlah/ID aturan); perbaiki `angka_dari` untuk hex/binary (`std::stoull(s, nullptr, 0)`) | A2, C1 |
| **P0** | `[sesi 2]` Tambah `"union"` ke `wilayah_tipe` (satu kata, FP langsung hilang untuk SEMUA kode ber-union) + canary baca-anggota-dulu | B8 |
| **P1** | Tambah canary + selftest untuk 7 aturan tanpa tes; mekanis: aturan tanpa canary = gagal build | A4, C8 |
| **P1** | Perbaiki FP: iterator re-acquire, static local, `#if 0`, macro lanjutan, dedupe lintas-aturan | B1-B5 |
| **P1** | `[sesi 2]` Perbaiki factory-blindness: fungsi pengalokasi (indeks `pengalokasi` sudah ada!) jangan dituduh `memory-leak-func`; pertimbangkan hal yang sama untuk `c-malloc-free` | C7 |
| **P1** | Performa: pre-compute peta nama, batasi pencarian ke badan fungsi, cache lex | A3 |
| **P2** | `[sesi 2]` Peringatan keras bila hasil config = 0 aturan; pertimbangkan overlay `extends = "default"` | D13 |
| **P2** | `[sesi 2]` container-resize: hitung baca nilai (`x = r`) & argumen (`f(r)`) sebagai pemakaian; null-deref: perluas ke parameter/hasil-fungsi (butuh heuristik kontrak — minimal dokumentasikan batasnya) | C8, C9 |
| **P2** | `[sesi 2]` Indeks antar-fungsi: catat berkas asal per definisi + bedakan overload/method; jangan biarkan "ditransfer" lintas-nama-saja | C10 |
| **P2** | Tegakkan "wajib alasan/tenggat"; peringatan END lupa ditutup; suppress blok-comment + rentang baris; baseline/diff mode; `--exclude` path-anchored; JSON utuh + report tidak campur; hitung zona dalam statistik suppressed | D1-D6, D11, D4 |
| **P2** | Perbaiki parser config (escape `#`, toleran kunci baru); config discovery naik-ke-root | D7, D8 |
| **P3** | Sinkronkan README/PLAN/--explain/--version; hapus tes mati; evaluasi quota berkas; CI + fuzzing corpus | E1-E5 |

---

## Lampiran — Resep reproduksi uji

Semua uji dijalankan dengan `./tcpp --no-color <berkas>` (Clang 21, Termux).
Kasus kunci **sesi 1**:

```text
A1/t11  new+delete seimbang        → memory-leak-func FP   "dialokasi tidak pernah dibebaskan"
A1/t12  delete p; delete p;        → double-free LOLOS
A1/t23  delete p; *p = 1;          → use-after-free LOLOS
A2      canary reinterpret tanpa   → "19 aturan (bawaan)", 0 pelanggaran
        tcpp.toml di CWD
A3      2.400 baris = 0,18 s;      → 24.000 baris = 17,5 s
        24.000 baris               → 10× input, 97× waktu
B1      auto it=v.begin();         → iterator-invalidation FP pada *it
        v.push_back(); it=v.begin();
B2      static int x; return &x;   → stack-address-escape FP
B3      #if 0 new int #endif       → 3 pelanggaran (termasuk memory-leak-func)
B4      #define ... \ new int(5)   → raw-new-delete FP baris lanjutan
B5      char a[3]; a[5]=1;         → raw-c-array + buffer-overflow-static (dobel)
C1      char a[0x10]; a[0x15]=1;   → LOLOS (0x15 → 0)
C2      if(p) di fungsi lain       → null-deref LOLOS di fungsi ini
C3      member p = new int(5)      → tidak terlacak memori
D2      BEGIN tanpa END            → zona 87,5% berkas, tanpa peringatan
D3      suppress 2 baris di atas   → tidak berpengaruh
D5      tcpp --json report         → teks + JSON campur (invalid)
D6      --exclude build/           → mybuild/ ikut terkecualikan
D7      message = "bahaya #C ..."  → pesan terpotong "bahaya"
```

Kasus kunci **sesi 2** (semua berkas uji ada di folder kerja terpisah,
dijalankan terhadap build `./tcpp` repo):

```text
B6      delete(p); p=nullptr;      → double-free FP @ if(p) delete(p)
        if(p) delete(p);
C4      assert(p!=nullptr); *p=5;  → 0 pelanggaran (NDEBUG → crash release)
C6      using IntPtr=int*;         → use-after-free via alias LOLOS
        delete p; *p=99;
C7      int* buat(){int* q=new     → memory-leak-func FP pada factory
        int(42); return q;}
C8      int& r=v[0]; push_back;    → pakai(r) LOLOS
        pakai(r); / int z=r;       → (hanya "return r" yang ditangkap)
C9      void f(int* p){*p=1;}      → LOLOS (parameter & hasil-fungsi)
        int* q=balik(); *q=1;      → LOLOS (balik() return nullptr)
C10     proses() free di a.cpp,    → c-malloc-free diam (indeks tertukar);
        no-free di b.cpp + bocor      hanya memory-leak-func lokal yang lolos
D4      new/delete dalam zona      → "0 pelanggaran", tanpa hitungan suppressed
D13     config [policy]-saja       → "kebijakan: 0 aturan", 0 pelanggaran,
                                      tanpa peringatan
F       file kosong/biner/kurang   → semua exit 0/2 bersih, TANPA crash
        kurung/nesting 2000/baris
        500KB/config rusak
F       um1.cpp std::move(r.name)  → r.uri TIDAK dituduh, r.name tertangkap
        lalu baca r.uri & r.name      (use-after-move parsial BENAR)
F       suppress(raw-new-delete)   → hanya aturan itu yang meredam (BENAR)
F       tcpp src include           → 0 pelanggaran (uji-diri hold)
B8      union U{int i;float f;};   → uninitialized-use FP pada u->i
        return u->i;                  DAN pada NAMA FUNGSI (kaskade)
```

*Audit sesi 1 + sesi 2 dilakukan oleh agent pada 23–24 Desember 2026.
Seluruh temuan di atas adalah berkas uji nyata yang dijalankan terhadap
build `./tcpp` repo, bukan asumsi teoretis. Nomor baris `rules.cpp`/
`config.cpp`/`main.cpp`/`report.cpp` mengacu pada kondisi sumber per
tanggal audit.*