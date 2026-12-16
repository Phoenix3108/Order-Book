#pragma once
#include <list>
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
};

using Level = std::list<Order>;          // one price level's queue
using BookSide = std::map<int, Level>;   // price -> queue, sorted by price

struct OrderLocation {                   // what the id map remembers
    Side side {};
    int price {};
    Level::iterator it;
};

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
    std::unordered_map<int, OrderLocation> m_index;
    std::vector<Trade> m_trades;
    void match(int id, Side side, int price, int& qty);
    bool checkSide(const BookSide& book, Side side, int& count) const;
};