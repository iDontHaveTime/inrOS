#include "../boot-params/boot-params.h"
#include "../boot-params/memory-map.h"

extern "C" [[noreturn]] void _start(boot_params* params) {
    for(;;);
}
