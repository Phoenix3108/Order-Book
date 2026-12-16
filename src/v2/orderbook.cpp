#include "orderbook.h"
#include <iostream>
#include <algorithm>
#include <climits>

int OrderBook::allocSlot()
{
    if (!m_free.empty())
    {
        int slot = m_free.back();          // reuse a freed slot
        m_free.pop_back();
        return slot;
    }
    m_pool.push_back(Order {});            // no free slot: grow the pool by one
    return (int)m_pool.size() - 1;
}

void OrderBook::freeSlot(int slot)
{
    m_free.push_back(slot);
}

void OrderBook::pushBack(Level& level, int slot)
{
    if(level.head == -1)
    {
        level.head = slot;
        level.tail=slot;
        return;
    }
    m_pool[slot].prev = level.tail;
    m_pool[level.tail].next = slot;
    level.tail = slot;
    return;
}

void OrderBook::unlink(Level& level, int slot)
{
    if(level.head == level.tail)
    {
        level.head = -1;
        level.tail = -1;
        m_pool[slot].prev = -1;
        m_pool[slot].next = -1;
    }
    else if(level.head == slot)
    {
        level.head = m_pool[slot].next;
        m_pool[level.head].prev = -1;
    }
    else if(level.tail == slot)
    {
        level.tail = m_pool[slot].prev;
        m_pool[level.tail].next = -1;
    }
    else
    {
        m_pool[m_pool[slot].prev].next = m_pool[slot].next;
        m_pool[m_pool[slot].next].prev = m_pool[slot].prev;
    }
    m_pool[slot].prev = -1;
    m_pool[slot].next = -1;
    return;
}

void OrderBook::match(int id, Side side, int price, int& qty)
{
    if (side == Side::Buy)
    {
        while (qty > 0 && hasAsk() && bestAsk() <= price)
        {
            Level& lv = m_asks.begin()->second;
            Order& resting = m_pool[lv.head];
            int fill = std::min(qty, resting.qty);
            m_trades.push_back({id, resting.id, resting.price, fill});
            qty -= fill;
            resting.qty -= fill;
            if (resting.qty == 0)
                cancel(resting.id);
        }
    }
    else
    {
        while (qty > 0 && hasBid() && bestBid() >= price)
        {
            Level& lv = m_bids.rbegin()->second;
            Order& resting = m_pool[lv.head];
            int fill = std::min(qty, resting.qty);
            m_trades.push_back({id, resting.id, resting.price, fill});
            qty -= fill;
            resting.qty -= fill;
            if (resting.qty == 0)
                cancel(resting.id);
        }
    }
}

const std::vector<Trade>& OrderBook::addMarket(int id, Side side, int qty)
{
    m_trades.clear();
    if (qty <= 0)
        return m_trades;
    if (m_index.find(id) != m_index.end())
        return m_trades;
    int price = (side == Side::Buy) ? INT_MAX : INT_MIN;
    match(id, side, price, qty);
    return m_trades;
}

const std::vector<Trade>& OrderBook::addLimit(int id, Side side, int price, int qty)
{
    m_trades.clear();
    if (price <= 0 || qty <= 0)
        return m_trades;
    if (m_index.find(id) != m_index.end())
        return m_trades;
    match(id, side, price, qty);
    if (qty > 0)
    {
        int slot = allocSlot();
        m_pool[slot] = Order { id, side, price, qty, -1, -1 };
        BookSide& book = (side == Side::Buy) ? m_bids : m_asks;
        pushBack(book[price], slot);       // book[price] creates the level if needed
        m_index[id] = slot;
    }
    return m_trades;
}

bool OrderBook::cancel(int id)
{
    std::unordered_map<int, int>::iterator found = m_index.find(id);
    if (found == m_index.end())
        return false;
    int slot = found->second;
    m_index.erase(found);

    Order& o = m_pool[slot];
    BookSide& book = (o.side == Side::Buy) ? m_bids : m_asks;
    BookSide::iterator lv = book.find(o.price);
    unlink(lv->second, slot);
    if (lv->second.head == -1)
        book.erase(lv);                    // a level exists only while it has orders
    freeSlot(slot);
    return true;
}

