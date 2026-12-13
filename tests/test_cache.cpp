// test_cache.cpp - unit tests for address mapping, replacement policies and
// the JSON layer. Self-contained runner, no test framework needed.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/api/CacheApi.h"
#include "../src/cache/CacheSimulator.h"
#include "../src/cache/Json.h"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::printf("  FAIL: %s\n", what.c_str());
    }
}

void checkEqual(long long actual, long long expected, const std::string& what) {
    ++checks;
    if (actual != expected) {
        ++failures;
        std::printf("  FAIL: %s (expected %lld, got %lld)\n", what.c_str(), expected, actual);
    }
}

void checkClose(double actual, double expected, const std::string& what) {
    ++checks;
    if (std::fabs(actual - expected) > 1.0e-6) {
        ++failures;
        std::printf("  FAIL: %s (expected %.4f, got %.4f)\n", what.c_str(), expected, actual);
    }
}

cache::Config makeConfig(int cacheSize, int blockSize, int numSets, cache::Policy policy) {
    cache::Config config;
    config.cacheSize = cacheSize;
    config.blockSize = blockSize;
    config.numSets = numSets;
    config.policy = policy;
    return config;
}

void testDecode() {
    std::printf("Address mapping\n");
    const cache::Config config = makeConfig(256, 16, 16, cache::Policy::DirectMapped);

    const cache::AddressParts parts = cache::decodeAddress(config, 0x1234);
    checkEqual(static_cast<long long>(parts.blockNumber), 291, "decode: block number");
    checkEqual(parts.setIndex, 3, "decode: set index");
    checkEqual(parts.tag, 18, "decode: tag");
    checkEqual(parts.offset, 4, "decode: offset");

    // Same block, different byte inside it.
    const cache::AddressParts next = cache::decodeAddress(config, 0x1235);
    checkEqual(next.setIndex, parts.setIndex, "decode: same block uses the same set");
    checkEqual(next.offset, 5, "decode: offset moves by one byte");

    // A block size larger than the cache block still maps by division.
    const cache::Config bigBlock = makeConfig(1024, 64, 4, cache::Policy::DirectMapped);
    const cache::AddressParts wide = cache::decodeAddress(bigBlock, 1023);
    checkEqual(static_cast<long long>(wide.blockNumber), 15, "decode: 1023 / 64 = 15");
    checkEqual(wide.setIndex, 3, "decode: 15 % 4 = 3");
    checkEqual(wide.tag, 3, "decode: 15 / 4 = 3");
    checkEqual(wide.offset, 63, "decode: 1023 % 64 = 63");

    // Set associativity: two blocks with the same set index differ in the tag.
    const cache::Config twoWays = makeConfig(64, 16, 2, cache::Policy::Lru);
    checkEqual(twoWays.ways(), 2, "decode: 64 / (16 * 2) = 2 ways");
    const cache::AddressParts a = cache::decodeAddress(twoWays, 0);
    const cache::AddressParts b = cache::decodeAddress(twoWays, 64);
    checkEqual(a.setIndex, b.setIndex, "decode: blocks 0 and 4 share set 0");
    check(b.tag != a.tag, "decode: blocks in the same set have different tags");
}

void testDirectMapped() {
    std::printf("Direct mapped cache\n");
    const cache::Config config = makeConfig(64, 16, 4, cache::Policy::DirectMapped);
    const std::vector<unsigned long long> addresses = {0, 64, 0};
    const cache::Simulation simulation = cache::simulate(config, addresses);

    checkEqual(simulation.stats.accesses, 3, "direct: three accesses");
    checkEqual(simulation.stats.misses, 3, "direct: every access misses (tag conflict)");
    checkEqual(simulation.stats.hits, 0, "direct: no hits");
    checkEqual(simulation.stats.compulsoryMisses, 2, "direct: two first-touch misses");
    checkClose(simulation.stats.missRate, 100.0, "direct: miss rate");

    // Block 0 and block 4 share set 0, so the third access evicts the first.
    check(simulation.frames[1].access.evicted, "direct: second access evicts block 0");
    checkEqual(simulation.frames[1].access.evictedBlock, 0, "direct: evicted block number");
    check(simulation.frames[2].access.evicted, "direct: third access evicts block 4");
    checkEqual(simulation.frames[2].access.lineIndex, 0, "direct: only one line per set");
}

