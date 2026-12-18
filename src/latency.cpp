#ifdef USE_V2
#include "v2/orderbook.h"
#else
#include "orderbook.h"
#endif
#include <iostream>
#include <random>
#include <vector>
#include <chrono>
#include <cstdlib>
#include <algorithm>

// Same operations as bench.cpp (same seed -> same 1M ops, same trades).
struct Op
{
    int type {};      // 0 limit, 1 market, 2 cancel, 3 reduce, 4 changePrice
    int id {};
    Side side {};
    int price {};
    int qty {};
};

std::vector<Op> makeOps(int n, unsigned int seed)
{
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> pickOp(0, 99);
    std::uniform_int_distribution<int> pickPrice(4950, 5050);
    std::uniform_int_distribution<int> pickQty(1, 100);
    std::uniform_int_distribution<int> pickSide(0, 1);

    std::vector<Op> ops;
    ops.reserve(n);
    int nextId = 1;
    for (int i = 0; i < n; ++i)
    {
        Op op;
        int r = pickOp(rng);
        op.side = (pickSide(rng) == 0) ? Side::Buy : Side::Sell;
        op.price = pickPrice(rng);
        op.qty = pickQty(rng);
        if (r < 50)      { op.type = 0; op.id = nextId; ++nextId; }
        else if (r < 55) { op.type = 1; op.id = nextId; ++nextId; }
        else
        {
            std::uniform_int_distribution<int> pickOld(1, nextId);
            op.id = pickOld(rng);
            if (r < 80)      op.type = 2;
            else if (r < 90) op.type = 3;
            else             op.type = 4;
        }
        ops.push_back(op);
    }
    return ops;
}

// Value at percentile p (0..100) of an already SORTED vector.
long long percentile(const std::vector<long long>& sorted, double p)
{
    if (sorted.empty()) return 0;
    std::size_t index = (std::size_t)(p / 100.0 * (sorted.size() - 1));
    return sorted[index];
}

void printRow(const char* name, std::vector<long long>& times)
{
    std::sort(times.begin(), times.end());
    std::cout << name << "\t" << times.size()
              << "\t" << percentile(times, 50)
              << "\t" << percentile(times, 90)
              << "\t" << percentile(times, 99)
              << "\t" << percentile(times, 99.9)
              << "\t" << percentile(times, 99.99)
              << "\t" << (times.empty() ? 0 : times.back()) << "\n";
}

long long nanosBetween(std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b)
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count();
}

int main(int argc, char* argv[])
{
    int n = 1000000;
    unsigned int seed = 42;
    int runs = 3;
    if (argc > 1) n = std::atoi(argv[1]);
    if (argc > 2) seed = (unsigned int)std::atoi(argv[2]);
    if (argc > 3) runs = std::atoi(argv[3]);

    std::vector<Op> ops = makeOps(n, seed);       // not timed

    // 1) Timer overhead: two now() calls with nothing in between.
    //    Every per-op number below includes about this much extra.
    std::vector<long long> empty(n);
    for (int i = 0; i < n; ++i)
    {
        std::chrono::steady_clock::time_point a = std::chrono::steady_clock::now();
        std::chrono::steady_clock::time_point b = std::chrono::steady_clock::now();
        empty[i] = nanosBetween(a, b);
    }
    std::sort(empty.begin(), empty.end());
    std::cout << "timer overhead (empty start/stop): p50 " << percentile(empty, 50)
              << " ns, p99 " << percentile(empty, 99) << " ns\n\n";

    const char* names[5] = {"limit", "market", "cancel", "reduce", "chPrice"};

    for (int run = 1; run <= runs; ++run)
    {
        OrderBook book;
        long long trades = 0;
        std::vector<long long> all(n);                       // one duration per op
        std::vector<std::vector<long long>> byType(5);       // same durations, split by op type
        for (int t = 0; t < 5; ++t) byType[t].reserve(n);    // reserved before timing

        for (int i = 0; i < n; ++i)
        {
            const Op& op = ops[i];
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            if (op.type == 0)      trades += (long long)book.addLimit(op.id, op.side, op.price, op.qty).size();
            else if (op.type == 1) trades += (long long)book.addMarket(op.id, op.side, op.qty).size();
            else if (op.type == 2) book.cancel(op.id);
            else if (op.type == 3) book.reduce(op.id, op.qty);
            else                   trades += (long long)book.changePrice(op.id, op.price).size();
            std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
            all[i] = nanosBetween(start, end);
        }

        // Split by type AFTER the timed loop.
        long long total = 0;
        for (int i = 0; i < n; ++i)
        {
            byType[ops[i].type].push_back(all[i]);
            total += all[i];
        }

        bool healthy = book.checkInvariants();
        std::cout << "run " << run << ": " << trades << " trades, book " << (healthy ? "OK" : "BROKEN")
                  << ", mean " << (double)total / n << " ns/op (includes timer)\n";
        std::cout << "op\tcount\tp50\tp90\tp99\tp99.9\tp99.99\tmax   (ns)\n";
        printRow("ALL", all);
        for (int t = 0; t < 5; ++t) printRow(names[t], byType[t]);
        std::cout << "\n";
    }
    return 0;
}