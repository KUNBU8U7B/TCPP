#!/usr/bin/env bash
# selftest.sh — pembuktian tcpp bekerja:
#   1) deteksi pelanggaran (canary rusak)  2) anti salah tuduh (canary bersih)
#   3) zona unsafe berbentuk atribut       4) Makefile berhenti sebelum compile
#   5) perintah report & flags
set -u

ROOT="$(cd "$(dirname "$0")" && pwd)"
TCPP="$ROOT/tcpp"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

lulus=0
gagal=0

ok()  { echo "  PASS  $1"; lulus=$((lulus + 1)); }
bad() { echo "  FAIL  $1"; gagal=$((gagal + 1)); }

harapkan_pelanggaran() {   # berkas, aturan, baris
    local f="$1" rule="$2" baris="$3" out rc
    out="$("$TCPP" "$f" 2>&1)"
    rc=$?
    if [ "$rc" -ne 1 ]; then
        bad "$(basename "$f") seharusnya keluar kode 1 (dapat $rc)"
        printf '%s\n' "$out" | sed 's/^/        /'
        return
    fi
    if ! printf '%s' "$out" | grep -q "\[$rule\]"; then
        bad "$(basename "$f") seharusnya memicu aturan $rule"
        return
    fi
    if ! printf '%s' "$out" | grep -q ":$baris"; then
        bad "$(basename "$f") seharusnya menunjuk baris $baris"
        return
    fi
    ok "$(basename "$f") -> $rule @ baris $baris"
}

harapkan_bersih() {
    local f="$1" out rc
    out="$("$TCPP" "$f" 2>&1)"
    rc=$?
    if [ "$rc" -ne 0 ]; then
        bad "$(basename "$f") seharusnya bersih (kode $rc)"
        printf '%s\n' "$out" | sed 's/^/        /'
        return
    fi
    if printf '%s' "$out" | grep -q "PELANGGARAN"; then
        bad "$(basename "$f") tidak boleh ada PELANGGARAN"
        return
    fi
    ok "$(basename "$f") bersih"
}

echo "== 1. Deteksi pelanggaran (canary rusak) =="
harapkan_pelanggaran "$ROOT/canary/rusak/new_delete.cpp" raw-new-delete 5
harapkan_pelanggaran "$ROOT/canary/rusak/new_delete.cpp" raw-new-delete 8
harapkan_pelanggaran "$ROOT/canary/rusak/strcpy.cpp" dangerous-c-functions 8
harapkan_pelanggaran "$ROOT/canary/rusak/reinterpret.cpp" reinterpret-cast 7
harapkan_pelanggaran "$ROOT/canary/rusak/malloc_free.cpp" c-malloc-free 6
harapkan_pelanggaran "$ROOT/canary/rusak/malloc_dobel.cpp" c-malloc-free 7
harapkan_pelanggaran "$ROOT/canary/rusak/malloc_setelah.cpp" c-malloc-free 8
harapkan_pelanggaran "$ROOT/canary/rusak/c_array.cpp" raw-c-array 7
harapkan_pelanggaran "$ROOT/canary/rusak/array_indeks.cpp" raw-c-array 7
harapkan_pelanggaran "$ROOT/canary/rusak/array_lewat.cpp" raw-c-array 10
harapkan_pelanggaran "$ROOT/canary/rusak/union.cpp" union 11
harapkan_pelanggaran "$ROOT/canary/rusak/vector_oob.cpp" vector-bounds 7
harapkan_pelanggaran "$ROOT/canary/rusak/dangling_ref.cpp" dangling-return 4
harapkan_pelanggaran "$ROOT/canary/rusak/dangling_ptr.cpp" dangling-return 4
harapkan_pelanggaran "$ROOT/canary/rusak/uninit.cpp" uninitialized-use 6
harapkan_pelanggaran "$ROOT/canary/rusak/uninit_lokal.cpp" uninitialized-use 3
harapkan_pelanggaran "$ROOT/canary/rusak/dedupe_lintas_aturan.cpp" raw-c-array 1
harapkan_pelanggaran "$ROOT/canary/rusak/container_resize_baca.cpp" container-resize 7
harapkan_pelanggaran "$ROOT/canary/rusak/null_deref.cpp" null-deref 6
harapkan_pelanggaran "$ROOT/canary/rusak/copy_size.cpp" copy-size 7
harapkan_pelanggaran "$ROOT/canary/rusak/ref_geser.cpp" container-resize 8
harapkan_pelanggaran "$ROOT/canary/rusak/ptr_geser.cpp" container-resize 8
harapkan_pelanggaran "$ROOT/canary/rusak/pakai_setelah_pindah.cpp" use-after-move 8
harapkan_pelanggaran "$ROOT/canary/rusak/delete_double.cpp" double-free 4
harapkan_pelanggaran "$ROOT/canary/rusak/delete_uaf.cpp" use-after-free 6

