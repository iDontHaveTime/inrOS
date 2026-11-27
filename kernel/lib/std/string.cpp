#include <std/string.h>

extern "C" size_t strlen(const char* s) {
    size_t i = 0;
    while(s[i] != '\0') {
        i++;
    }
    return i;
}

extern "C" void* memmove(void* dest, const void* src, size_t n) {
    char* d = (char*)dest;
    const char* s = (const char*)src;

    if(d < s) {
        while(n--) *d++ = *s++;
        return dest;
    }

    const char* b_s = s + (n - 1);
    char* b_d = d + (n - 1);
    while(n--) *b_d-- = *b_s--;

    return dest;
}

extern "C" void* memset(void* dest, int c, size_t n) {
    char* d = (char*)dest;

    while(n--) {
        *d++ = (unsigned char)c;
    }

    return dest;
}
