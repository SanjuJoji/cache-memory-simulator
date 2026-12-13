# Cache Memory Simulator

**Live demo:** https://sanjujoji.github.io/cache-memory-simulator/

An educational cache simulator. A C++17 engine simulates a single-level cache and is
compiled to WebAssembly, so the browser runs the real engine, not a copy in JavaScript.
Set the cache shape, load a memory address sequence, then step through it access by
access and watch the cache lines change.

![Cache Memory Simulator dashboard](docs/screenshot-cache.png)

## Features

- Configure cache size, block size and number of sets.
- Policies: direct mapped, set associative with FIFO, set associative with LRU.
- Step-by-step simulation: next, previous, play and reset.
- Visual cache: every set and way, valid lines with their tag, and a highlight for the
  line that answered or was filled by the last access.
- Address breakdown into tag, set and offset, with the binary fields drawn separately.
- Hit and miss indicators, evictions named by block number.
- Hits, misses, hit rate, and first-touch (compulsory) misses.
- Comparison of cache shapes on the same address list, with a Chart.js bar chart.
- Six sample memory access sequences.
- Unit tests for address mapping, direct mapping, FIFO, LRU and the JSON layer.

## How a cache works

A cache is a small, fast copy of recently used memory. It is split into **blocks**
(also called lines). Each block holds a copy of `blockSize` bytes from main memory.

A cache with `numSets` sets and `ways` ways has `numSets × ways` lines. The number of
ways follows from the other three values:

```
lines = cacheSize / blockSize
ways  = lines / numSets
```

- `ways = 1`: every set holds one line. This is a **direct-mapped** cache.
- `ways > 1`: every set holds several lines, so one of them must be thrown out when the
  set is full. FIFO and LRU choose which line goes.

### Address mapping

The hardware splits every byte address into three parts:

```
block  = address / blockSize      (integer division)
set    = block % numSets
tag    = block / numSets
offset = address % blockSize      (byte inside the block)
```

Worked example: `cacheSize` 256 B, `blockSize` 16 B, `numSets` 16, address `0x1234` (4660):

| Step | Value |
| ---- | ----- |
| block = 4660 / 16 | 291 |
| set = 291 % 16 | 3 |
| tag = 291 / 16 | 18 |
| offset = 4660 % 16 | 4 |

The block may only live in set 3. The **tag** says which block is stored there. On an
access the cache looks in set 3: it is a **hit** when a valid line in that set has tag 18.
Otherwise it is a **miss**: the block is fetched into a free line of set 3, or into the
line that the policy picks for replacement.

A larger block size means fewer blocks in the cache but better use of spatial locality.
More sets means fewer ways, so a set fills up sooner and conflicts happen more often.

### Policies

- **Direct mapped**: one line per set. A new block always replaces the line in that set.
- **FIFO** (first in, first out): each set is a queue. The line filled first is replaced
  first, even if it was used recently.
- **LRU** (least recently used): the line that has gone longest without a hit is replaced.
  This suits loops, because the line of the loop that is still needed stays in the cache.

### Miss types

- **First-touch (compulsory) miss**: the first time a block is ever read, no cache can
  hold it yet.
- **Other miss**: the block was read before, but it was replaced since (conflict or
  capacity miss). The dashboard shows both counts, so it is easy to see how much of the
  miss rate is unavoidable.

## Architecture

The engine has no link to the user interface. One function, `handleRequest()`, takes a
JSON request and returns a JSON reply. The WebAssembly binding and the command line tool
both call it, so results are identical everywhere.

```
            ┌───────────────────────────┐
            │  C++17 cache engine       │
            │  src/cache/*              │
            └─────────────┬─────────────┘
                          │
        ┌─────────────────┼──────────────────┐
        │                 │                  │
  ┌─────▼─────┐    ┌──────▼──────┐    ┌──────▼──────┐
  │ JSON API  │    │ WebAssembly │    │ CLI + tests │
  │ src/api   │    │ (embind)    │    │ src/cli,    │
  └─────┬─────┘    └──────┬──────┘    │ tests/      │
        │                 │           └─────────────┘
  request.json      web/wasm/cache.js
                          │
                    ┌─────▼──────┐
                    │ Dashboard  │
                    │ web/*.js   │
                    └────────────┘
```

### Folder structure

```
cache-memory-simulator/
├── docs/                     screenshots for this README
├── scripts/
│   ├── build_native.sh       builds the CLI and the unit tests
│   └── build_wasm.sh         builds the WebAssembly engine
├── src/
│   ├── api/
│   │   ├── CacheApi.h
│   │   └── CacheApi.cpp      JSON in, JSON out
│   ├── bindings/
│   │   └── WasmBindings.cpp  JavaScript bridge
│   ├── cache/
│   │   ├── CacheSimulator.cpp  engine: mapping, policies, stats
│   │   ├── CacheSimulator.h
│   │   ├── Json.cpp            small JSON reader/writer
│   │   ├── Json.h
│   │   └── Types.h             Config, Line, Frame, Stats
│   └── cli/
│       └── main.cpp          command line tool
├── tests/
│   └── test_cache.cpp
└── web/
    ├── app.js                dashboard logic
    ├── index.html
    ├── samples.js            sample address sequences
    ├── styles.css
    ├── vendor/chart.umd.min.js
    └── wasm/                 built by scripts/build_wasm.sh
```

