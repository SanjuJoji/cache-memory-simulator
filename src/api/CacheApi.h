// CacheApi.h - JSON in, JSON out. The only entry point the browser needs.
#pragma once

#include <string>

namespace cache {

// Single run request:
//   { "mode": "single",
//     "policy": "direct" | "fifo" | "lru",
//     "cacheSize": 256, "blockSize": 16, "numSets": 16,
//     "addresses": [16, "0x20", 48] }
//
// Reply:
//   { "ok": true,
//     "config": { "cacheSize": 256, "blockSize": 16, "numSets": 16, "policy": "lru", "ways": 16 },
//     "frames": [ { "address": 16, "blockNumber": 1, "setIndex": 1, "tag": 0, "offset": 0,
//                   "hit": false, "lineIndex": 0, "evicted": false, "compulsory": true,
//                   "stats": {...}, "sets": [[{"valid": true, "tag": 0, ...}]] } ],
//     "stats": { "accesses": 1, "hits": 0, "misses": 1, "compulsoryMisses": 1,
//                "otherMisses": 0, "hitRate": 0, "missRate": 100 } }
//
// Comparison request uses "mode": "compare", the same "addresses" and a
// "configs" array of { "name", "cacheSize", "blockSize", "numSets", "policy" }.
// The reply is { "ok": true, "results": [ { "name", "config", "stats" } ] }.
// Errors always look like { "ok": false, "error": "message" }.
std::string handleRequest(const std::string& requestJson);

} // namespace cache
