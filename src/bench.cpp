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

// One pre-generated operation. Generating these is NOT timed.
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

int main(int argc, char* argv[])
{
    int n = 1000000;
    unsigned int seed = 42;
    if (argc > 1) n = std::atoi(argv[1]);
    if (argc > 2) seed = (unsigned int)std::atoi(argv[2]);

    std::vector<Op> ops = makeOps(n, seed);       // all random numbers made here, before timing

    for (int run = 1; run <= 5; ++run)
    {
        OrderBook book;
        long long trades = 0;

        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        for (const Op& op : ops)
        {
            if (op.type == 0)      trades += (long long)book.addLimit(op.id, op.side, op.price, op.qty).size();
            else if (op.type == 1) trades += (long long)book.addMarket(op.id, op.side, op.qty).size();
            else if (op.type == 2) book.cancel(op.id);
            else if (op.type == 3) book.reduce(op.id, op.qty);
            else                   trades += (long long)book.changePrice(op.id, op.price).size();
        }
        std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();

        double seconds = std::chrono::duration<double>(end - start).count();
        double opsPerSec = n / seconds;
        double nsPerOp = seconds * 1e9 / n;
        bool healthy = book.checkInvariants();     // checked once, after the timed part
        std::cout << "run " << run << ": " << n << " ops in " << seconds << " s = "
                  << (long long)opsPerSec << " ops/s (" << nsPerOp << " ns/op), "
                  << trades << " trades, book " << (healthy ? "OK" : "BROKEN") << "\n";
    }
    return 0;
}