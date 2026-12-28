# TierCacheAI

**A C++17 storage-to-memory cache benchmark laboratory for AI systems engineering.** Explore the memory hierarchy that makes large tensor-like workloads challenging: a compact RAM budget, block-granular storage, locality-aware eviction, and speculative reads. The workbench never downloads a model or pretends to perform inference. It is an original AI-assisted educational systems prototype.

## Quick start (macOS and Linux)

Use a C++17 compiler, Make and Python 3. On macOS, the Apple Command Line Tools provide Clang and Make (`xcode-select --install` if missing).

```bash
make
make test
make demo
open examples/benchmark_report.html # macOS; otherwise open in your browser
```

The demo creates an 8 MiB binary dataset, reproduces 48 workload/policy/prefetch/capacity configurations, and produces a self-contained interactive HTML report. No network or external JavaScript library is required. The checked-in JSON and HTML are an example measured run; rerun locally for your machine's results.

## What is being measured?

```text
Deterministic trace ──► cache API ──► hit: verify bytes ───────┐
                              │                              │
                              └─► miss: choose victim ─► Reader
                                           │                │
                                  optional read-ahead        │
                                           └────────────────┘
                                             │
                                    counters + checksum
                                             │
                                      JSON → HTML
```

* **Data storage:** a portable little-endian 48-byte header and fixed-size payload blocks, generated from a seed and 64-bit deterministic hashes. The header stores magic, version, shape, seed, and a consistency check; the reader rejects malformed headers, overflow/oversized geometry, truncated/extra data, invalid block IDs, and payload corruption.
* **Memory bound:** cache allocates exactly `capacity × block_bytes` payload bytes in fixed slots upfront. Storage file can be larger than that. The ID→slot hash table has no more than one entry per slot, and metadata grows with cache capacity, not file blocks. Trace allocation and compiler/allocator/stream overhead are separate; this is not an RSS bound.
* **LRU:** intrusive doubly linked list of slot indexes, MRU at head and LRU at tail. Each touch or replacement updates a fixed number of links (O(1)); ID lookup is expected O(1). The list lives inside the slot array rather than allocating nodes.
* **CLOCK:** each demand sets the reference flag. The rotating hand clears flags until it finds a victim. Reference resetting gives recently used blocks a second chance; worst case O(C) per victim selection.
* **Read-ahead:** after two consecutive demand IDs, synchronously load the next valid block if not already resident. No read-ahead for a one-slot cache. Prefetch insertions do not set the CLOCK demand flag, and count as recent insertions under LRU. All prefetched blocks are charged to the same payload budget, and evictions can reduce demand hits.
* **Correctness:** each block read and each block delivered is checked word-for-word against the deterministic source; a rolling digest of demand data verifies identical results across policies. Corruption is an error, not a silently accepted miss.

## Command interface

```bash
./build/tiercache generate build/custom.blocks 1024 4096 42
./build/tiercache run build/custom.blocks mixed clock 64 4000 1 73
./build/tiercache benchmark build/custom.blocks 6000 73 > examples/benchmark.json
python3 tools/render_report.py examples/benchmark.json examples/benchmark_report.html
```

* `generate FILE BLOCKS BLOCK_BYTES SEED`: 64-byte to 1 MiB blocks, divisible by 8; up to 1,048,576 blocks and 16 GiB data. Watch disk space: this writes actual bytes. Existing named file is overwritten.
* `run FILE WORKLOAD POLICY CAPACITY REQUESTS PREFETCH SEED`: positive capacity bounded to 65,536 slots and 1 GiB reserved payload; requests 1–1,000,000; prefetch 0 or 1.
* `benchmark FILE REQUESTS SEED`: sweeps `lru` and `clock`, prefetch on/off and capacities 16, 64, 256 blocks across all four workload types.

| Workload | Construction | What it probes |
|---|---|---|
| sequential | increasing block ID, wrap at file end | scan and read-ahead behavior |
| strided | fixed stride around dataset | sparse spatial locality (may revisit a subset, depending on geometry) |
| mixed | seeded 80% small hot-window, 20% full-file requests | cache pollution and temporal locality |
| shift | four consecutive working-set phases | adaptation to changing active windows |

## Reading results correctly

- `hits + misses = requests`; demand hits include earlier successful prefetches.
- `read_bytes = (demand_loads + prefetch_loads) × block_bytes`. These are logical bytes read by the reader, not physical SSD bytes or OS page faults.
- `prefetch_loads = prefetch_useful + prefetch_wasted + prefetch_unconsumed`. Useful means first later demand before eviction; wasted means evicted without demand; unconsumed means still resident when trace ended. `prefetch_existing` counts attempts already resident without extra reads.
- `demand_ns` includes lookup, demand read, cache replacement, verification and digest. `prefetch_ns` sums synchronous speculative work. `read_ns` is a subset of these times, including file seeking, reading and validation. Do not add all three. `elapsed_ns` includes demand, prefetch and loop overhead, excluding trace generation, allocation, file generation and CLI formatting.
- Timings use a monotonic clock and one run per configuration. OS filesystem caching is uncontrolled; later benchmark runs may be warmer than earlier ones. No physical storage measurements, asynchronous I/O, model latency, GPU throughput, or production inference claims are made.

## Design boundaries and next steps

Blocking reads keep behavior reproducible and metrics auditable; a future asynchronous bounded queue could decouple prefetch from demand with cancellation and budget reservations. Cold/warm controlled experiments and repeated randomized policy ordering would support stronger latency conclusions. Current deterministic checks are integrity diagnostics, not cryptographic authentication. The generator and checker use the same specification, with explicit golden traces and corruption tests to catch implementation mistakes.

## Design inspiration

The public [magnitude project](https://github.com/magnitudedev/magnitude) inspired the broad topic of AI-related memory/storage tiers. TierCacheAI is independently implemented; it does not borrow code, UI, training weights, or documentation, and it does not claim feature parity. It is a synthetic systems workbench, not an LLM runtime.
