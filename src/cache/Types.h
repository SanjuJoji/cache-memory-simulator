// Types.h - data model of the cache simulator.
// Plain C++17 with no platform dependencies, so the same code is used by the
// browser build (WebAssembly), the command line tool and the unit tests.
#pragma once

#include <string>
#include <vector>

namespace cache {

// Replacement policy of one cache level.
enum class Policy {
    DirectMapped, // one way per set, so nothing can be replaced
    Fifo,
    Lru,
};

// Converts "direct" / "fifo" / "lru" to a Policy. Returns false on other text.
bool parsePolicy(const std::string& text, Policy& policy);
std::string policyName(Policy policy);

// Shape of one cache level.
//   cacheSize : total bytes of the cache, power of two
//   blockSize : bytes per cache line, power of two
//   numSets   : number of sets, power of two
// The number of ways follows from these three values:
//   ways = cacheSize / (blockSize * numSets)
struct Config {
    int cacheSize = 256;
    int blockSize = 16;
    int numSets = 16;
    Policy policy = Policy::DirectMapped;

    int ways() const { return cacheSize / (blockSize * numSets); }
    long long totalLines() const { return static_cast<long long>(numSets) * ways(); }
};

// One address split into the pieces that the hardware uses.
// Example: blockSize 16, numSets 16, address 0x1234 (4660)
//   blockNumber = 4660 / 16 = 291
//   setIndex    = 291 % 16   = 3
//   tag         = 291 / 16   = 18
//   offset      = 4660 % 16  = 4
struct AddressParts {
    unsigned long long address = 0;
    unsigned long long blockNumber = 0;
    unsigned int setIndex = 0;
    unsigned int tag = 0;
    unsigned int offset = 0;
};

// State of one cache line.
struct Line {
    bool valid = false;
    unsigned int tag = 0;
    unsigned long long blockNumber = 0;
    long long lastUsed = -1;  // tick of the last access, for LRU
    long long inserted = -1;  // tick of the fill, for FIFO
};

// Result of a single memory access.
struct AccessResult {
    AddressParts parts;
    bool hit = false;
    int lineIndex = -1;             // way that answered or was filled
    bool evicted = false;           // a valid line was thrown out
    unsigned int evictedTag = 0;
    unsigned long long evictedBlock = 0;
    bool compulsory = false;        // first time this block is ever touched
};

// Counters at one point in time.
struct Stats {
    long long accesses = 0;
    long long hits = 0;
    long long misses = 0;
    long long compulsoryMisses = 0;
    long long otherMisses = 0;      // conflict or capacity misses
    double hitRate = 0.0;           // percent, 0..100
    double missRate = 0.0;          // percent, 0..100
};

// Cache contents after one access, enough to draw the whole cache.
struct Frame {
    AccessResult access;
    Stats stats;
    std::vector<std::vector<Line>> sets; // sets[setIndex][way]
};

// One complete simulation run.
struct Simulation {
    Config config;
    std::vector<Frame> frames;
    Stats stats;
};

// One row of a comparison run.
struct ComparisonEntry {
    std::string name;
    int cacheSize = 0;
    int blockSize = 0;
    int numSets = 0;
    std::string policy;
    int ways = 0;
    Stats stats;
};

// Validates the configuration. On failure fills `error` with a sentence that
// can be shown to the user.
bool validateConfig(const Config& config, std::string& error);

// Largest values accepted, to keep the drawing and the JSON small.
constexpr int kMaxCacheSize = 1 << 20;  // 1 MiB
constexpr int kMaxBlockSize = 1 << 13;  // 8 KiB
constexpr int kMaxSets = 1 << 10;       // 1024 sets
constexpr int kMaxWays = 64;
constexpr std::size_t kMaxAccesses = 4096;

} // namespace cache