void testSameBlockHits() {
    std::printf("Hits inside one block\n");
    const cache::Config config = makeConfig(256, 16, 16, cache::Policy::DirectMapped);
    const std::vector<unsigned long long> addresses = {0, 4, 8, 12};
    const cache::Simulation simulation = cache::simulate(config, addresses);

    checkEqual(simulation.stats.hits, 3, "block hits: 3 hits inside one block");
    checkEqual(simulation.stats.misses, 1, "block hits: one miss");
    checkEqual(simulation.stats.compulsoryMisses, 1, "block hits: one compulsory miss");
    checkClose(simulation.stats.hitRate, 75.0, "block hits: hit rate is 75%");
}

void testFifoVersusLru() {
    std::printf("FIFO and LRU replacement\n");
    // 64 bytes, 16-byte blocks, 2 sets -> 4 lines, 2 ways per set.
    const std::vector<unsigned long long> addresses = {0, 64, 0, 128, 0};

    const cache::Simulation fifo = cache::simulate(makeConfig(64, 16, 2, cache::Policy::Fifo), addresses);
    const cache::Simulation lru = cache::simulate(makeConfig(64, 16, 2, cache::Policy::Lru), addresses);

    checkEqual(fifo.config.ways(), 2, "replacement: two ways per set");

    // FIFO keeps the line that arrived first, so the third 0 misses.
    checkEqual(fifo.stats.hits, 1, "fifo: one hit");
    checkEqual(fifo.stats.misses, 4, "fifo: four misses");
    // LRU keeps the line used most recently, so the third 0 hits.
    checkEqual(lru.stats.hits, 2, "lru: two hits");
    checkEqual(lru.stats.misses, 3, "lru: three misses");
    checkEqual(lru.stats.compulsoryMisses, 3, "lru: three compulsory misses");

    check(fifo.frames[3].access.evicted, "fifo: access 4 evicts a line");
    checkEqual(fifo.frames[3].access.evictedTag, 0, "fifo: evicts tag 0 (first in)");
    checkEqual(lru.frames[3].access.evictedTag, 2, "lru: evicts tag 2 (least recently used)");
    check(fifo.frames[4].access.evicted, "fifo: access 5 also misses");
    check(lru.frames[4].access.hit, "lru: access 5 hits");

    // A fresh line is used before any valid line is replaced.
    check(!fifo.frames[0].access.evicted, "fifo: first access uses a free line");
    check(!fifo.frames[1].access.evicted, "fifo: second access uses a free line");
}

void testFullyAssociative() {
    std::printf("Fully associative cache (one set)\n");
    const cache::Config config = makeConfig(64, 16, 1, cache::Policy::Lru);
    checkEqual(config.ways(), 4, "associative: 64 / (16 * 1) = 4 ways");

    const std::vector<unsigned long long> addresses = {0, 16, 32, 48};
    const cache::Simulation simulation = cache::simulate(config, addresses);
    checkEqual(simulation.stats.misses, 4, "associative: four different blocks fit");
    checkEqual(simulation.frames[3].sets[0][3].valid ? 1 : 0, 1, "associative: last line is used");

    // A fifth block must replace the least recently used one.
    const std::vector<unsigned long long> more = {0, 16, 32, 48, 64};
    const cache::Simulation replaced = cache::simulate(config, more);
    check(replaced.frames[4].access.evicted, "associative: fifth block evicts");
    checkEqual(replaced.frames[4].access.evictedBlock, 0, "associative: block 0 goes out");
}

