#include "orderbook.h"
#include <iostream>
#include <algorithm>
#include <climits> 

void OrderBook::match(int id, Side side, int price, int& qty)
{
    
    if(side == Side::Buy)
    {
        while(qty>0 && hasAsk() && bestAsk() <= price)
        {
            BookSide::iterator lv=m_asks.begin();
            Order& resting = lv->second.front();
            int fill =std::min(qty,resting.qty);
            m_trades.push_back({id,resting.id,resting.price,fill});
            qty-=fill;
            resting.qty-=fill;
            if(resting.qty==0)
            {
                cancel(resting.id);
            }
        }
    }
    else if(side == Side::Sell)
    {
        while(qty>0 && hasBid() && bestBid() >= price)
        {
            BookSide::reverse_iterator lv=m_bids.rbegin();
            Order& resting = lv->second.front();
            int fill =std::min(qty,resting.qty);
            m_trades.push_back({id,resting.id,resting.price,fill});
            qty-=fill;
            resting.qty-=fill;
            if(resting.qty==0)
            {
                cancel(resting.id);
            }
        }
    }
}
const std::vector<Trade>& OrderBook::addMarket(int id, Side side, int qty)
{
    m_trades.clear();
    if (qty <= 0)                 // nonsense order: reject
        return m_trades;
    if (m_index.find(id) != m_index.end())     // id already resting: reject
        return m_trades;
    int price=(side==Side::Buy)?INT_MAX:INT_MIN;
    match(id,side,price,qty);
    return m_trades;
}
const std::vector<Trade>& OrderBook::addLimit(int id, Side side, int price, int qty)
{
    m_trades.clear();
    if (price <= 0 || qty <= 0)                 // nonsense order: reject
        return m_trades;
    if (m_index.find(id) != m_index.end())     // id already resting: reject
        return m_trades;
    match(id,side,price,qty);
    if(qty>0)
    {
        BookSide& book = (side == Side::Buy) ? m_bids : m_asks;
        Level& level = book[price];                      // creates the level if it doesn't exist
        level.push_back(Order { id, side, price, qty }); // back of the queue = latest arrival

        Level::iterator it = level.end();
        --it;                                            // iterator to the order we just added
        m_index[id] = OrderLocation { side, price, it };
    }

    return m_trades;
}

bool OrderBook::cancel(int id)
{
    std::unordered_map<int, OrderLocation>::iterator found = m_index.find(id);  // find once
    if (found == m_index.end())
        return false;
    OrderLocation loc = found->second;
    m_index.erase(found);

    BookSide& book = (loc.side == Side::Buy) ? m_bids : m_asks;   // the real map, not a copy
    Level& level = book[loc.price];
    level.erase(loc.it);
    if (level.empty())
        book.erase(loc.price);                       // a level exists only while it has orders
    return true;
}

bool OrderBook::reduce(int id, int byQty)
{
    if(byQty <= 0) return false;
    std::unordered_map<int, OrderLocation>::iterator found = m_index.find(id);
    if(found == m_index.end()) return false;
    if(found->second.it->qty <= byQty) 
    {
        cancel(id);
        return true;
    }
    found->second.it->qty -= byQty;
    return true;
}

const std::vector<Trade>& OrderBook::changePrice(int id, int newPrice)
{
    m_trades.clear();
    if (newPrice <= 0) return m_trades;      // bad request: leave the order untouched
    std::unordered_map<int, OrderLocation>::iterator found = m_index.find(id);
    if(found == m_index.end()) return m_trades;
    if(newPrice == found->second.price) return m_trades;
    Side side = found->second.side;
    int qty = found->second.it->qty;
    cancel(id);
    return addLimit(id,side,newPrice,qty);
}

bool OrderBook::hasBid() const { return !m_bids.empty(); }
bool OrderBook::hasAsk() const { return !m_asks.empty(); }

int OrderBook::bestBid() const
{
    // highest bid = the LAST key of m_bids (callers should check hasBid() first)
    if (hasBid())
        return m_bids.rbegin()->first;
    return 0;
}

int OrderBook::bestAsk() const
{
    // lowest ask = the FIRST key of m_asks (callers should check hasAsk() first)
    if (hasAsk())
        return m_asks.begin()->first;
    return 0;
}

int OrderBook::volumeAt(Side side, int price) const
{
    const BookSide& book = (side == Side::Buy) ? m_bids : m_asks;   // a reference, not a copy
    BookSide::const_iterator lv = book.find(price);                 // look it up once
    if (lv == book.end())
        return 0;

    int sum = 0;
    for (const Order& o : lv->second)      // read each order, no copies
        sum += o.qty;
    return sum;
}

void OrderBook::print() const
{
    std::cout << "---- SELL (asks), highest first ----\n";
    for (BookSide::const_reverse_iterator lv = m_asks.rbegin(); lv != m_asks.rend(); ++lv)
    {
        std::cout << lv->first << " :";
        for (const Order& o : lv->second)
            std::cout << " #" << o.id << "(" << o.qty << ")";
        std::cout << "\n";
    }
    std::cout << "---- BUY (bids), highest first ----\n";
    for (BookSide::const_reverse_iterator lv = m_bids.rbegin(); lv != m_bids.rend(); ++lv)
    {
        std::cout << lv->first << " :";
        for (const Order& o : lv->second)
            std::cout << " #" << o.id << "(" << o.qty << ")";
        std::cout << "\n";
    }
}

bool OrderBook::checkSide(const BookSide& book, Side side, int& count) const
{
    for (BookSide::const_iterator lv = book.begin(); lv != book.end(); ++lv)
    {
        if (lv->second.empty())                           // rule 2: no empty levels
            return false;
        for (const Order& o : lv->second)
        {
            if (o.qty <= 0)                               // rule 3: qty > 0
                return false;
            if (o.price != lv->first || o.side != side)   // rule 4: right level, right side
                return false;
            std::unordered_map<int, OrderLocation>::const_iterator f = m_index.find(o.id);
            if (f == m_index.end())                       // rule 6: order is in the index...
                return false;
            if (&(*f->second.it) != &o)                   // ...and the index points at THIS order
                return false;
            if (f->second.side != side || f->second.price != lv->first)
                return false;
            ++count;
        }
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
    if (count != (int)m_index.size())                     // rule 5: no extra index entries
        return false;
    return true;
}