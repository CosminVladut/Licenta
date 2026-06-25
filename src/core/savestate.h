#pragma once

#include <cstring>
#include <vector>

#include "common.h"

struct StateOut {
    std::vector<u8> buf;
    void bytes(const void* p, size_t n) {
        const u8* b = static_cast<const u8*>(p);
        buf.insert(buf.end(), b, b + n);
    }
    template <class T>
    void put(const T& v) {
        bytes(&v, sizeof(T));
    }
};

struct StateIn {
    const u8* data;
    size_t size;
    size_t pos = 0;
    bool ok = true;
    void bytes(void* p, size_t n) {
        if(pos + n <= size) {
            std::memcpy(p, data + pos, n);
            pos += n;
        } else {
            ok = false;
        }
    }
    template <class T>
    void get(T& v) {
        bytes(&v, sizeof(T));
    }
};
