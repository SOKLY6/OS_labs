#include "search.h"
#include "common.h"
namespace lab {
Search::Search(std::string body) {
    auto split = body.find('\n');
    if (split == std::string::npos) throw std::runtime_error("Expected text and pattern");
    text_ = body.substr(0, split);
    pattern_ = body.substr(split + 1);
    if (text_.empty() || pattern_.empty()) throw std::runtime_error("Empty text or pattern");
    if (text_.size() > max_text || pattern_.size() > max_text)
        throw std::runtime_error("String exceeds 100000000 characters");
}
void Search::step() {
    size_t budget = 65536;
    auto alnum = [](unsigned char c) { return (c >= 'A' && c <= 'Z') ||
        (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    while (!validated_ && budget--) {
        if (check_ < text_.size() + pattern_.size()) {
            auto c = check_ < text_.size() ? text_[check_] : pattern_[check_ - text_.size()];
            if (!alnum(static_cast<unsigned char>(c))) throw std::runtime_error("Alphabet must be A-Za-z0-9");
            ++check_;
        } else {
            validated_ = true;
            if (pattern_.size() > text_.size()) { done_ = true; return; }
            prefix_.resize(pattern_.size());
        }
    }
    if (!validated_) return;
    budget = 65536;
    while (!built_ && budget--) {
        if (build_ == pattern_.size()) { built_ = true; matched_ = 0; break; }
        if (pattern_[build_] == pattern_[matched_]) prefix_[build_++] = static_cast<uint32_t>(++matched_);
        else if (matched_) matched_ = prefix_[matched_ - 1];
        else prefix_[build_++] = 0;
    }
    budget = 65536;
    while (built_ && !done_ && budget--) {
        if (pos_ == text_.size()) { done_ = true; break; }
        if (text_[pos_] == pattern_[matched_]) {
            ++pos_; ++matched_;
            if (matched_ == pattern_.size()) {
                if (!result_.empty()) result_ += ';';
                result_ += std::to_string(pos_ - matched_);
                matched_ = prefix_[matched_ - 1];
            }
        } else if (matched_) matched_ = prefix_[matched_ - 1];
        else ++pos_;
    }
}
}
