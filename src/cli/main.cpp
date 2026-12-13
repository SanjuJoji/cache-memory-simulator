// main.cpp - command line front end.
// Uses the same engine as the browser build, so results can be checked without
// a web server. Run without arguments for the built-in demo, or pass a JSON
// request file (the same format the dashboard sends).
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../api/CacheApi.h"
#include "../cache/CacheSimulator.h"

namespace {

const char* policyLabel(const std::string& policy) {
    if (policy == "direct") return "direct mapped";
    if (policy == "fifo") return "set associative, FIFO";
    if (policy == "lru") return "set associative, LRU";
    return policy.c_str();
}

void printTable(const cache::Simulation& simulation) {
    const cache::Config& config = simulation.config;
    std::printf("Cache: %d bytes, block %d bytes, %d sets, %d way(s), %s\n\n",
                config.cacheSize, config.blockSize, config.numSets, config.ways(),
                policyLabel(cache::policyName(config.policy)));

    std::printf("%-4s %-8s %-7s %-5s %-4s %-7s %-6s %-6s %s\n", "#", "Address",
                "Block", "Set", "Tag", "Off", "Result", "Line", "Note");
    for (std::size_t i = 0; i < simulation.frames.size(); ++i) {
        const cache::Frame& frame = simulation.frames[i];
        std::string note;
        if (frame.access.hit) {
            note = "hit";
        } else if (frame.access.compulsory) {
            note = "miss (first touch)";
        } else if (frame.access.evicted) {
            note = "miss, evicted block " +
                   std::to_string(frame.access.evictedBlock);
        } else {
            note = "miss, free line";
        }
        std::printf("%-4zu 0x%-6llX %-7llu %-5u %-4u %-7u %-6s %-6d %s\n", i + 1,
                    frame.access.parts.address, frame.access.parts.blockNumber,
                    frame.access.parts.setIndex, frame.access.parts.tag,
                    frame.access.parts.offset, frame.access.hit ? "HIT" : "MISS",
                    frame.access.lineIndex, note.c_str());
    }

    std::printf("\nLast cache contents (set: tags):\n");
    if (!simulation.frames.empty()) {
        const std::vector<std::vector<cache::Line>>& sets = simulation.frames.back().sets;
        for (std::size_t set = 0; set < sets.size(); ++set) {
            std::printf("  set %-3zu:", set);
            for (const cache::Line& line : sets[set]) {
                if (line.valid) {
                    std::printf(" [tag %u]", line.tag);
                } else {
                    std::printf(" [ -- ]");
                }
            }
            std::printf("\n");
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        std::ifstream file(argv[1]);
        if (!file) {
            std::fprintf(stderr, "Cannot open %s\n", argv[1]);
            return 1;
        }
        std::stringstream buffer;
        buffer << file.rdbuf();
        std::printf("%s\n", cache::handleRequest(buffer.str()).c_str());
        return 0;
    }

    // Demo: a 4-set cache with 2 ways and a sequence with conflicts.
    cache::Config config;
    config.cacheSize = 64;
    config.blockSize = 16;
    config.numSets = 2;
    config.policy = cache::Policy::Lru;

    const std::vector<unsigned long long> addresses = {0, 16, 64, 0, 128, 32, 0, 64};

    const cache::Simulation simulation = cache::simulate(config, addresses);
    printTable(simulation);
    std::printf("\nHits %lld, misses %lld, hit rate %.2f%%, compulsory misses %lld\n",
                simulation.stats.hits, simulation.stats.misses, simulation.stats.hitRate,
                simulation.stats.compulsoryMisses);

    // Compare the same sequence for a few cache shapes.
    std::vector<std::pair<std::string, cache::Config>> configs;
    cache::Config direct;
    direct.cacheSize = 64;
    direct.blockSize = 16;
    direct.numSets = 4;
    direct.policy = cache::Policy::DirectMapped;
    configs.emplace_back("Direct 64B, 4 sets", direct);

    cache::Config fifo = config;
    fifo.policy = cache::Policy::Fifo;
    configs.emplace_back("2-way FIFO 64B", fifo);
    configs.emplace_back("2-way LRU 64B", config);

    cache::Config big;
    big.cacheSize = 128;
    big.blockSize = 16;
    big.numSets = 4;
    big.policy = cache::Policy::Lru;
    configs.emplace_back("4-way LRU 128B", big);

    const std::vector<cache::ComparisonEntry> entries = cache::compare(configs, addresses);
    std::printf("\n%-22s %-8s %-8s %-9s %s\n", "Configuration", "Hits", "Misses", "Hit rate",
                "Compulsory");
    for (const cache::ComparisonEntry& entry : entries) {
        std::printf("%-22s %-8lld %-8lld %-9.2f %lld\n", entry.name.c_str(), entry.stats.hits,
                    entry.stats.misses, entry.stats.hitRate, entry.stats.compulsoryMisses);
    }
    return 0;
}