The engine keeps the cache in `std::vector<std::vector<Line>>`: one outer entry per set,
one inner entry per way. Each line holds `valid`, `tag`, `blockNumber`, `lastUsed` and
`inserted`. `lastUsed` drives LRU, `inserted` drives FIFO, and the same `Line` type can
be reused for an L2 cache later.

## Requirements

- Any modern browser and a local static file server, to use the page.
- [Emscripten](https://emscripten.org/docs/getting_started/downloads.html), to rebuild the
  WebAssembly engine.
- A C++17 compiler (GCC, Clang or MSVC), to build the CLI and run the tests.

## Installation

```bash
git clone https://github.com/SanjuJoji/cache-memory-simulator.git
cd cache-memory-simulator
```

Build the engine for the browser:

```bash
source /path/to/emsdk/emsdk_env.sh    # puts em++ on PATH
./scripts/build_wasm.sh
```

Build the native tools and run the tests:

```bash
./scripts/build_native.sh
./build/test_cache
```

## Usage

Serve the folder and open the page:

```bash
python -m http.server 8000
# then open http://localhost:8000/web/
```

The page needs HTTP, because browsers block the WebAssembly download from `file://`.

In the dashboard:

1. Set cache size, block size, number of sets and the policy. The panel shows the shape
   as "4-way set associative" and the number of lines.
2. Type addresses (decimal or `0x` hex), or pick a sample sequence.
3. Press **Simulate**, then step with **Next**, **Prev** or **Play**.
4. Read the highlighted line, the tag/set/offset breakdown and the running statistics.
5. Press **Compare** to run the same addresses on several cache shapes.

Command line:

```bash
./build/cache_simulator                      # built-in demo, all policies
./build/cache_simulator request.json         # same JSON as the page, JSON printed
```

Example request:

```json
{
  "mode": "single",
  "policy": "lru",
  "cacheSize": 64,
  "blockSize": 16,
  "numSets": 2,
  "addresses": [0, 64, 0, 128, 0]
}
```

## Sample simulation results

Cache 64 B, block 16 B, 2 sets (2 ways), LRU, addresses `0, 16, 64, 0, 128, 32, 0, 64`:

```
#    Address  Block   Set   Tag  Off  Result Line  Note
1    0x0      0       0     0    0    MISS   0     miss (first touch)
2    0x10     1       1     0    0    MISS   0     miss (first touch)
3    0x40     4       0     2    0    MISS   1     miss (first touch)
4    0x0      0       0     0    0    HIT    0     hit
5    0x80     8       0     4    0    MISS   1     miss (first touch)
6    0x20     2       0     1    0    MISS   0     miss (first touch)
7    0x0      0       0     0    0    MISS   1     miss, evicted block 8
8    0x40     4       0     2    0    MISS   0     miss, evicted block 2

Hits 1, misses 7, hit rate 12.50%, first-touch misses 5
```

Same addresses, different cache shapes (addresses `0, 64, 0, 128, 0`):

| Configuration | Hits | Misses | Hit rate |
| ------------- | ---- | ------ | -------- |
| Direct mapped, 64 B, 4 sets, 16 B blocks | 0 | 5 | 0% |
| 2-way FIFO, 64 B, 2 sets, 16 B blocks | 1 | 4 | 20% |
| 2-way LRU, 64 B, 2 sets, 16 B blocks | 2 | 3 | 40% |
| Fully associative LRU, 64 B, 1 set, 16 B blocks | 2 | 3 | 40% |

FIFO and LRU differ here because FIFO keeps the oldest line, which is the one the loop is
about to reuse, while LRU keeps the most recently used line.

The 32-step sequential walk on a 256 B, 16 B, 4-set, 4-way LRU cache gives 24 hits,
8 misses, a 75% hit rate and 16 first-touch misses. Doubling the block size raises it to
87.5%, because each block then covers twice as many of the sequential bytes.

## Tests

`tests/test_cache.cpp` checks the mapping maths, direct mapping conflicts, FIFO against
LRU on one sequence, a fully associative cache, validation rules and the JSON layer.

```bash
./scripts/build_native.sh
./build/test_cache
```

## Limits

- Cache size up to 1 MiB, block size up to 8 KiB, up to 1024 sets, up to 64 ways.
- Up to 4096 addresses per run.
- Byte addresses up to `0xFFFFFFFF`.
- One cache level. The page draws every line, so very large caches scroll.

## Adding L2 later

The engine is built for this extension:

1. `Cache` takes a config and returns one result per access; an L2 is a second `Cache`
   object with its own config.
2. On an L1 miss, pass the same address to the L2 cache and record both results.
3. `Frame` already holds a snapshot of one cache; give it one snapshot per level and the
   dashboard can draw two grids side by side.
4. The JSON request can grow a `"levels"` array without changing the existing fields.

## License

MIT
