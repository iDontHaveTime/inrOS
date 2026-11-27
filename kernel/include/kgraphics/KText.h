#ifndef KGRAPHICS_KTEXT_H
#define KGRAPHICS_KTEXT_H

#include <kgraphics/KGraphics.h>
#include <std/string.h>

class KText {
    KGraphics& graphics_;
    unsigned lines_, columns_, curLine_, curCol_;
    uint8_t r_, g_, b_;

public:
    KText(KGraphics& graphics) :
        graphics_(graphics),
        lines_(graphics.get_height() / 8),
        columns_(graphics.get_width() / 8),
        curLine_(0),
        curCol_(0),
        r_(0xFF),
        g_(0xFF),
        b_(0xFF) {}

    void newline() {
        carriageret();
        if(curLine_ < lines_) curLine_++;
        else graphics_.scroll(8);
    }

    void carriageret() {
        curCol_ = 0;
    }

    KText& put(char c);

    KText& write(const char* str, size_t n) {
        const char* it = str;
        const char* end = str + n;

        for(; it != end; it++) {
            put(*it);
        }

        return *this;
    }

    KText& set_color(uint8_t r, uint8_t g, uint8_t b) {
        r_ = r;
        g_ = g;
        b_ = b;
        return *this;
    }

    KText& operator<<(signed char) = delete;
    KText& operator<<(unsigned char) = delete;

    KText& operator<<(char c) {
        return put(c);
    }

    KText& operator<<(const char* s) {
        return write(s, strlen(s));
    }

    KText& operator<<(short);
    KText& operator<<(unsigned short);

    KText& operator<<(int);
    KText& operator<<(unsigned);

    KText& operator<<(long);
    KText& operator<<(unsigned long);

    KText& operator<<(long long);
    KText& operator<<(unsigned long long);

    template<typename T>
    KText& print_hex(T n, bool upper = false, bool prefix = false) = delete;

    template<>
    KText& print_hex(uint8_t n, bool upper, bool prefix);

    template<>
    KText& print_hex(uint16_t n, bool upper, bool prefix);

    template<>
    KText& print_hex(uint32_t n, bool upper, bool prefix);

    template<>
    KText& print_hex(uint64_t n, bool upper, bool prefix);

    KText& operator<<(const void* ptr) {
        return print_hex(uintptr_t(ptr), false, true);
    }
};

KText& kout();

#endif // KGRAPHICS_KTEXT_H