void testValidation() {
    std::printf("Configuration validation\n");
    std::string error;

    check(!cache::validateConfig(makeConfig(100, 16, 4, cache::Policy::DirectMapped), error),
          "validation: cache size must be a power of two");
    check(!cache::validateConfig(makeConfig(64, 12, 4, cache::Policy::DirectMapped), error),
          "validation: block size must be a power of two");
    check(!cache::validateConfig(makeConfig(64, 16, 3, cache::Policy::DirectMapped), error),
          "validation: number of sets must be a power of two");
    check(!cache::validateConfig(makeConfig(64, 16, 8, cache::Policy::DirectMapped), error),
          "validation: more sets than blocks is rejected");
    check(!cache::validateConfig(makeConfig(64, 16, 2, cache::Policy::DirectMapped), error),
          "validation: direct mapping with 2 ways is rejected");
    check(!cache::validateConfig(makeConfig(32, 64, 1, cache::Policy::DirectMapped), error),
          "validation: block larger than the cache is rejected");
    check(cache::validateConfig(makeConfig(64, 16, 4, cache::Policy::DirectMapped), error),
          "validation: a valid direct mapped cache passes");
    check(cache::validateConfig(makeConfig(64, 16, 2, cache::Policy::Fifo), error),
          "validation: a valid 2-way cache passes");

    check(!error.empty() == false, "validation: error message is cleared on success");
}

void testApi() {
    std::printf("JSON API\n");
    std::string error;
    const std::string request =
        R"({"mode":"single","policy":"lru","cacheSize":64,"blockSize":16,"numSets":2,)"
        R"("addresses":[0,64,"0x40",0,128]})";
    const std::string reply = cache::handleRequest(request);

    json::Value value;
    check(json::parse(reply, value, error), "api: single reply is valid JSON");

    const json::Value* ok = value.find("ok");
    check(ok != nullptr && ok->type == json::Value::Type::Bool && ok->boolValue,
          "api: single reply says ok");

    const json::Value* frames = value.find("frames");
    check(frames != nullptr && frames->isArray() && frames->arrayValue.size() == 5,
          "api: one frame per access");

    const json::Value* stats = value.find("stats");
    double hits = -1.0;
    double hitRate = -1.0;
    if (stats != nullptr) {
        if (const json::Value* hitNode = stats->find("hits")) hitNode->asNumber(hits);
        if (const json::Value* rateNode = stats->find("hitRate")) rateNode->asNumber(hitRate);
    }
    checkClose(hits, 2.0, "api: LRU hits from the reply");
    checkClose(hitRate, 40.0, "api: hit rate 2 of 5 = 40%");

    if (frames != nullptr && !frames->arrayValue.empty()) {
        const json::Value& first = frames->arrayValue[0];
        const json::Value* sets = first.find("sets");
        check(sets != nullptr && sets->isArray() && sets->arrayValue.size() == 2,
              "api: cache snapshot has both sets");
    }

    const std::string compareRequest =
        R"({"mode":"compare","addresses":[0,64,0,128,0],"configs":[)"
        R"({"name":"direct","cacheSize":64,"blockSize":16,"numSets":4,"policy":"direct"},)"
        R"({"name":"lru","cacheSize":64,"blockSize":16,"numSets":2,"policy":"lru"}]})";
    const std::string compareReply = cache::handleRequest(compareRequest);
    json::Value compareValue;
    check(json::parse(compareReply, compareValue, error), "api: compare reply is valid JSON");
    const json::Value* results = compareValue.find("results");
    check(results != nullptr && results->isArray() && results->arrayValue.size() == 2,
          "api: compare returns one row per configuration");

    // Errors must be readable and never crash.
    check(cache::handleRequest("not json").find("\"ok\":false") != std::string::npos,
          "api: invalid JSON gives an error");
    check(cache::handleRequest(R"({"addresses":[]})").find("\"ok\":false") != std::string::npos,
          "api: empty address list gives an error");
    check(cache::handleRequest(R"({"addresses":[1],"cacheSize":100,"blockSize":16,"numSets":4})")
              .find("\"ok\":false") != std::string::npos,
          "api: bad cache size gives an error");
    check(cache::handleRequest(R"({"addresses":["oops"]})").find("\"ok\":false") !=
              std::string::npos,
          "api: bad address text gives an error");
}

} // namespace

int main() {
    testDecode();
    testDirectMapped();
    testSameBlockHits();
    testFifoVersusLru();
    testFullyAssociative();
    testValidation();
    testApi();

    std::printf("\n%d checks, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
