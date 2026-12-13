#include "CacheSimulator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace cache {

namespace {

bool isPowerOfTwo(int value) {
    return value > 0 && (value & (value - 1)) == 0;
}

Stats makeStats(long long accesses, long long hits, long long misses, long long compulsory) {
    Stats stats;
    stats.accesses = accesses;
    stats.hits = hits;
    stats.misses = misses;
    stats.compulsoryMisses = compulsory;
    stats.otherMisses = misses - compulsory;
    const double total = static_cast<double>(accesses);
    if (total > 0.0) {
        stats.hitRate = std::round(static_cast<double>(hits) / total * 10000.0) / 100.0;
        stats.missRate = std::round(static_cast<double>(misses) / total * 10000.0) / 100.0;
    }
    return stats;
}

} // namespace

bool parsePolicy(const std::string& text, Policy& policy) {
    if (text == "direct") {
        policy = Policy::DirectMapped;
        return true;
    }
    if (text == "fifo") {
        policy = Policy::Fifo;
        return true;
    }
    if (text == "lru") {
        policy = Policy::Lru;
        return true;
    }
    return false;
}

std::string policyName(Policy policy) {
    switch (policy) {
        case Policy::DirectMapped: return "direct";
        case Policy::Fifo: return "fifo";
        case Policy::Lru: return "lru";
    }
    return "direct";
}

bool validateConfig(const Config& config, std::string& error) {
    if (!isPowerOfTwo(config.cacheSize)) {
        error = "Cache size must be a power of two (for example 128, 256, 1024 bytes).";
        return false;
    }
    if (config.cacheSize > kMaxCacheSize) {
        error = "Cache size must be 1 MiB or less.";
        return false;
    }
    if (!isPowerOfTwo(config.blockSize)) {
        error = "Block size must be a power of two (for example 4, 16, 64 bytes).";
        return false;
    }
    if (config.blockSize > kMaxBlockSize) {
        error = "Block size must be 8 KiB or less.";
        return false;
    }
    if (config.blockSize > config.cacheSize) {
        error = "Block size cannot be larger than the cache size.";
        return false;
    }
    if (!isPowerOfTwo(config.numSets)) {
        error = "Number of sets must be a power of two (for example 1, 8, 64).";
        return false;
    }
    if (config.numSets > kMaxSets) {
        error = "The simulator supports at most 1024 sets.";
        return false;
    }
    const int lines = config.cacheSize / config.blockSize;
    if (config.numSets > lines) {
        error = "Too many sets for this cache: cache size / block size = " +
                std::to_string(lines) + " blocks, so the number of sets cannot be more.";
        return false;
    }
    if (config.ways() > kMaxWays) {
        error = "A set can hold at most 64 blocks. Use more sets or a smaller cache.";
        return false;
    }
    if (config.policy == Policy::DirectMapped && config.ways() != 1) {
        error = "Direct mapping needs exactly one way per set. Set number of sets = " +
                std::to_string(lines) + " to map every block to its own set.";
        return false;
    }
    error.clear();
    return true;
}

AddressParts decodeAddress(const Config& config, unsigned long long address) {
    AddressParts parts;
    parts.address = address;
    parts.blockNumber = address / static_cast<unsigned long long>(config.blockSize);
    parts.offset = static_cast<unsigned int>(address % static_cast<unsigned long long>(config.blockSize));
    parts.setIndex = static_cast<unsigned int>(parts.blockNumber % static_cast<unsigned long long>(config.numSets));
    parts.tag = static_cast<unsigned int>(parts.blockNumber / static_cast<unsigned long long>(config.numSets));
    return parts;
}

Cache::Cache(const Config& config) : config_(config), ways_(config.ways()) {
    if (ways_ < 1) ways_ = 1;
    sets_.assign(config_.numSets, std::vector<Line>(static_cast<std::size_t>(ways_)));
    stats_ = makeStats(0, 0, 0, 0);
}

