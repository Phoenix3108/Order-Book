#include "orderbook.h"
#include <iostream>
#include <algorithm>
#include <climits>

OrderBook::OrderBook()
    : m_bidLevels(MAX_PRICE + 1), m_askLevels(MAX_PRICE + 1)
{
}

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
            Level& lv = m_askLevels[m_bestAsk];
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
            Level& lv = m_bidLevels[m_bestBid];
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
    if (price <= 0 || price > MAX_PRICE || qty <= 0)
        return m_trades;
    if (m_index.find(id) != m_index.end())
        return m_trades;
    match(id, side, price, qty);
    if (qty > 0)
    {
        int slot = allocSlot();
        m_pool[slot] = Order { id, side, price, qty, -1, -1 };
        if (side == Side::Buy)
        {
            pushBack(m_bidLevels[price], slot);
            if(m_bestBid < price)
                m_bestBid = price;
        }
        else
        {
            pushBack(m_askLevels[price], slot);
            if(m_bestAsk == 0 || m_bestAsk > price)
                m_bestAsk = price;
        }
        if (price < m_lowPrice) m_lowPrice = price;
        if (price > m_highPrice) m_highPrice = price;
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
    Level& level = (o.side == Side::Buy) ? m_bidLevels[o.price] : m_askLevels[o.price];
    unlink(level, slot);
    if (level.head == -1)
        levelEmptied(o.side, o.price);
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
    if (newPrice <= 0 || newPrice > MAX_PRICE) return m_trades;
    std::unordered_map<int, int>::iterator found = m_index.find(id);
    if (found == m_index.end()) return m_trades;
    Order& o = m_pool[found->second];
    if (newPrice == o.price) return m_trades;
    Side side = o.side;
    int qty = o.qty;
    cancel(id);
    return addLimit(id, side, newPrice, qty);
}

void OrderBook::levelEmptied(Side side, int price)
{
    int best = (side == Side::Buy)? m_bestBid : m_bestAsk;
    if(price != best)return;
    if(side == Side::Buy)
    {
        for(int i = best-1; i >= 1; --i)
        {
            if(m_bidLevels[i].head != -1)
            {
                m_bestBid = i;
                return;
            }
        }
        m_bestBid = 0;
        return;
    }
    else
    {
        for(int i = best+1; i <= MAX_PRICE; ++i)
        {
            if(m_askLevels[i].head != -1)
            {
                m_bestAsk = i;
                return;
            }
        }
        m_bestAsk = 0;
        return;
    }
}

bool OrderBook::hasBid() const { return m_bestBid != 0; }
bool OrderBook::hasAsk() const { return m_bestAsk != 0; }
int OrderBook::bestBid() const { return m_bestBid; }
int OrderBook::bestAsk() const { return m_bestAsk; }

int OrderBook::volumeAt(Side side, int price) const
{
    if (price <= 0 || price > MAX_PRICE)
        return 0;
    const Level& level = (side == Side::Buy) ? m_bidLevels[price] : m_askLevels[price];
    int sum = 0;
    for (int s = level.head; s != -1; s = m_pool[s].next)   // walk the queue by slot
        sum += m_pool[s].qty;
    return sum;
}

void OrderBook::print() const
{
    std::cout << "---- SELL (asks), highest first ----\n";
    for (int p = m_highPrice; p >= m_lowPrice; --p)
    {
        if (m_askLevels[p].head == -1)
            continue;
        std::cout << p << " :";
        for (int s = m_askLevels[p].head; s != -1; s = m_pool[s].next)
            std::cout << " #" << m_pool[s].id << "(" << m_pool[s].qty << ")";
        std::cout << "\n";
    }
    std::cout << "---- BUY (bids), highest first ----\n";
    for (int p = m_highPrice; p >= m_lowPrice; --p)
    {
        if (m_bidLevels[p].head == -1)
            continue;
        std::cout << p << " :";
        for (int s = m_bidLevels[p].head; s != -1; s = m_pool[s].next)
            std::cout << " #" << m_pool[s].id << "(" << m_pool[s].qty << ")";
        std::cout << "\n";
    }
}

bool OrderBook::checkSide(Side side, int& count) const
{
    const std::vector<Level>& levels = (side == Side::Buy) ? m_bidLevels : m_askLevels;
    int best = 0;                                            // best price found by walking
    for (int p = m_lowPrice; p <= m_highPrice; ++p)
    {
        const Level& level = levels[p];
        if (level.head == -1)
        {
            if (level.tail != -1)                            // empty level must be fully empty
                return false;
            continue;
        }
        if (side == Side::Buy || best == 0)
            best = p;                                        // bids: highest p; asks: lowest p
        if (m_pool[level.head].prev != -1 || m_pool[level.tail].next != -1)
            return false;
        int prev = -1;
        for (int s = level.head; s != -1; s = m_pool[s].next)
        {
            const Order& o = m_pool[s];
            if (o.prev != prev)
                return false;
            if (o.qty <= 0)                                  // rule 3
                return false;
            if (o.price != p || o.side != side)              // rule 4
                return false;
            std::unordered_map<int, int>::const_iterator f = m_index.find(o.id);
            if (f == m_index.end() || f->second != s)        // rule 6
                return false;
            ++count;
            prev = s;
        }
        if (prev != level.tail)
            return false;
    }
    int stored = (side == Side::Buy) ? m_bestBid : m_bestAsk;
    if (stored != best)                                      // best bid/ask must match the levels
        return false;
    return true;
}

bool OrderBook::checkInvariants() const
{
    if (hasBid() && hasAsk() && bestBid() >= bestAsk())   // rule 1: never crossed
        return false;
    int count = 0;
    if (!checkSide(Side::Buy, count))
        return false;
    if (!checkSide(Side::Sell, count))
        return false;
    if (count != (int)m_index.size())                     // rule 5
        return false;
    if (count + (int)m_free.size() != (int)m_pool.size()) // every slot is either in use or free
        return false;
    return true;
}