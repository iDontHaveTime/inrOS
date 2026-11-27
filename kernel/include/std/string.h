#ifndef STD_STRING_H
#define STD_STRING_H

#include <stddef.h>

extern "C" size_t strlen(const char* s);
extern "C" void* memmove(void* dest, const void* src, size_t n);
extern "C" void* memset(void* dest, int c, size_t n);

#endif // STD_STRING_H