int Cache::findVictim(int set) const {
    const std::vector<Line>& lines = sets_[set];
    // Empty line first, no replacement needed.
    for (std::size_t way = 0; way < lines.size(); ++way) {
        if (!lines[way].valid) return static_cast<int>(way);
    }
    if (config_.policy == Policy::Lru) {
        int victim = 0;
        for (std::size_t way = 1; way < lines.size(); ++way) {
            if (lines[way].lastUsed < lines[victim].lastUsed) victim = static_cast<int>(way);
        }
        return victim;
    }
    // FIFO and direct mapped: the line that arrived first (direct has one line).
    int victim = 0;
    for (std::size_t way = 1; way < lines.size(); ++way) {
        if (lines[way].inserted < lines[victim].inserted) victim = static_cast<int>(way);
    }
    return victim;
}

AccessResult Cache::access(unsigned long long address, long long tick) {
    AccessResult result;
    result.parts = decodeAddress(config_, address);

    const bool firstTouch = seenBlocks_.insert(result.parts.blockNumber).second;
    result.compulsory = firstTouch;

    std::vector<Line>& lines = sets_[result.parts.setIndex];
    for (std::size_t way = 0; way < lines.size(); ++way) {
        if (lines[way].valid && lines[way].tag == result.parts.tag) {
            result.hit = true;
            result.lineIndex = static_cast<int>(way);
            result.compulsory = false; // a hit is never a compulsory miss
            lines[way].lastUsed = tick;
            ++stats_.hits;
            ++stats_.accesses;
            stats_ = makeStats(stats_.accesses, stats_.hits, stats_.misses,
                               stats_.compulsoryMisses);
            return result;
        }
    }

    // Miss: choose a line and fill it.
    const int victim = findVictim(static_cast<int>(result.parts.setIndex));
    Line& line = lines[victim];
    if (line.valid) {
        result.evicted = true;
        result.evictedTag = line.tag;
        result.evictedBlock = line.blockNumber;
    }
    line.valid = true;
    line.tag = result.parts.tag;
    line.blockNumber = result.parts.blockNumber;
    line.inserted = tick;
    line.lastUsed = tick;

    result.lineIndex = victim;
    ++stats_.misses;
    ++stats_.accesses;
    if (firstTouch) ++stats_.compulsoryMisses;
    stats_ = makeStats(stats_.accesses, stats_.hits, stats_.misses, stats_.compulsoryMisses);
    return result;
}

Simulation simulate(const Config& config, const std::vector<unsigned long long>& addresses) {
    Simulation simulation;
    simulation.config = config;
    Cache cache(config);
    simulation.frames.reserve(addresses.size());
    for (std::size_t i = 0; i < addresses.size(); ++i) {
        Frame frame;
        frame.access = cache.access(addresses[i], static_cast<long long>(i));
        frame.sets = cache.sets();
        frame.stats = cache.stats();
        simulation.frames.push_back(std::move(frame));
    }
    simulation.stats = cache.stats();
    return simulation;
}

std::vector<ComparisonEntry> compare(
    const std::vector<std::pair<std::string, Config>>& configs,
    const std::vector<unsigned long long>& addresses) {
    std::vector<ComparisonEntry> entries;
    entries.reserve(configs.size());
    for (const auto& item : configs) {
        Cache cache(item.second);
        for (std::size_t i = 0; i < addresses.size(); ++i) {
            cache.access(addresses[i], static_cast<long long>(i));
        }
        ComparisonEntry entry;
        entry.name = item.first;
        entry.cacheSize = item.second.cacheSize;
        entry.blockSize = item.second.blockSize;
        entry.numSets = item.second.numSets;
        entry.policy = policyName(item.second.policy);
        entry.ways = item.second.ways();
        entry.stats = cache.stats();
        entries.push_back(entry);
    }
    return entries;
}

} // namespace cache
