#include <kgraphics/KGraphics.h>
#include <kgraphics/KText.h>

#include "font8x8_basic.h"

KText& KText::put(char c) {
    if(c == '\n') {
        newline();
    }
    else if(c == '\r') {
        carriageret();
    }
    else {
        if(curCol_ == columns_) newline();

        if((unsigned char)c > 0x7F) {
            c = '?';
        }

        unsigned x = curCol_ * 8;
        unsigned y = curLine_ * 8;

        for(unsigned i = 0; i < 8; i++) {
            uint8_t line = font8x8_basic[(unsigned char)c][i];
            for(unsigned j = 0; j < 8; j++) {
                if(line & 1) graphics_.put_pixel(x + j, y + i, r_, g_, b_);
                line >>= 1;
            }
        }

        curCol_++;
    }

    return *this;
}

KText& KText::operator<<(short n) {
    return *this << (long long)n;
}

KText& KText::operator<<(unsigned short n) {
    return *this << (unsigned long long)n;
}

KText& KText::operator<<(int n) {
    return *this << (long long)n;
}

KText& KText::operator<<(unsigned n) {
    return *this << (unsigned long long)n;
}

KText& KText::operator<<(long n) {
    return *this << (long long)n;
}

KText& KText::operator<<(unsigned long n) {
    return *this << (unsigned long long)n;
}

KText& KText::operator<<(long long n) {
    if(n < 0) {
        n = -n;
        put('-');
    }
    return *this << (unsigned long long)n;
}

static const char* lowercase_numbers = "0123456789abcdef";
static const char* uppercase_numbers = "0123456789ABCDEF";

KText& KText::operator<<(unsigned long long n) {
    if(!n) {
        return put('0');
    }

    char buff[32];

    char* p = buff + (sizeof(buff) - 1);

    while(n) {
        *p-- = lowercase_numbers[n % 10];
        n /= 10;
    }

    return write(p + 1, (buff + sizeof(buff)) - (p + 1));
}

static inline void shared_hex_impl(void* val, size_t bytes, char* buff,
                                   bool upper) {
    const char* numbers = upper ? uppercase_numbers : lowercase_numbers;
    char* ptr = buff + (bytes * 2 - 1);
    unsigned char* n = (unsigned char*)val;

    while(bytes--) {
        *ptr-- = numbers[*n & 0xF];
        *ptr-- = numbers[(*n >> 4) & 0xF];
        n++;
    }
}

template<>
KText& KText::print_hex(uint8_t n, bool upper, bool prefix) {
    if(prefix) write("0x", 2);
    char buff[2];
    shared_hex_impl(&n, 1, buff, upper);
    return write(buff, 2);
}

template<>
KText& KText::print_hex(uint16_t n, bool upper, bool prefix) {
    if(prefix) write("0x", 2);
    char buff[4];
    shared_hex_impl(&n, 2, buff, upper);
    return write(buff, 4);
}

template<>
KText& KText::print_hex(uint32_t n, bool upper, bool prefix) {
    if(prefix) write("0x", 2);
    char buff[8];
    shared_hex_impl(&n, 4, buff, upper);
    return write(buff, 8);
}

template<>
KText& KText::print_hex(uint64_t n, bool upper, bool prefix) {
    if(prefix) write("0x", 2);
    char buff[16];
    shared_hex_impl(&n, 8, buff, upper);
    return write(buff, 16);
}
