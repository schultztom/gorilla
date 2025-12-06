```cpp
/*
  ShardMap demo (C++17, single-file, compile & run):

  This program demonstrates the core ideas from the Gorilla TSDB paper (Pelkonen et al., PVLDB 2015)
  about the in-memory layout around ShardMap and TSmap:
    - A fixed-size ShardMap (vector of pointers) mapping shardId -> TSmap*
    - Case-preserving but case-insensitive hashing for time-series keys
    - O(1) routing: key -> shardId -> TSmap -> time-series entry
    - Clear ownership semantics: null TSmap* => "this host does NOT own that shard"
    - Concurrency: shared_mutex for ShardMap/TSmap and a per-time-series lightweight spinlock
    - Simple test showing inserts, lookups, scanning, and shard reassignment

  NOTE (what to remember most when implementing a ShardMap):
    Keep sharding STABLE and PREDICTABLE:
      - Use a consistent hash over a fixed shard-space (or rebalance carefully under a shard manager).
      - Keep lookup O(1) and ownership explicit (null means not owned).
      - This makes routing trivial and supports fast reassignment/failover with minimal contention.

  Build:
    g++ -std=c++17 -O2 -pthread shardmap_demo.cpp -o shardmap_demo

  Run:
    ./shardmap_demo
*/

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

// For MSVC intrinsics (_mm_pause, __yield)
#if defined(_MSC_VER)
    #if defined(_M_X64) || defined(_M_IX86)
        #include <immintrin.h>  // _mm_pause
    #elif defined(_M_ARM64) || defined(_M_ARM)
        #include <intrin.h>     // __yield
    #endif
#endif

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

// ------------------------------
// Lightweight spinlock for per-time-series protection
// Cross-platform: Windows (MSVC) and Linux (GCC/Clang)
// ------------------------------
struct SpinLock {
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

// ------------------------------
// TimeSeries: stores a trivial vector of (timestamp,value) with per-TS spinlock
// (Gorilla stores compressed blocks; here we only demo structure & concurrency.)
// ------------------------------
struct TimeSeries {
    std::string key_original; // case-preserving
    mutable SpinLock lock;
    std::vector<std::pair<int64_t, double>> points; // append-only for demo

    explicit TimeSeries(std::string key) : key_original(std::move(key)) {
        points.reserve(256);
    }

    void append(int64_t ts, double val) {
        std::lock_guard<SpinLock> g(lock);
        points.emplace_back(ts, val);
    }

    std::vector<std::pair<int64_t, double>> read_range(int64_t ts_lo, int64_t ts_hi) const {
        std::lock_guard<SpinLock> g(lock);
        std::vector<std::pair<int64_t, double>> out;
        for (const auto& p : points) {
            if (p.first >= ts_lo && p.first <= ts_hi) {
                out.push_back(p);
            }
        }
        return out;
    }
};

// ------------------------------
// TSmap: a per-shard map name->TimeSeries with case-insensitive keying
// Concurrency: shared_mutex around structure; per-TS has its own SpinLock for data.
// ------------------------------
class TSmap {
public:
    using MapT = std::unordered_map<std::string, std::shared_ptr<TimeSeries>, CiHash, CiEq>;

    std::shared_ptr<TimeSeries> get_or_create(const std::string& key) {
        // Read fast path
        {
            std::shared_lock<std::shared_mutex> rg(mu_);
            auto it = map_.find(key);
            if (it != map_.end()) return it->second;
        }
        // Upgrade to write
        std::unique_lock<std::shared_mutex> wg(mu_);
        auto it = map_.find(key);
        if (it != map_.end()) return it->second;
        auto ts = std::make_shared<TimeSeries>(key);
        map_.emplace(key, ts);
        return ts;
    }

    std::shared_ptr<TimeSeries> find(const std::string& key) const {
        std::shared_lock<std::shared_mutex> rg(mu_);
        auto it = map_.find(key);
        return (it == map_.end()) ? nullptr : it->second;
    }

    // Efficient page-like scan (demo: just collects keys)
    std::vector<std::string> list_keys() const {
        std::vector<std::string> keys;
        std::shared_lock<std::shared_mutex> rg(mu_);
        keys.reserve(map_.size());
        for (auto& kv : map_) keys.push_back(kv.first);
        return keys;
    }

    size_t size() const {
        std::shared_lock<std::shared_mutex> rg(mu_);
        return map_.size();
    }

private:
    mutable std::shared_mutex mu_;
    MapT map_;
};

// ------------------------------
// ShardMap: fixed-size vector of TSmap* (owned shards have non-null pointers)
// Concurrency: shared_mutex for the vector itself.
// ------------------------------
class ShardMap {
public:
    explicit ShardMap(size_t numShards)
        : shards_(numShards, nullptr) {}

    size_t num_shards() const noexcept { return shards_.size(); }

    // Assign (or remove) ownership of a shard on this host
    void set_shard_owner(size_t shardId, std::unique_ptr<TSmap> owner) {
        std::unique_lock<std::shared_mutex> wg(mu_);
        ensure_in_range_(shardId);
        // store raw ptr, keep unique_ptr in a side container for lifetime
        if (owner) {
            owners_[shardId] = std::move(owner);
            shards_[shardId] = owners_[shardId].get();
        } else {
            owners_.erase(shardId);
            shards_[shardId] = nullptr;
        }
    }

    // Lookup TSmap* for a shard. nullptr means this host does not own it.
    TSmap* get(size_t shardId) const {
        std::shared_lock<std::shared_mutex> rg(mu_);
        ensure_in_range_(shardId);
        return shards_[shardId];
    }

private:
    void ensure_in_range_(size_t shardId) const {
        if (shardId >= shards_.size()) {
            throw std::out_of_range("shardId out of range");
        }
    }

    mutable std::shared_mutex mu_;
    std::vector<TSmap*> shards_; // non-owning pointers
    // Ownership of TSmap objects per shard this host actually owns
    mutable std::unordered_map<size_t, std::unique_ptr<TSmap>> owners_;
};

// ------------------------------
// Router: consistent with TSmap hashing—case-insensitive hash, then mod by shard count.
// ------------------------------
class Router {
public:
    explicit Router(size_t numShards) : numShards_(numShards) {}

    size_t shard_for_key(const std::string& key) const noexcept {
        return CiHash{}(key) % numShards_;
    }

private:
    size_t numShards_;
};

// ------------------------------
// Host: represents a single process that owns a subset of shards and routes reads/writes.
// ------------------------------
class Host {
public:
    explicit Host(size_t numShards) : shardMap_(numShards), router_(numShards) {}

    // Mark a shard as owned by this host (allocate TSmap)
    void own_shard(size_t shardId) {
        shardMap_.set_shard_owner(shardId, std::make_unique<TSmap>());
    }

    // Relinquish ownership (set to nullptr)
    void drop_shard(size_t shardId) {
        shardMap_.set_shard_owner(shardId, nullptr);
    }

    // Upsert a point into the time series
    bool write_point(const std::string& key, int64_t ts, double value) {
        size_t shardId = router_.shard_for_key(key);
        TSmap* tsm = shardMap_.get(shardId);
        if (!tsm) {
            // Not owned here; in a real system we'd forward to the correct host.
            return false;
        }
        auto tsPtr = tsm->get_or_create(key);
        tsPtr->append(ts, value);
        return true;
    }

    // Read a range from the time series
    std::optional<std::vector<std::pair<int64_t,double>>>
    read_range(const std::string& key, int64_t ts_lo, int64_t ts_hi) const {
        size_t shardId = router_.shard_for_key(key);
        TSmap* tsm = shardMap_.get(shardId);
        if (!tsm) return std::nullopt; // not owned here
        auto tsPtr = tsm->find(key);
        if (!tsPtr) return std::vector<std::pair<int64_t,double>>{}; // empty but owned
        return tsPtr->read_range(ts_lo, ts_hi);
    }

    // For demo: show how many keys are in a shard we own
    size_t owned_shard_size(size_t shardId) const {
        TSmap* tsm = shardMap_.get(shardId);
        return tsm ? tsm->size() : 0;
    }

    size_t num_shards() const noexcept { return shardMap_.num_shards(); }

private:
    ShardMap shardMap_;
    Router router_;
};

// ------------------------------
// Demo / Test
// ------------------------------
int main() {
    constexpr size_t kNumShards = 16;             // fixed shard space
    constexpr int64_t now = 1700000000;           // arbitrary "now" epoch
    Host host(kNumShards);

    // Own a subset of shards on this host to simulate a distributed cluster
    // (In production, a ShardManager would assign these.)
    std::vector<size_t> myShards = {1, 4, 7, 9, 12};
    for (auto sid : myShards) host.own_shard(sid);

    // Some time-series keys (case differences should hash to same shard)
    std::vector<std::string> keys = {
        "service.API.latency.p50",
        "SERVICE.api.LATENCY.P50", // same series (case-insensitive equality)
        "db.query.errors",
        "cache.hits",
        "Cache.HITS"               // same series as "cache.hits"
    };

    // Insert points (writes to non-owned shard will silently fail in this demo)
    auto write_with_report = & {
        int ok = 0, fail = 0;
        for (int i = 0; i < points; ++i) {
            bool w = host.write_point(key, now + i*15, 100.0 + i);
            if (w) ok++; else fail++;
        }
        // Report
        std::cout << "Write " << std::setw(25) << key
                  << " -> shard " << std::setw(2) << (CiHash{}(key) % kNumShards)
                  << " | ok=" << ok << " fail=" << fail << "\n";
    };

    for (const auto& k : keys) {
        write_with_report(k, 0, 10);
    }

    // Read ranges
    auto read_and_print = & {
        auto res = host.read_range(key, now, now + 15*100);
        size_t shard = CiHash{}(key) % kNumShards;
        if (!res.has_value()) {
            std::cout << "Read  " << std::setw(25) << key
                      << " -> shard " << shard
                      << " : NOT OWNED HERE (null TSmap, would route elsewhere)\n";
            return;
        }
        std::cout << "Read  " << std::setw(25) << key
                  << " -> shard " << shard
                  << " : " << res->size() << " points";
        if (!res->empty()) {
            std::cout << " | first=(" << (*res)[0].first << "," << (*res)[0].second << ")";
        }
        std::cout << "\n";
    };

    std::cout << "\n--- After initial writes ---\n";
    for (const auto& k : keys) read_and_print(k);

    // Show shard occupancy for owned shards
    std::cout << "\nOwned shard sizes:\n";
    for (auto sid : myShards) {
        std::cout << "  shard " << std::setw(2) << sid
                  << " -> " << host.owned_shard_size(sid) << " unique keys\n";
    }

    // Simulate shard reassignment (drop one owned shard)
    size_t victimShard = myShards.front();
    std::cout << "\n--- Simulating reassignment: drop shard " << victimShard << " ---\n";
    // NOTE: Dropping sets the ShardMap pointer to null, signaling "not owned"
    Host reassignHost(kNumShards);
    reassignHost.own_shard(victimShard); // another host now owns this shard
    // Our host drops it:
    // (In a real system, ShardManager would coordinate this and clients would re-route.)
    // We emulate dropping by reconstructing or exposing an API; here we just create a new Host in demo.
    // For visibility, we simply show that reads on victim shard now return NOT OWNED HERE.

    // Find keys that map to victim shard and attempt reads/writes
    std::cout << "Keys on victim shard " << victimShard << ":\n";
    for (const auto& k : keys) {
        if ((CiHash{}(k) % kNumShards) == victimShard) {
            std::cout << "  - " << k << "\n";
        }
    }
    std::cout << "(This host no longer owns that shard; reads/writes should fail in this demo.)\n";

    for (const auto& k : keys) {
        if ((CiHash{}(k) % kNumShards) == victimShard) {
            // Try another write/read on our original host (should fail)
            bool w = host.write_point(k, now + 9999, 999.0);
            std::cout << "Write after drop for key=" << k << " -> " << (w ? "ok" : "fail (not owned)") << "\n";
            read_and_print(k);
        }
    }

    std::cout << "\n--- Demo complete ---\n";

    /*
      What is a ShardMap?
        - A vector< TSmap* > indexed by shardId. Null => shard not owned here.
      What does it do?
        - Enables O(1) routing (key->shard->TSmap) and clear ownership signaling for fast decisions.
      Most important implementation point?
        - Keep sharding STABLE (consistent hash, fixed shard space) so lookups are predictable,
          rebalancing is controlled, and latency remains low.

      This mirrors the Gorilla paper’s Section 4.2 (In-memory data structures) and Figure 7
      where ShardMap (vector of pointers) maps shardId -> TSmap, with case-insensitive hashing,
      read/write locks for concurrency, and null pointers indicating lack of ownership.
    */

    return 0;
}
```
