#include "CacheApi.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "../cache/CacheSimulator.h"
#include "../cache/Json.h"

namespace cache {

namespace {

constexpr unsigned long long kMaxAddress = 0xFFFFFFFFull;

std::string errorReply(const std::string& message) {
    json::Writer writer;
    writer.beginObject();
    writer.key("ok");
    writer.value(false);
    writer.key("error");
    writer.value(message);
    writer.endObject();
    return writer.str();
}

// Reads a whole number that may arrive as a JSON number or as a string, so
// that "0x1F" and "31" both work.
bool readUnsigned(const json::Value* value, unsigned long long& out) {
    if (value == nullptr) return false;
    if (value->isNumber()) {
        const double number = value->numberValue;
        if (!std::isfinite(number) || number < 0.0) return false;
        if (std::floor(number) != number) return false;
        out = static_cast<unsigned long long>(number);
        return true;
    }
    if (value->isString()) {
        const std::string& text = value->stringValue;
        if (text.empty()) return false;
        for (std::size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            if (!std::isxdigit(static_cast<unsigned char>(c)) && c != 'x' && c != 'X') {
                return false;
            }
        }
        char* end = nullptr;
        const unsigned long long parsed = std::strtoull(text.c_str(), &end, 0);
        if (end == nullptr || *end != '\0') return false;
        out = parsed;
        return true;
    }
    return false;
}

bool readPositiveInt(const json::Value* value, int& out) {
    unsigned long long number = 0;
    if (!readUnsigned(value, number)) return false;
    if (number > 1000000ull) return false;
    out = static_cast<int>(number);
    return true;
}

// Reads a configuration out of a JSON object. Fills `error` on failure.
bool readConfig(const json::Value& node,
                Config& config,
                std::string& error,
                const std::string& prefix) {
    std::string policyText = "direct";
    const json::Value* policyValue = node.find("policy");
    if (policyValue != nullptr) {
        if (!policyValue->asString(policyText)) {
            error = prefix + "'policy' must be a string.";
            return false;
        }
    }
    if (!parsePolicy(policyText, config.policy)) {
        error = prefix + "Unknown policy '" + policyText + "'. Use direct, fifo or lru.";
        return false;
    }
    if (!readPositiveInt(node.find("cacheSize"), config.cacheSize)) {
        error = prefix + "'cacheSize' must be a whole number.";
        return false;
    }
    if (!readPositiveInt(node.find("blockSize"), config.blockSize)) {
        error = prefix + "'blockSize' must be a whole number.";
        return false;
    }
    if (!readPositiveInt(node.find("numSets"), config.numSets)) {
        error = prefix + "'numSets' must be a whole number.";
        return false;
    }
    std::string configError;
    if (!validateConfig(config, configError)) {
        error = prefix + configError;
        return false;
    }
    return true;
}

bool readAddresses(const json::Value* node,
                   std::vector<unsigned long long>& addresses,
                   std::string& error) {
    if (node == nullptr || !node->isArray()) {
        error = "'addresses' must be an array of memory addresses.";
        return false;
    }
    if (node->arrayValue.empty()) {
        error = "Add at least one memory address before running the simulation.";
        return false;
    }
    if (node->arrayValue.size() > kMaxAccesses) {
        error = "Too many addresses. The limit is " + std::to_string(kMaxAccesses) + " per run.";
        return false;
    }
    for (std::size_t i = 0; i < node->arrayValue.size(); ++i) {
        unsigned long long address = 0;
        if (!readUnsigned(&node->arrayValue[i], address)) {
            error = "Address " + std::to_string(i + 1) +
                    " is not a valid number. Use decimal (1024) or hexadecimal (0x400).";
            return false;
        }
        if (address > kMaxAddress) {
            error = "Address " + std::to_string(i + 1) + " is too large. Use 0xFFFFFFFF at most.";
            return false;
        }
        addresses.push_back(address);
    }
    return true;
}

void writeStats(json::Writer& writer, const Stats& stats) {
    writer.beginObject();
    writer.key("accesses");
    writer.value(static_cast<double>(stats.accesses));
    writer.key("hits");
    writer.value(static_cast<double>(stats.hits));
    writer.key("misses");
    writer.value(static_cast<double>(stats.misses));
    writer.key("compulsoryMisses");
    writer.value(static_cast<double>(stats.compulsoryMisses));
    writer.key("otherMisses");
    writer.value(static_cast<double>(stats.otherMisses));
    writer.key("hitRate");
    writer.value(stats.hitRate);
    writer.key("missRate");
    writer.value(stats.missRate);
    writer.endObject();
}

void writeConfig(json::Writer& writer, const Config& config) {
    writer.beginObject();
    writer.key("cacheSize");
    writer.value(config.cacheSize);
    writer.key("blockSize");
    writer.value(config.blockSize);
    writer.key("numSets");
    writer.value(config.numSets);
    writer.key("policy");
    writer.value(policyName(config.policy));
    writer.key("ways");
    writer.value(config.ways());
    writer.endObject();
}

void writeLine(json::Writer& writer, const Line& line) {
    writer.beginObject();
    writer.key("valid");
    writer.value(line.valid);
    writer.key("tag");
    writer.value(static_cast<double>(line.tag));
    writer.key("blockNumber");
    writer.value(static_cast<double>(line.blockNumber));
    writer.key("lastUsed");
    writer.value(static_cast<double>(line.lastUsed));
    writer.key("inserted");
    writer.value(static_cast<double>(line.inserted));
    writer.endObject();
}

void writeFrame(json::Writer& writer, const Frame& frame) {
    writer.beginObject();
    writer.key("address");
    writer.value(static_cast<double>(frame.access.parts.address));
    writer.key("blockNumber");
    writer.value(static_cast<double>(frame.access.parts.blockNumber));
    writer.key("setIndex");
    writer.value(static_cast<int>(frame.access.parts.setIndex));
    writer.key("tag");
    writer.value(static_cast<double>(frame.access.parts.tag));
    writer.key("offset");
    writer.value(static_cast<double>(frame.access.parts.offset));
    writer.key("hit");
    writer.value(frame.access.hit);
    writer.key("lineIndex");
    writer.value(frame.access.lineIndex);
    writer.key("compulsory");
    writer.value(frame.access.compulsory);
    writer.key("evicted");
    writer.value(frame.access.evicted);
    writer.key("evictedTag");
    writer.value(static_cast<double>(frame.access.evictedTag));
    writer.key("evictedBlock");
    writer.value(static_cast<double>(frame.access.evictedBlock));

    writer.key("stats");
    writeStats(writer, frame.stats);

    writer.key("sets");
    writer.beginArray();
    for (const std::vector<Line>& set : frame.sets) {
        writer.beginArray();
        for (const Line& line : set) writeLine(writer, line);
        writer.endArray();
    }
    writer.endArray();
    writer.endObject();
}

} // namespace

std::string handleRequest(const std::string& requestJson) {
    json::Value request;
    std::string parseError;
    if (!json::parse(requestJson, request, parseError)) {
        return errorReply("The request is not valid JSON: " + parseError);
    }
    if (!request.isObject()) return errorReply("The request must be a JSON object.");

    std::string mode = "single";
    const json::Value* modeValue = request.find("mode");
    if (modeValue != nullptr && !modeValue->asString(mode)) {
        return errorReply("'mode' must be a string.");
    }

    std::vector<unsigned long long> addresses;
    if (!readAddresses(request.find("addresses"), addresses, parseError)) {
        return errorReply(parseError);
    }

    if (mode == "compare") {
        const json::Value* configs = request.find("configs");
        if (configs == nullptr || !configs->isArray() || configs->arrayValue.empty()) {
            return errorReply("'configs' must be an array with at least one configuration.");
        }
        if (configs->arrayValue.size() > 12) {
            return errorReply("Compare at most 12 configurations at once.");
        }
        std::vector<std::pair<std::string, Config>> parsed;
        for (std::size_t i = 0; i < configs->arrayValue.size(); ++i) {
            const json::Value& item = configs->arrayValue[i];
            const std::string prefix = "Configuration " + std::to_string(i + 1) + ": ";
            if (!item.isObject()) return errorReply(prefix + "expected an object.");
            Config config;
            if (!readConfig(item, config, parseError, prefix)) return errorReply(parseError);
            std::string name = "Config " + std::to_string(i + 1);
            const json::Value* nameValue = item.find("name");
            if (nameValue != nullptr) {
                if (!nameValue->asString(name)) {
                    return errorReply(prefix + "'name' must be a string.");
                }
            }
            parsed.emplace_back(name, config);
        }
        const std::vector<ComparisonEntry> entries = compare(parsed, addresses);

        json::Writer writer;
        writer.beginObject();
        writer.key("ok");
        writer.value(true);
        writer.key("addresses");
        writer.value(static_cast<double>(addresses.size()));
        writer.key("results");
        writer.beginArray();
        for (const ComparisonEntry& entry : entries) {
            writer.beginObject();
            writer.key("name");
            writer.value(entry.name);
            writer.key("config");
            writer.beginObject();
            writer.key("cacheSize");
            writer.value(entry.cacheSize);
            writer.key("blockSize");
            writer.value(entry.blockSize);
            writer.key("numSets");
            writer.value(entry.numSets);
            writer.key("policy");
            writer.value(entry.policy);
            writer.key("ways");
            writer.value(entry.ways);
            writer.endObject();
            writer.key("stats");
            writeStats(writer, entry.stats);
            writer.endObject();
        }
        writer.endArray();
        writer.endObject();
        return writer.str();
    }

    if (mode != "single") return errorReply("Unknown mode '" + mode + "'. Use single or compare.");

    Config config;
    if (!readConfig(request, config, parseError, "")) return errorReply(parseError);

    const Simulation simulation = simulate(config, addresses);

    json::Writer writer;
    writer.beginObject();
    writer.key("ok");
    writer.value(true);
    writer.key("config");
    writeConfig(writer, config);
    writer.key("addresses");
    writer.value(static_cast<double>(addresses.size()));
    writer.key("stats");
    writeStats(writer, simulation.stats);
    writer.key("frames");
    writer.beginArray();
    for (const Frame& frame : simulation.frames) writeFrame(writer, frame);
    writer.endArray();
    writer.endObject();
    return writer.str();
}

} // namespace cache
