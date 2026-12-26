#include <iostream>
#include <deque>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <vector>
#include <random>
#include <cstdlib>
#include "../v2/orderbook.h"


template <typename T>
class Queue
{
    public:
        void push(T x)
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);   // take the key
                m_items.push_back(x);
            }                                                // key given back here
            m_cv.notify_one();                               // wake the consumer if it is sleeping
        }

        T pop()
        {
            std::unique_lock<std::mutex> lock(m_mutex);      // take the key (unique_lock: wait() can unlock/relock it)
            while (m_items.empty())
                m_cv.wait(lock);                             // give the key back and sleep; relock when woken
            T x = m_items.front();                         // here: locked and not empty
            m_items.pop_front();
            return x;
        }   
    
    private:
        std::deque<T> m_items;
        std::mutex m_mutex;
        std::condition_variable m_cv;
};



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

struct Result
{
    int opIndex {};                 // -1 = STOP
    int type {};                    // which kind of op it was (to know whether to print C1/R1 or trades)
    std::vector<Trade> trades;   // a COPY of this op's trades (0, 1 or many)
    bool found {};                  // cancel/reduce: did it find the order?
    bool hasBid {}; int bestBid {}; int bidVol {};
    bool hasAsk {}; int bestAsk {}; int askVol {};
};

void generator(const std::vector<Op>& ops, Queue<Op>& belt1)
{
    for(const Op& operation : ops)
    {
        belt1.push(operation);
    }
    Op STOP;
    STOP.type = -1;
    belt1.push(STOP);
}

void engine(Queue<Op>& belt1, Queue<Result>& belt2)
{   
    OrderBook book;
    int counter = 0;
    while(true)
    {
        Op op = belt1.pop();
        Result r;
        if (op.type == -1)
        {
            r.opIndex = -1;
            belt2.push(r);
            break;
        }
        r.opIndex = counter;
        counter++;
        r.type = op.type;
        if (r.type == 0)
            r.trades = book.addLimit(op.id, op.side, op.price, op.qty);
        else if (r.type == 1)
            r.trades = book.addMarket(op.id, op.side, op.qty);
        else if (r.type == 2)
            r.found = book.cancel(op.id);
        else if (r.type == 3)
            r.found = book.reduce(op.id, op.qty);
        else if(r.type == 4)
            r.trades = book.changePrice(op.id, op.price);
        r.hasBid = book.hasBid();
        if (r.hasBid)
        {
            r.bestBid = book.bestBid();
            r.bidVol = book.volumeAt(Side::Buy, r.bestBid);
        }
        r.hasAsk = book.hasAsk();
        if(r.hasAsk)
        {
            r.bestAsk = book.bestAsk();
            r.askVol = book.volumeAt(Side::Sell, r.bestAsk);
        }
        belt2.push(r);
    }
    return;
}

void printTrades(const std::vector<Trade>& trades)
{
    for (int k = 0; k < (int)trades.size(); ++k)
        std::cout << " T" << trades[k].incomingId << "/" << trades[k].restingId
                  << "@" << trades[k].price << "x" << trades[k].qty;
}

void logger(Queue<Result>& belt2)
{
    while(true)
    {
        Result r = belt2.pop();
        if(r.opIndex == -1)
        {
            break;
        }
        std::cout << r.opIndex << ":";
        if (r.type == 0 || r.type == 1 || r.type == 4)
            printTrades(r.trades);
        else if (r.type == 2)
            std::cout << (r.found ? " C1" : " C0");          // did the cancel find the order?
        else if (r.type == 3)
            std::cout << (r.found ? " R1" : " R0");
        // state after the operation: best bid/ask and how much is at each
        std::cout << " |";
        if (r.hasBid) std::cout << " B" << r.bestBid << "x" << r.bidVol;
        else               std::cout << " B-";
        if (r.hasAsk) std::cout << " A" << r.bestAsk << "x" << r.askVol;
        else               std::cout << " A-";
        std::cout << "\n";
    }
    return;
}

int main()
{
    std::vector<Op> ops = makeOps(1000000, 42);
    Queue<Op> belt1;
    Queue<Result> belt2;
    std::thread gen(generator, std::cref(ops), std::ref(belt1));
    std::thread eng(engine, std::ref(belt1), std::ref(belt2));
    std::thread log(logger, std::ref(belt2));
    gen.join();
    eng.join();
    log.join();
    return 0;
}