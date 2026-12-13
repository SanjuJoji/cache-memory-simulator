// CacheSimulator.h - the simulation engine.
// The engine knows nothing about the user interface: give it a configuration
// and a list of addresses, and it returns the cache contents after every
// access. That keeps the maths testable and lets L2 be added later by running
// two engines in a row.
#pragma once

#include <string>
#include <unordered_set>
#include <vector>

#include "Types.h"

namespace cache {

class Cache {
  public:
    explicit Cache(const Config& config);

    // Reads one byte address. `tick` orders accesses for FIFO and LRU.
    AccessResult access(unsigned long long address, long long tick);

    const Config& config() const { return config_; }
    int ways() const { return config_.ways(); }
    const std::vector<std::vector<Line>>& sets() const { return sets_; }
    const Stats& stats() const { return stats_; }

  private:
    // Adds the address to the stats and returns the filled result.
    AccessResult handleMiss(AccessResult result, long long tick);
    AccessResult handleHit(AccessResult result, int line, long long tick);
    int findVictim(int set) const;
    void computeRates();

    Config config_;
    int ways_ = 1;
    std::vector<std::vector<Line>> sets_;
    Stats stats_;
    std::unordered_set<unsigned long long> seenBlocks_;
};

// Splits an address into block number, set index, tag and offset.
AddressParts decodeAddress(const Config& config, unsigned long long address);

// Runs one configuration over the whole address list and keeps a snapshot of
// the cache after each access.
Simulation simulate(const Config& config, const std::vector<unsigned long long>& addresses);

// Runs several configurations over the same address list (comparison view).
std::vector<ComparisonEntry> compare(
    const std::vector<std::pair<std::string, Config>>& configs,
    const std::vector<unsigned long long>& addresses);

} // namespace cache
