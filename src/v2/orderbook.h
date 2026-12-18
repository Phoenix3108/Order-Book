#pragma once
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

class OrderBook {
public:
    static const int MAX_PRICE = 100000;     // highest allowed price in ticks (Rs 1000.00)
    static const int MAX_ID = 10000000;      // order ids must be 0 .. MAX_ID - 1
    OrderBook();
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
    std::vector<Level> m_bidLevels;          // m_bidLevels[price] = the queue at that price
    std::vector<Level> m_askLevels;
    int m_bestBid {0};                       // 0 = no bids
    int m_bestAsk {0};                       // 0 = no asks
    int m_lowPrice {MAX_PRICE + 1};          // lowest price ever rested (for print/checks)
    int m_highPrice {0};                     // highest price ever rested
    std::vector<Order> m_pool;               // every order lives here; a "slot" is an index into it
    std::vector<int> m_free;                 // slots that are free to reuse
    std::vector<int> m_idToSlot;             // m_idToSlot[id] = slot of that order, -1 = not in the book
    int m_highId {-1};
    int m_liveOrders {0};                    // number of resting orders
    std::vector<Trade> m_trades;

    int allocSlot();
    void freeSlot(int slot);
    void pushBack(Level& level, int slot);   // add slot at the tail of the queue
    void unlink(Level& level, int slot);     // take slot out of the queue (any position)
    void match(int id, Side side, int price, int& qty);
    int slotOf(int id) const;                // slot of a resting order, or -1
    void levelEmptied(Side side, int price);  // fix best bid/ask after a level becomes empty
    bool checkSide(Side side, int& count) const;
};