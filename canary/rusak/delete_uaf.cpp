int main() {
    int* p = new int(5);
    delete p;
    *p = 1;   // use-after-free nyata
    return 0;
}