#pragma once
#include <timeseriesmap.h>
/*
...(copilot explanation)...
Based on (the Facebook “Gorilla” TSDB paper).

***

## What is a **ShardMap**?

A **ShardMap** is the data structure that maps a *shard identifier* (an integer in a fixed range) to the per‑shard time‑series index (called **TSmap** in Gorilla). In simple terms: it’s the directory that tells you, “for shard `i`, here’s the in‑memory map of the time series that belong to it.”

In Gorilla, data is **sharded by time‑series key** (a case‑preserving, case‑insensitive string). The shard for a given key is computed by applying a case‑insensitive hash to the key and taking the result modulo the total number of shards. That shard ID then indexes into the ShardMap, which holds a pointer to the TSmap for that shard (or `null` if the local host doesn’t own that shard) \[Gorilla paper, §4.2].

> **Citation:** Gorilla: A Fast, Scalable, In‑Memory Time Series Database, PVLDB 8(12), §4.2 “In‑memory data structures” (TSmap, ShardMap) and Figure 7.

***

## What does a ShardMap do?

In Gorilla, the ShardMap primarily enables:

1.  **O(1) routing from key → shard → TSmap → specific time series**
    *   Compute shard ID using the same case‑insensitive hash as TSmap.
    *   Index the ShardMap vector to get the TSmap pointer.
    *   Look up the time‑series within the TSmap’s unordered\_map by its key.
    *   This supports **very fast reads** and efficient scans \[§4.2; Figure 7].

2.  **Ownership signaling**
    *   A **`null` pointer means**: *this host does not own that shard*. Queries can immediately failover or route elsewhere accordingly \[Figure 7].

3.  **Concurrency control**
    *   The ShardMap is protected with a **read‑write spin lock** to support concurrent reads/writes with low contention (shards are small enough, \~1M entries) \[§4.2].

4.  **Memory layout & scalability**
    *   ShardMap is a **vector** of pointers sized to the total number of shards (constant, typically low thousands). The overhead of `null` entries for shards not owned by the host is **negligible** \[§4.2].

> **Citation:** Gorilla paper, §4.2 and Figure 7 (read/write locks, vector layout, null semantics, and key routing).

***

## Most important point to consider when implementing a ShardMap

If you take only one thing away: **make the shard assignment stable, predictable, and cheap to compute**, and keep the **total number of shards fixed** (or change it very carefully via a controlled rebalancing process).

Why this matters:

*   **Stable sharding = fast, deterministic lookups.** If the hash function or shard count changes frequently, you’ll cause massive movement (rehashing) and cache invalidation, hurting latency and increasing operational complexity.

*   **Fixed shard count → simple memory model.** The ShardMap is a fixed-size vector indexed by shard ID; this enables O(1) access with negligible overhead for unowned shards (nulls) \[§4.2].

*   **Operational resilience.** When a node fails, a **ShardManager** (described in §4.4) reassigns shards to other nodes. Writes buffer for \~1 minute, prioritizing recent data; reads can failover to a healthy region. The ShardMap must support **fast ownership changes** while keeping routing correct, which is straightforward with a fixed shard index space and clear null semantics \[§4.4].

Put differently: **choose the sharding key and hash carefully, fix (or carefully manage) shard cardinality, and ensure your concurrency and ownership signals (locks, nulls) are well-defined and fast**.

> **Citation:** Gorilla paper, §4.2 (fixed shard space, case‑insensitive hashing, ShardMap vector + locks) and §4.4 (ShardManager, reassignment, buffering and failover behavior).

***

## Implementation tips & pitfalls (from Gorilla’s approach)

*   **Hashing & key normalization**
    *   Use a **case‑insensitive, case‑preserving** hash so keys map consistently regardless of case but you can still display the original key \[§4.2].
    *   Avoid changing the hash function in production unless you have a migration plan—this will reshuffle shards.

*   **Shard cardinality**
    *   Keep the **number of shards constant** and in the **low thousands**. Enough to keep per‑shard TSmaps small (\~1M entries) and minimize lock contention \[§4.2].

*   **Data structures**
    *   Use a **vector** for ShardMap (fast index), and **unordered\_map** inside TSmap (fast key lookup). Pair with **shared pointers** to time‑series objects to support quick scans and copy‑out without long critical sections \[§4.2].

*   **Locks**
    *   **RW spin lock** around ShardMap and TSmap, and a **1‑byte spin lock** per time‑series object. Ensures low contention at Gorilla’s write/read rates \[§4.2].

*   **Ownership signaling & failover**
    *   Treat **`null` TSmap pointer** as “this host doesn’t own the shard.” Pair this with your cluster’s **ShardManager** for fast reassignment and a client‑side retry/failover policy \[§4.4, Figure 7].

*   **Recovery & persistence**
    *   Persist shard data to a distributed filesystem (e.g., GlusterFS/HDFS) with periodic **complete block flushes** and **checkpoint files** so a reassigned host can load a shard quickly (\~minutes) \[§4.3–§4.4].

> **Citation:** Gorilla paper, §4.2 (structures, locks), §4.3 (on‑disk), §4.4 (failures and ShardManager).

***

## TL;DR

*   A **ShardMap** maps shard IDs to per‑shard time‑series maps (TSmap), enabling **O(1)** key routing and fast reads.
*   It’s implemented as a **fixed-size vector** of pointers with **RW locks**; a `null` pointer signals “shard not owned here.”
*   **Most important consideration:** keep sharding **stable and predictable**—use a consistent hash over a fixed shard space and design for fast reassignment and low lock contention. That’s what keeps Gorilla’s reads sub‑millisecond and operations robust.

*/
class shardmap{

    std::vector<std::unique_ptr<timeseriesmap>> m_shards;
};