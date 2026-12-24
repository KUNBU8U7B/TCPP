#include <cstdio>
int main() {
    char buf[64];
    // Using sizeof with snprintf - should be clean
    snprintf(buf, sizeof(buf), "%s", "hello");
    snprintf(buf, sizeof buf, "%s", "hello");
    snprintf(buf, sizeof(buf) - 1, "%s", "hello");
    return 0;
}