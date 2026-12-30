// Bande d'enregistrement : des commandes et leurs arguments, a la suite en memoire, rejouables dans l'ordre.
#pragma once
#include <cstddef>
#include <cstring>
#include <new>
#include <vector>

class Tape {
public:
    using Byte = unsigned char;
    using Play = void (*)(const Byte*);
    void clear() { used_ = commands_ = 0; overflow_ = false; }
    bool overflow() const { return overflow_; }
    size_t commands() const { return commands_; }

    template <class T>
    void put(Play play, const T& value, const void* extra = nullptr, size_t extra_bytes = 0) {
        const size_t payload = padded(sizeof(T)), bytes = sizeof(Header) + payload + padded(extra_bytes);
        if (overflow_ || used_ + bytes > LIMIT) { overflow_ = true; return; }
        if (used_ + bytes > data_.size()) data_.resize(data_.size() * 2 > used_ + bytes ? data_.size() * 2 : used_ + bytes);
        Byte* at = data_.data() + used_;
        new (at) Header{play, bytes};
        new (at + sizeof(Header)) T(value);
        if (extra_bytes) std::memcpy(at + sizeof(Header) + payload, extra, extra_bytes);
        used_ += bytes;
        ++commands_;
    }
    // Tableau copie a la suite d'arguments de type T.
    template <class T> static const Byte* extra_of(const Byte* p) { return p + padded(sizeof(T)); }

    void play() const {
        for (size_t at = 0; at < used_;) {
            const auto& header = *reinterpret_cast<const Header*>(data_.data() + at);
            header.play(data_.data() + at + sizeof(Header));
            at += header.bytes;
        }
    }
private:
    struct Header { Play play; size_t bytes; };
    static constexpr size_t LIMIT = 256u << 20;
    static constexpr size_t padded(size_t n) { return (n + 7) & ~size_t(7); }
    std::vector<Byte> data_ = std::vector<Byte>(8u << 20);
    size_t used_ = 0, commands_ = 0;
    bool overflow_ = false;
};
