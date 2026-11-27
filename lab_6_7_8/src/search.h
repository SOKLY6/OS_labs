#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace lab {
// Incremental KMP: one bounded step leaves time for IPC and ping processing.
class Search {
    std::string text_, pattern_, result_;
    std::vector<uint32_t> prefix_;
    size_t build_ = 1, pos_ = 0, matched_ = 0, check_ = 0;
    bool built_ = false, done_ = false, validated_ = false;
public:
    explicit Search(std::string body);
    void step();
    bool done() const { return done_; }
    std::string result() const { return result_.empty() ? "-1" : result_; }
};
}
