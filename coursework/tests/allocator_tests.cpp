#include "allocator.h"
#include "arena.h"
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>
using namespace course;
void check(bool value) { if (!value) throw std::runtime_error("Test failed"); }
int main() {
    try {
        bool rejected = false;
        try { Allocator bad(nullptr, 1024, Algorithm::BestFit); }
        catch (const std::invalid_argument&) { rejected = true; }
        check(rejected);
        for (auto algorithm : {Algorithm::BestFit, Algorithm::PowerOfTwo}) {
            Arena arena(1 << 20);
            Allocator a(arena.data, arena.size, algorithm);
            check(!a.allocate(0));
            check(!a.allocate(std::numeric_limits<std::size_t>::max()));
            check(!a.allocate(arena.size));
            a.release(nullptr);
            struct Live { void* p; std::size_t n; unsigned char value; };
            std::vector<Live> live;
            std::mt19937 random(19);
            for (int i = 0; i < 20000; ++i) {
                if (!live.empty() && random() % 2) {
                    auto index = random() % live.size();
                    auto item = live[index];
                    for (std::size_t j = 0; j < item.n; ++j)
                        check(static_cast<unsigned char*>(item.p)[j] == item.value);
                    a.release(item.p);
                    live[index] = live.back(); live.pop_back();
                } else {
                    auto n = 1 + random() % 4096;
                    if (void* p = a.allocate(n)) {
                        check(reinterpret_cast<std::uintptr_t>(p) % alignof(std::max_align_t) == 0);
                        auto value = static_cast<unsigned char>(random());
                        std::memset(p, value, n); live.push_back({p, n, value});
                    }
                }
                std::size_t total = 0;
                for (auto item : live) total += item.n;
                check(total == a.requested());
                check(a.requested() <= a.occupied() && a.occupied() <= a.capacity());
            }
            for (auto item : live) {
                for (std::size_t j = 0; j < item.n; ++j)
                    check(static_cast<unsigned char*>(item.p)[j] == item.value);
                a.release(item.p);
            }
            check(a.requested() == 0 && a.occupied() == 0);
        }
        {
            Arena arena(4096); Allocator a(arena.data, arena.size, Algorithm::BestFit);
            void* large = a.allocate(512); void* guard = a.allocate(16);
            void* small = a.allocate(128); void* guard2 = a.allocate(16);
            check(large && guard && small && guard2);
            a.release(large); a.release(small);
            void* chosen = a.allocate(100); check(chosen == small);
            a.release(chosen); a.release(guard); a.release(guard2);
            void* merged = a.allocate(4000); check(merged); a.release(merged);
        }
        for (auto algorithm : {Algorithm::BestFit, Algorithm::PowerOfTwo}) {
            Arena arena(4096); Allocator a(arena.data, arena.size, algorithm);
            std::vector<void*> blocks;
            while (void* p = a.allocate(33)) blocks.push_back(p);
            check(!blocks.empty()); check(!a.allocate(33));
            auto* last = blocks.back(); a.release(last); blocks.pop_back();
            void* reused = a.allocate(33); check(reused == last); a.release(reused);
            for (auto* p : blocks) a.release(p);
            check(a.requested() == 0 && a.occupied() == 0);
        }
        // Demonstrate class retention versus coalescing after complete release.
        for (auto algorithm : {Algorithm::BestFit, Algorithm::PowerOfTwo}) {
            Arena arena(4096); Allocator a(arena.data, arena.size, algorithm);
            std::vector<void*> blocks;
            while (void* p = a.allocate(1)) blocks.push_back(p);
            for (auto* p : blocks) a.release(p);
            void* large = a.allocate(2048);
            check((large != nullptr) == (algorithm == Algorithm::BestFit));
            a.release(large);
        }
        std::cout << "All allocator tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
