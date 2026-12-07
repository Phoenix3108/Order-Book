#pragma once
#include <list>
#include <map>
#include <unordered_map>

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
    void addLimit(int id, Side side, int price, int qty);  // today: no matching yet
    bool cancel(int id);                                    // false if id not found
    bool hasBid() const;
    bool hasAsk() const;
    int bestBid() const;                                    // only call if hasBid()
    int bestAsk() const;                                    // only call if hasAsk()
    int volumeAt(Side side, int price) const;              // total qty at one level
    void print() const;

private:
    BookSide m_bids;
    BookSide m_asks;
    std::unordered_map<int, OrderLocation> m_index;
};