bool OrderBook::reduce(int id, int byQty)
{
    if (byQty <= 0) return false;
    std::unordered_map<int, int>::iterator found = m_index.find(id);
    if (found == m_index.end()) return false;
    Order& o = m_pool[found->second];
    if (o.qty <= byQty)
        return cancel(id);
    o.qty -= byQty;                        // same slot, same place in the queue
    return true;
}

const std::vector<Trade>& OrderBook::changePrice(int id, int newPrice)
{
    m_trades.clear();
    if (newPrice <= 0) return m_trades;
    std::unordered_map<int, int>::iterator found = m_index.find(id);
    if (found == m_index.end()) return m_trades;
    Order& o = m_pool[found->second];
    if (newPrice == o.price) return m_trades;
    Side side = o.side;
    int qty = o.qty;
    cancel(id);
    return addLimit(id, side, newPrice, qty);
}

bool OrderBook::hasBid() const { return !m_bids.empty(); }
bool OrderBook::hasAsk() const { return !m_asks.empty(); }

int OrderBook::bestBid() const
{
    if (hasBid())
        return m_bids.rbegin()->first;
    return 0;
}

int OrderBook::bestAsk() const
{
    if (hasAsk())
        return m_asks.begin()->first;
    return 0;
}

int OrderBook::volumeAt(Side side, int price) const
{
    const BookSide& book = (side == Side::Buy) ? m_bids : m_asks;
    BookSide::const_iterator lv = book.find(price);
    if (lv == book.end())
        return 0;
    int sum = 0;
    for (int s = lv->second.head; s != -1; s = m_pool[s].next)   // walk the queue by slot
        sum += m_pool[s].qty;
    return sum;
}

void OrderBook::print() const
{
    std::cout << "---- SELL (asks), highest first ----\n";
    for (BookSide::const_reverse_iterator lv = m_asks.rbegin(); lv != m_asks.rend(); ++lv)
    {
        std::cout << lv->first << " :";
        for (int s = lv->second.head; s != -1; s = m_pool[s].next)
            std::cout << " #" << m_pool[s].id << "(" << m_pool[s].qty << ")";
        std::cout << "\n";
    }
    std::cout << "---- BUY (bids), highest first ----\n";
    for (BookSide::const_reverse_iterator lv = m_bids.rbegin(); lv != m_bids.rend(); ++lv)
    {
        std::cout << lv->first << " :";
        for (int s = lv->second.head; s != -1; s = m_pool[s].next)
            std::cout << " #" << m_pool[s].id << "(" << m_pool[s].qty << ")";
        std::cout << "\n";
    }
}

bool OrderBook::checkSide(const BookSide& book, Side side, int& count) const
{
    for (BookSide::const_iterator lv = book.begin(); lv != book.end(); ++lv)
    {
        const Level& level = lv->second;
        if (level.head == -1 || level.tail == -1)           // rule 2: no empty levels
            return false;
        if (m_pool[level.head].prev != -1 || m_pool[level.tail].next != -1)
            return false;                                    // links: ends really are the ends
        int prev = -1;
        for (int s = level.head; s != -1; s = m_pool[s].next)
        {
            const Order& o = m_pool[s];
            if (o.prev != prev)                              // links: backward link matches
                return false;
            if (o.qty <= 0)                                  // rule 3
                return false;
            if (o.price != lv->first || o.side != side)      // rule 4
                return false;
            std::unordered_map<int, int>::const_iterator f = m_index.find(o.id);
            if (f == m_index.end() || f->second != s)        // rule 6: index points at THIS slot
                return false;
            ++count;
            prev = s;
        }
        if (prev != level.tail)                              // links: walking ends at the tail
            return false;
    }
    return true;
}

bool OrderBook::checkInvariants() const
{
    if (hasBid() && hasAsk() && bestBid() >= bestAsk())   // rule 1: never crossed
        return false;
    int count = 0;
    if (!checkSide(m_bids, Side::Buy, count))
        return false;
    if (!checkSide(m_asks, Side::Sell, count))
        return false;
    if (count != (int)m_index.size())                     // rule 5
        return false;
    if (count + (int)m_free.size() != (int)m_pool.size()) // every slot is either in use or free
        return false;
    return true;
}