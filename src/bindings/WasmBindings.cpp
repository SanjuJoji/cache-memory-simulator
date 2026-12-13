// WasmBindings.cpp - JavaScript bridge.
// Emscripten compiles this file with the engine and exposes runSimulation().
#include <string>

#include <emscripten/bind.h>

#include "../api/CacheApi.h"

EMSCRIPTEN_BINDINGS(cache_simulator) {
    // JS: Module.runSimulation(JSON.stringify(request)) -> JSON string
    emscripten::function("runSimulation", &cache::handleRequest);
}
