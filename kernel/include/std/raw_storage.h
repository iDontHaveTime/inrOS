#ifndef STD_RAW_STORAGE_H
#define STD_RAW_STORAGE_H

namespace util {

template<typename T>
struct raw_storage {
    alignas(T) unsigned char storage[sizeof(T)];
    template<typename... Args>
    void init(Args&&... args) {
        new(storage) T(static_cast<T&&>(args)...);
    }

    void deinit() {
        as_ptr()->~T();
    }

    T* as_ptr() {
        return (T*)storage;
    }
};

} // namespace util

#endif // STD_RAW_STORAGE_H
