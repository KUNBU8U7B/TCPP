#include <cstdio>
struct Node { int nilai; Node* next; };
int jumlah(Node* p) {
    if (p && p->next) return p->nilai + p->next->nilai;   // dicek null dulu
    return 0;
}
int main() { Node a{1, nullptr}; return jumlah(&a); }
