
#pragma once
#include <string>
#include <cctype>
// ------------------------------
// Utility: case-insensitive hasher & equal_to (case-preserving keys)
// ------------------------------
struct CiHash {
    // Fowler–Noll–Vo 1a 64-bit over lowercased bytes (simple, stable)
    size_t operator()(const std::string& s) const noexcept {
        const uint64_t FNV_OFFSET = 1469598103934665603ULL;
        const uint64_t FNV_PRIME  = 1099511628211ULL;
        uint64_t h = FNV_OFFSET;
        for (unsigned char ch : s) {
            unsigned char lo = static_cast<unsigned char>(std::tolower(ch));
            h ^= lo;
            h *= FNV_PRIME;
        }
        return static_cast<size_t>(h);
    }
};

struct CiEq {
    bool operator()(const std::string& a, const std::string& b) const noexcept {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(a[i])) !=
                std::tolower(static_cast<unsigned char>(b[i]))) return false;
        }
        return true;
    }
};
