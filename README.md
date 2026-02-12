# Architecture Micro-Benchmarks (C++)

This repository contains a set of small C++ programs designed to explore how modern CPU's actually execute program -- not at the language level, but at the <em>hardware behaviour level.</em>

The goal is to measure and reason about:
- cache lines
- memory latency vs. bandwidth
- memory-level parallelism (MLP)
- pre-fetching
- data layout effects (AoS vs. SoA)

All experiments were built in Release mode, x64, /O2, and intentionally structured to prevent the compiler from optimizing away the workload.


## Why This Exists
At the source level, many programs appear equivalent.
- Same algorithm
- Same big-O complexity
- same number of operations

But real machines execute time, not code.
These experiments demonstrate that performance is dominated by:
- How predicatable future memory accesses are
Rather than how many instructions exist.

## Experiments
1) Stride Sweep -- Cache Line Utilization
We read elements from a large array while increasing the stride:
stride = 1, 2, 4, 8, 16, 32, 64, ...
Measured value:
1. nanoseconds per memory access

Observation
Performance remains flat until stride ~~ 16 floats, then increases stepwise.

Explaination:
A typical cache line is 64 bytes.
Each float = 4 bytes, so 16 floats fit in one cache line.
When stride <= 16, each access hits the same cache line, resulting in low latency.
When stride > 16, each access requires fetching a new cache line, increasing latency.

The cpu is not fetching variables, it fetches blocks and predicts spatial locality.

2) Pointer Chasing -- Latency Exposure.
Two pointer chase structures were compared:
- uint32_t next[] multiple useful indices per cache line
- alignas(64) Node exactly one useful pointer per cache line.
Measured value:
- nanoseconds per pointer access

Observation:
Packed pointer chase ~~ 13-25 ns /access (note; ran on a AMD Ryzen 7 9800X3D)
Cacheline pointer chase ~~ 90-100 ns / access

Explanation:
Packed version has memory latency partially hidden by cache reuse.
Cacheline version forces every step a dependent DRAM fetch.
This demonstrates the difference between throughput-bound memory access vs. latency-bound access.

3) AoS vs. SoA -- Data Layout
1. Compared:
Array<struct { x,y,z,vx,vy,vz}>
vs.
struct { vector<x>, vector<y>, vector<z>,.... }
Measured Value:
Two workloads:
1. Update positions (touch all fields)
2. read only y.

Observation:
SoA outperforms AoS even when touching all fields, and slightly when reading a subset.

Explanation:
SoA converts memory access into contiguous streams which:
- improve prefetcher accuracy
- Enable vectorization
- Increase useful bytes per cache line
AoS interleaves unreleated data inside the same cache line.

## Key Takeaways
Modern CPUs behave as prediction machines.
Performance depends on:
1) Cache line reuse
2) Ability to overlap memory requests
3) Dependency chains preventing overlap
4) Data layout determining useful bandwidth
Notably: Random access is not slow because memory is slow. Random access is slow because the CPU cannot see the future.

## Real World implications
Explains wy:
- Game engines often use SoA for physics and graphics data.
- arrays outperform linked lists for large data sets.
- batching beats per-item processing
- ECS layouts outperform OOP object graphs.
- GPUs require coherent memory access patterns for good performance.
- database scan faster than index walks at scale.

## Build Notes
- Visual Studio 2022
- Release x64, /O2
- //std::c++17
Benchmarks intentionall use:
- volatile sinks
- non-constant initialization
- fixed iteration counts
to prevent optimizer elimination.

## Purpose
This repo is not a benchmarking suite.
It is a set of controlled experiments to understand the relationship between program structure and hardware time.

## Results
Results (Ryzen 7 9800X3D, 32GB RAM)

All tests run single-threaded, Release x64, /O2.

Stride Sweep
Stride	ns/access
1	2.32
2	2.33
4	2.43
8	2.36
16	2.37
32	2.62
64	2.57
128	2.59
256	2.95
512	3.39
1024	4.49

Interpretation

Flat region until stride ≈ 16 floats → matches 64-byte cache line
Performance degrades once each access requires a new line.

This demonstrates spatial locality and block-based memory transfer.

Pointer Chase (Packed)
25.49 ns/access


Access latency partially hidden because multiple useful pointers reside in each cache line.

Cacheline Pointer Chase
Working Set	ns/access
256 MB	85.5
512 MB	96.3
1 GB	96.0

Interpretation

Latency plateaus at ~90–100 ns → main memory latency exposed.

Increasing dataset size does not increase latency further because DRAM latency is constant; only cache residency changed.

Demonstrates dependent loads preventing memory-level parallelism.

AoS vs SoA
Test	AoS	SoA
Update	1.077 ns	0.685 ns
Read y	2.544 ns	2.488 ns

Interpretation

SoA improves streaming behavior and vectorization efficiency.

Even when touching all fields, contiguous arrays outperform interleaved structs due to predictable access patterns.

Subset reads show smaller improvement because workload becomes bandwidth-limited.

Observations

Memory latency (~95 ns) is ~40× slower than cache hits (~2–3 ns)

Throughput can hide latency when accesses are predictable

Dependency chains expose true DRAM cost

Data layout determines usable bandwidth more than algorithmic complexity

Conclusion

The dominant factor in performance was not instruction count but future visibility to hardware:

predictable → overlapped → fast

dependent → serialized → slow

These experiments demonstrate why real performance engineering focuses on memory behavior rather than operation count.
