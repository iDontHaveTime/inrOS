#ifndef X86_MSR_H
#define X86_MSR_H

#include <stdint.h>

namespace x86::msr {

inline uint64_t rdmsr(uint32_t msr) {
    uint32_t lo;
    uint32_t hi;

    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));

    return ((uint64_t)hi << 32) | lo;
}

inline void wrmsr(uint32_t msr, uint64_t value) {
    uint32_t lo = (uint32_t)value;
    uint32_t hi = (uint32_t)(value >> 32);

    asm volatile("wrmsr" : : "c"(msr), "a"(lo), "d"(hi) : "memory");
}

template<uint32_t Index>
struct MSRReg {
    static void write(uint64_t value) {
        wrmsr(Index, value);
    }

    static uint64_t read() {
        return rdmsr(Index);
    }
};

constexpr MSRReg<0xC0000080> EFER;

} // namespace x86::msr

#endif // X86_MSR_H
