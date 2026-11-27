#ifndef STD_UTILS_H
#define STD_UTILS_H

namespace util {

template<class InputIt, class Func>
constexpr void for_each(InputIt first, InputIt last, Func f) {
    while(first != last) {
        f(*first);
        ++first;
    }
}

template<typename T>
constexpr T min(T a, T b) {
    return a > b ? b : a;
}

template<typename T>
constexpr T max(T a, T b) {
    return a > b ? a : b;
}

template<typename T>
constexpr T align_up(T val, T align) {
    return (val + (align - 1)) & ~(align - 1);
}

template<typename T>
constexpr T align_down(T val, T align) {
    return val & ~(align - 1);
}

} // namespace util

#endif // STD_UTILS_H