echo "== 2. Anti salah tuduh (canary bersih) =="
for f in "$ROOT"/canary/bersih/*.cpp; do
    harapkan_bersih "$f"
done

echo "== 3. Zona unsafe berbentuk atribut (berkas sementara) =="
cat > "$WORK/atribut.cpp" <<'EOF'
#include <cstdio>
[[tcpp::unsafe("uji: kontrak biner vendor, akses bit wajib")]]
void uji() {
    float f = 3.5f;
    int* b = reinterpret_cast<int*>(&f);
    std::printf("%d\n", *b);
}
int main() { uji(); return 0; }
EOF
harapkan_bersih "$WORK/atribut.cpp"

echo "== 4. Integrasi: Makefile berhenti sebelum compile =="
cp "$ROOT/canary/rusak/new_delete.cpp" "$WORK/rusak.cpp"
cp "$ROOT/canary/bersih/simple.cpp"  "$WORK/bersih.cpp"
# Compiler untuk tes integrasi: ikuti build.sh (clang++ → g++ → c++)
if [ -n "${CXX:-}" ]; then
    CXX_UJI="$CXX"
elif command -v clang++ >/dev/null 2>&1; then
    CXX_UJI="clang++"
elif command -v g++ >/dev/null 2>&1; then
    CXX_UJI="g++"
else
    CXX_UJI="c++"
fi

cat > "$WORK/Makefile" <<EOF
TCPP   = $TCPP
RUSAK  = $WORK/rusak.cpp
BERSIH = $WORK/bersih.cpp
CXX    = $CXX_UJI

rusak:
	\$(TCPP) \$(RUSAK)
	\$(CXX) -O2 \$(RUSAK) -o $WORK/hasil_rusak

bersih:
	\$(TCPP) \$(BERSIH)
	\$(CXX) -O2 \$(BERSIH) -o $WORK/hasil_bersih
EOF

if make -s -C "$WORK" rusak >/dev/null 2>&1; then
    bad "make seharusnya BERHENTI saat ada pelanggaran"
else
    if [ -e "$WORK/hasil_rusak" ]; then
        bad "compiler seharusnya tidak dijalankan saat ada pelanggaran"
    else
        ok "make berhenti sebelum compile saat ada pelanggaran"
    fi
fi

if make -s -C "$WORK" bersih >/dev/null 2>&1; then
    ok "make lanjut compile saat bersih"
else
    bad "make seharusnya berhasil saat bersih"
fi

echo "== 5. tcpp report, flags, explain =="
"$TCPP" report "$ROOT/canary/bersih" >/dev/null 2>&1 && ok "tcpp report jalan" || bad "tcpp report gagal"
"$TCPP" flags               >/dev/null 2>&1 && ok "tcpp flags jalan"    || bad "tcpp flags gagal"
"$TCPP" --explain raw-new-delete >/dev/null 2>&1 && ok "tcpp --explain <aturan> jalan" || bad "tcpp --explain gagal"
"$TCPP" --explain                >/dev/null 2>&1 && ok "tcpp --explain (daftar) jalan" || bad "tcpp --explain daftar gagal"

echo "== 6. Tegakan anggaran unsafe (--strict-budget) =="
# zona.cpp sendirian: 4 baris unsafe dari 13 → rasio jauh di atas 2%
if "$TCPP" --strict-budget "$ROOT/canary/bersih/zona.cpp" >/dev/null 2>&1; then
    bad "--strict-budget seharusnya berhenti saat rasio melewati anggaran"
else
    ok "--strict-budget berhenti saat rasio melewati anggaran"
fi
# berkas tanpa zona → tetap lolos
"$TCPP" --strict-budget "$ROOT/canary/bersih/simple.cpp" >/dev/null 2>&1 \
    && ok "--strict-budget lolos saat tidak ada zona unsafe" \
    || bad "--strict-budget seharusnya lolos saat tidak ada zona"
# tanpa bendera itu, rasio besar pun hanya dilaporkan
"$TCPP" "$ROOT/canary/bersih" >/dev/null 2>&1 && ok "tanpa bendera, rasio hanya dilaporkan" \
    || bad "tanpa --strict-budget, berkas bersih seharusnya lolos"

echo "== 7. Uji-diri: tcpp pada kodenya sendiri (harus bersih) =="
out="$("$TCPP" "$ROOT/src" "$ROOT/include" 2>&1)"
if printf '%s' "$out" | grep -q "PELANGGARAN"; then
    bad "tcpp menuduh kodenya sendiri (salah tuduh pada kode C++20 yang baik)"
    printf '%s\n' "$out" | sed 's/^/        /'
else
    ok "tcpp bersih pada kodenya sendiri (10 berkas)"
fi

echo "== 8. Lintas-berkas (indeks antar-fungsi) =="
# memori dari fungsi pengalokasi di berkas lain, tidak pernah dibebaskan
if "$TCPP" "$ROOT/canary/lintas/rusak" >/dev/null 2>&1; then
    bad "memori dari fungsi pengalokasi (berkas lain) seharusnya ditangkap sebagai bocor"
else
    ok "bocor lintas-berkas tertangkap (fungsi pengalokasi di berkas lain)"
fi
# alokasi + pembebasan di berkas berbeda → seimbang
"$TCPP" "$ROOT/canary/lintas/aman" >/dev/null 2>&1 \
    && ok "alokasi & free lintas-berkas dinilai seimbang" \
    || bad "alokasi & free lintas-berkas seharusnya bersih"
# array dikirim ke fungsi yang TAHU ukurannya (parameter pointer + ukuran)
"$TCPP" "$ROOT/canary/lintas/ukuran" >/dev/null 2>&1 \
    && ok "array ke fungsi sadar-ukuran (lintas-berkas) bersih" \
    || bad "array ke fungsi sadar-ukuran seharusnya bersih"
# nama sama di berkas berbeda tidak boleh saling menuduh
"$TCPP" "$ROOT/canary/bersih" >/dev/null 2>&1 \
    && ok "nama sama di berkas berbeda tidak saling menuduh" \
    || bad "nama sama di berkas berbeda memicu tuduhan palsu"

echo "== 9. Pengecualian berkas/direktori (vendor/) =="
# tanpa --exclude: 3 pelanggaran (app:1 + vendor:2, dedupe lintas-aturan)
n_seluruh=$("$TCPP" "$ROOT/canary/exclude" 2>&1 | grep -cE "PELANGGARAN")
if [ "$n_seluruh" -eq 3 ]; then
    ok "tanpa --exclude: 3 pelanggaran (app + vendor)"
else
    bad "tanpa --exclude: harapan 3, dapat $n_seluruh"
fi
# dengan --exclude vendor/: 1 pelanggaran (hanya app, dedupe lintas-aturan)
n_eksklusif=$("$TCPP" --exclude vendor/ "$ROOT/canary/exclude" 2>&1 | grep -cE "PELANGGARAN")
if [ "$n_eksklusif" -eq 1 ]; then
    ok "--exclude vendor/: 1 pelanggaran (hanya app)"
else
    bad "--exclude vendor/: harapan 1, dapat $n_eksklusif"
fi
# output exclude tidak boleh menyebut vendor
if "$TCPP" --exclude vendor/ "$ROOT/canary/exclude" 2>&1 | grep -q vendor; then
    bad "--exclude vendor/ tampa menyebut vendor di output"
else
    ok "--exclude vendor/ tidak menyebut vendor dalam output"
fi

echo "== 10. Kualitas pesan (seperti Rust) =="
out="$("$TCPP" --no-color "$ROOT/canary/rusak/dangling_ref.cpp" 2>&1)"
printf '%s' "$out" | grep -q '\^\^\^\^' && ok "tanda ^ selebar token bermasalah" \
    || bad "tanda ^ belum selebar token"
printf '%s' "$out" | grep -q "perbaiki :" && ok "ada baris 'perbaiki' (solusi konkret)" \
    || bad "tidak ada baris 'perbaiki'"
# warna nyala hanya bila diminta
if "$TCPP" --color=always "$ROOT/canary/rusak/simple" >/dev/null 2>&1; then :; fi
warna="$("$TCPP" --color=always "$ROOT/canary/rusak/new_delete.cpp" 2>&1)"
printf '%s' "$warna" | grep -q $'\x1b\[1;31m' && ok "warna aktif dengan --color=always" \
    || bad "warna tidak aktif dengan --color=always"
polos="$("$TCPP" --no-color "$ROOT/canary/rusak/new_delete.cpp" 2>&1)"
printf '%s' "$polos" | grep -q $'\x1b' && bad "--no-color masih memuat kode warna" \
    || ok "--no-color bersih dari kode warna"
# keluaran JSON untuk editor/CI
js="$("$TCPP" --json "$ROOT/canary/rusak/array_lewat.cpp" 2>&1)"
[ "$(printf '%s' "$js" | head -1)" = "[" ] && ok "--json menghasilkan array JSON" \
    || bad "--json bukan array JSON"
printf '%s' "$js" | grep -q '"line":10' && ok "--json memuat baris & kolom" \
    || bad "--json tidak memuat lokasi"

echo
echo "hasil: $lulus lulus, $gagal gagal"
[ "$gagal" -eq 0 ] || exit 1