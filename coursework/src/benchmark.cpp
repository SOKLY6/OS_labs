#include "allocator.h"
#include "arena.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>
using namespace course;
using Clock = std::chrono::steady_clock;
constexpr std::size_t arenaSize = 1 << 20;
constexpr std::size_t count = 4000;
constexpr int rounds = 12;
struct Row {
    double allocNs = 0, freeNs = 0, utilization = 0, efficiency = 0;
    std::size_t attempts = 0, successes = 0;
};
Row run(Algorithm algorithm, const std::vector<std::size_t>& sizes,
        const std::vector<std::size_t>& order) {
    Arena arena(arenaSize);
    std::memset(arena.data, 0, arena.size); // Fault in pages before timing.
    Allocator allocator(arena.data, arena.size, algorithm);
    std::vector<void*> pointers(count, nullptr), released(count, nullptr);
    Row row;
    for (int round = 0; round < rounds; ++round) {
        auto start = Clock::now();
        for (std::size_t i = 0; i < count; ++i) pointers[i] = allocator.allocate(sizes[i]);
        auto end = Clock::now();
        row.allocNs += std::chrono::duration<double, std::nano>(end - start).count();
        row.attempts += count;
        row.utilization += static_cast<double>(allocator.requested()) / allocator.capacity();
        if (allocator.occupied()) row.efficiency += static_cast<double>(allocator.requested()) / allocator.occupied();
        std::size_t n = 0;
        for (auto i : order) if (pointers[i]) released[n++] = pointers[i];
        row.successes += n;
        start = Clock::now();
        for (std::size_t i = 0; i < n; ++i) allocator.release(released[i]);
        end = Clock::now();
        row.freeNs += std::chrono::duration<double, std::nano>(end - start).count();
    }
    row.allocNs /= row.attempts;
    row.freeNs = row.successes ? row.freeNs / row.successes : 0;
    row.utilization /= rounds;
    row.efficiency /= rounds;
    return row;
}
int main() {
    try {
        std::cout << "scenario,algorithm,repeat,attempts,successes,alloc_ns_per_attempt,free_ns_per_success,utilization,block_efficiency\n";
        for (const auto* scenario : {"fixed64", "mixed", "boundary"}) {
            std::mt19937 random(19);
            std::vector<std::size_t> sizes(count), order(count);
            for (auto& size : sizes) {
                if (std::strcmp(scenario, "fixed64") == 0) size = 64;
                else if (std::strcmp(scenario, "mixed") == 0) size = 1 + random() % 2048;
                else { const std::size_t choices[] = {33, 65, 129, 257, 513, 1025}; size = choices[random() % 6]; }
            }
            std::iota(order.begin(), order.end(), 0);
            std::shuffle(order.begin(), order.end(), random);
            for (int repeat = -1; repeat < 7; ++repeat) {
                // Alternate execution order; repeat -1 warms up and is discarded.
                for (int k = 0; k < 2; ++k) {
                    auto algorithm = (k + repeat + 1) % 2 ? Algorithm::PowerOfTwo : Algorithm::BestFit;
                    auto row = run(algorithm, sizes, order);
                    if (repeat < 0) continue;
                    std::cout << scenario << ',' << (algorithm == Algorithm::BestFit ? "best_fit" : "power_of_two")
                        << ',' << repeat << ',' << row.attempts << ',' << row.successes << ','
                        << std::fixed << std::setprecision(6) << row.allocNs << ',' << row.freeNs << ','
                        << row.utilization << ',' << row.efficiency << '\n';
                }
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
