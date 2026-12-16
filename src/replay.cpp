#ifdef USE_V2
#include "v2/orderbook.h"
#else
#include "orderbook.h"
#endif
#include <iostream>
#include <random>
#include <cstdlib>

int main(int argc, char* argv[])
{
    int n = 100000;                 // number of steps
    unsigned int seed = 42;
    if (argc > 1) n = std::atoi(argv[1]);
    if (argc > 2) seed = (unsigned int)std::atoi(argv[2]);

    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> pickOp(0, 99);
    std::uniform_int_distribution<int> pickPrice(4950, 5050);
    std::uniform_int_distribution<int> pickQty(1, 100);
    std::uniform_int_distribution<int> pickSide(0, 1);

    OrderBook book;
    int nextId = 1;
    long long trades = 0;
    for (int step = 1; step <= n; ++step)
    {
        int op = pickOp(rng);
        Side side = (pickSide(rng) == 0) ? Side::Buy : Side::Sell;
        std::vector<Trade> t;
        if (op < 50)
        {
            t = book.addLimit(nextId, side, pickPrice(rng), pickQty(rng));
            ++nextId;
        }
        else if (op < 55)
        {
            t = book.addMarket(nextId, side, pickQty(rng));
            ++nextId;
        }
        else
        {
            std::uniform_int_distribution<int> pickOld(1, nextId);
            int id = pickOld(rng);
            if (op < 80)
                book.cancel(id);
            else if (op < 90)
                book.reduce(id, pickQty(rng));
            else
                t = book.changePrice(id, pickPrice(rng));
        }
        trades += (long long)t.size();
        if (!book.checkInvariants())
        {
            std::cout << "BROKEN after step " << step << " (op " << op << ")\n";
            return 1;
        }
    }
    std::cout << "OK: " << n << " steps, seed " << seed << ", " << trades << " trades\n";
    return 0;
}
