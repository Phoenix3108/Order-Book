#ifdef USE_V2
#include "v2/orderbook.h"
#else
#include "orderbook.h"
#endif
#include <iostream>
#include <random>
#include <vector>
#include <cstdlib>

// Differential test: v1 and v2 run the SAME operations and print one line per operation
// (what the book returned + the best prices and their volumes afterwards).
// Build this file twice (tradelog for v1, tradelog_v2 for v2) and compare the two outputs:
// they must be identical, character for character. v1 is the trusted answer key.

// Same operations as bench.cpp / latency.cpp (same seed -> same ops).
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

void printTrades(const std::vector<Trade>& trades)
{
    for (int k = 0; k < (int)trades.size(); ++k)
        std::cout << " T" << trades[k].incomingId << "/" << trades[k].restingId
                  << "@" << trades[k].price << "x" << trades[k].qty;
}

int main(int argc, char* argv[])
{
    int n = 1000000;
    unsigned int seed = 42;
    if (argc > 1) n = std::atoi(argv[1]);
    if (argc > 2) seed = (unsigned int)std::atoi(argv[2]);

    std::vector<Op> ops = makeOps(n, seed);
    OrderBook book;

    for (int i = 0; i < n; ++i)
    {
        const Op& op = ops[i];
        std::cout << i << ":";
        if (op.type == 0)
            printTrades(book.addLimit(op.id, op.side, op.price, op.qty));
        else if (op.type == 1)
            printTrades(book.addMarket(op.id, op.side, op.qty));
        else if (op.type == 2)
            std::cout << (book.cancel(op.id) ? " C1" : " C0");          // did the cancel find the order?
        else if (op.type == 3)
            std::cout << (book.reduce(op.id, op.qty) ? " R1" : " R0");
        else
            printTrades(book.changePrice(op.id, op.price));

        // state after the operation: best bid/ask and how much is at each
        std::cout << " |";
        if (book.hasBid()) std::cout << " B" << book.bestBid() << "x" << book.volumeAt(Side::Buy, book.bestBid());
        else               std::cout << " B-";
        if (book.hasAsk()) std::cout << " A" << book.bestAsk() << "x" << book.volumeAt(Side::Sell, book.bestAsk());
        else               std::cout << " A-";
        std::cout << "\n";
    }

    if (!book.checkInvariants())
        std::cout << "BOOK BROKEN at the end\n";
    return 0;
}