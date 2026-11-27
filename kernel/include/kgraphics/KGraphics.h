#ifndef KGRAPHICS_KGRAPHICS_H
#define KGRAPHICS_KGRAPHICS_H

#include <std/string.h>
#include <stddef.h>
#include <stdint.h>

class KGraphics {
    char* framebuffer_ = nullptr;
    size_t framebuffer_size_{};
    uint32_t width_{}, height_{}, ppsl_{};
    uint8_t red_off_{}, green_off_{}, blue_off_{};

public:
    KGraphics() = default;

    KGraphics(char* fb, size_t fbs, uint32_t w, uint32_t h, uint32_t ppsl,
              uint8_t roff, uint8_t goff, uint8_t boff) :
        framebuffer_(fb),
        framebuffer_size_(fbs),
        width_(w),
        height_(h),
        ppsl_(ppsl),
        red_off_(roff),
        green_off_(goff),
        blue_off_(boff) {}

    bool has_graphics() const {
        return framebuffer_ != nullptr;
    }

    unsigned get_width() const {
        return width_;
    }

    unsigned get_height() const {
        return height_;
    }

    uint32_t get_pixel(uint8_t r, uint8_t g, uint8_t b) const {
        uint32_t p = 0;

        p |= (uint32_t(r) << red_off_) | (uint32_t(g) << green_off_) |
             (uint32_t(b) << blue_off_);

        return p;
    }

    void put_pixel(unsigned x, unsigned y, uint8_t r, uint8_t g, uint8_t b) {
        if(has_graphics()) {
            uint32_t pixel = get_pixel(r, g, b);
            *((uint32_t*)(framebuffer_ + 4 * ppsl_ * y + 4 * x)) = pixel;
        }
    }

    void fill_pixels(unsigned x, unsigned y, unsigned w, unsigned h, uint8_t r,
                     uint8_t g, uint8_t b) {
        if(has_graphics()) {
            uint32_t pixel = get_pixel(r, g, b);

            for(unsigned i = 0; i < w; i++) {
                for(unsigned j = 0; j < h; j++) {
                    *((uint32_t*)(framebuffer_ + 4 * ppsl_ * (y + j) +
                                  4 * (x + i))) = pixel;
                }
            }
        }
    }

    void clear_screen(uint8_t r, uint8_t g, uint8_t b) {
        fill_pixels(0, 0, width_, height_, r, g, b);
    }

    size_t get_framebuffer_size() const {
        return framebuffer_size_;
    }

    void scroll(unsigned lines, uint8_t r = 0, uint8_t g = 0, uint8_t b = 0) {
        if(!has_graphics()) return;

        if(lines >= get_height()) {
            clear_screen(r, g, b);
        }
        else if(!lines) return;

        uint32_t* fbAddr = (uint32_t*)framebuffer_;
        uint32_t* copyFrom = fbAddr + ppsl_ * lines;

        memmove(fbAddr, copyFrom, framebuffer_size_ - ppsl_ * lines);
        fill_pixels(0, get_height() - lines, get_width(), lines, r, g, b);
    }
};

extern KGraphics global_graphics;

#endif // KGRAPHICS_KGRAPHICS_H
