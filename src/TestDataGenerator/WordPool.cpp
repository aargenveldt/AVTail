#include "WordPool.h"

#include <array>

namespace tdg {

namespace {

// A static pool of common English words, combined at random into space
// separated pseudo-text (a simple stand-in for a Lorem-Ipsum generator).
constexpr std::array<const char*, 120> kWords = {
    "the",        "quick",     "brown",      "fox",        "jumps",     "over",
    "lazy",       "dog",       "system",     "process",    "thread",    "value",
    "request",    "response",  "server",     "client",     "network",   "connection",
    "timeout",    "buffer",    "memory",     "allocation", "pointer",   "reference",
    "object",     "instance",  "method",     "function",   "return",    "result",
    "error",      "warning",   "message",    "queue",      "worker",    "task",
    "session",    "context",   "handler",    "callback",   "event",     "listener",
    "config",     "setting",   "option",     "default",    "custom",    "user",
    "account",    "profile",   "database",   "table",      "column",    "row",
    "index",      "query",     "transaction","commit",     "rollback",  "cache",
    "file",       "path",      "directory",  "stream",     "reader",    "writer",
    "encode",     "decode",    "format",     "parse",      "token",     "pattern",
    "match",      "search",    "filter",     "sort",       "order",     "limit",
    "offset",     "batch",     "chunk",      "block",      "segment",   "packet",
    "header",     "payload",   "checksum",   "hash",       "signature", "certificate",
    "protocol",   "endpoint",  "gateway",    "router",     "cluster",   "node",
    "shard",      "replica",   "backup",     "restore",    "snapshot",  "version",
    "release",    "build",     "deploy",     "pipeline",   "monitor",   "metric",
    "latency",    "throughput","capacity",   "resource",   "cpu",       "disk",
    "bandwidth",  "socket",    "port",       "address",    "domain",    "region",
};

} // namespace

std::string GenerateWordText(std::mt19937_64& rng, size_t length) {
    if (length == 0) {
        return {};
    }

    std::uniform_int_distribution<size_t> wordIndex(0, kWords.size() - 1);

    std::string result;
    result.reserve(length);
    while (result.size() < length) {
        if (!result.empty()) {
            result += ' ';
            if (result.size() >= length) {
                result.resize(length);
                break;
            }
        }
        const std::string word = kWords[wordIndex(rng)];
        const size_t remaining = length - result.size();
        if (word.size() <= remaining) {
            result += word;
        } else {
            result += word.substr(0, remaining);
        }
    }
    return result;
}

} // namespace tdg
