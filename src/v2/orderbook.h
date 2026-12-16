#pragma once
#include <map>
#include <unordered_map>
#include <vector>

struct Trade{
    int incomingId {};
    int restingId {};
    int price {};
    int qty {};
};

enum class Side { Buy, Sell };          // a type with exactly two values

struct Order {
    int id {};
    Side side {};
    int price {};    // ticks: 5025 = Rs 50.25
    int qty {};
    int prev {-1};   // slot of the order in front of this one (-1 = none, this is the head)
    int next {-1};   // slot of the order behind this one     (-1 = none, this is the tail)
};

struct Level {       // one price level's queue: just the two ends
    int head {-1};   // slot of the first order (matched first)
    int tail {-1};   // slot of the last order (newest)
};

using BookSide = std::map<int, Level>;   // price -> queue, sorted by price

class OrderBook {
public:
    bool cancel(int id);                                    // false if id not found
    bool hasBid() const;
    bool hasAsk() const;
    int bestBid() const;                                    // only call if hasBid()
    int bestAsk() const;                                    // only call if hasAsk()
    int volumeAt(Side side, int price) const;              // total qty at one level
    void print() const;
    const std::vector<Trade>& addLimit(int id, Side side, int price, int qty);
    const std::vector<Trade>& addMarket(int id, Side side, int qty);
    bool reduce(int id, int byQty);
    const std::vector<Trade>& changePrice(int id, int newPrice);
    bool checkInvariants() const;            // true if the book is healthy

private:
    BookSide m_bids;
    BookSide m_asks;
    std::vector<Order> m_pool;               // every order lives here; a "slot" is an index into it
    std::vector<int> m_free;                 // slots that are free to reuse
    std::unordered_map<int, int> m_index;    // order id -> slot
    std::vector<Trade> m_trades;

    int allocSlot();
    void freeSlot(int slot);
    void pushBack(Level& level, int slot);   // add slot at the tail of the queue
    void unlink(Level& level, int slot);     // take slot out of the queue (any position)
    void match(int id, Side side, int price, int& qty);
    bool checkSide(const BookSide& book, Side side, int& count) const;
};