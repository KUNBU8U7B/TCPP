union U { int i; float f; };
int baca(U* u) {
    return u->i;     // sah selama i anggota aktif — tidak boleh uninitialized-use
}