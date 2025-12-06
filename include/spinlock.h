#pragma once
#include <atomic>
// For MSVC intrinsics (_mm_pause, __yield)
#if defined(_MSC_VER)
    #if defined(_M_X64) || defined(_M_IX86)
        #include <immintrin.h>  // _mm_pause
    #elif defined(_M_ARM64) || defined(_M_ARM)
        #include <intrin.h>     // __yield
    #endif
#endif

// ------------------------------
// Lightweight spinlock for per-time-series protection
// Cross-platform: Windows (MSVC) and Linux (GCC/Clang)
// ------------------------------
struct spinlock {
    std::atomic_flag flag = ATOMIC_FLAG_INIT;
    
    void lock() noexcept {
        while (flag.test_and_set(std::memory_order_acquire)) {
            // CPU pause/yield hint to reduce contention and power consumption
            #if defined(_MSC_VER)
                // MSVC on x86/x64
                #if defined(_M_X64) || defined(_M_IX86)
                    _mm_pause();
                #elif defined(_M_ARM64) || defined(_M_ARM)
                    __yield();
                #endif
            #elif defined(__GNUC__) || defined(__clang__)
                // GCC/Clang
                #if defined(__x86_64__) || defined(__i386__)
                    __builtin_ia32_pause();
                #elif defined(__aarch64__) || defined(__arm__)
                    __asm__ __volatile__("yield" ::: "memory");
                #elif defined(__powerpc64__)
                    __asm__ __volatile__("or 27,27,27" ::: "memory");
                #else
                    // Generic fallback: just hint to the OS scheduler
                    std::this_thread::yield();
                #endif
            #else
                // Unknown compiler: use standard library yield
                std::this_thread::yield();
            #endif
        }
    }
    
    void unlock() noexcept { 
        flag.clear(std::memory_order_release); 
    }
    
    // For std::lock_guard and std::unique_lock compatibility
    bool try_lock() noexcept {
        return !flag.test_and_set(std::memory_order_acquire);
    }
};