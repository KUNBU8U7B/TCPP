int* f() { static int x = 5; return &x; }   // aman — static hidup sepanjang program
int main() { return f() ? 1 : 0; }