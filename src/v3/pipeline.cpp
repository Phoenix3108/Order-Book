#include <iostream>
#include <deque>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <vector>
#include <random>
#include <cstdlib>
#include <string>
#include <chrono>
#include <algorithm>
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
            {   
                m_waits++;
                m_cv.wait(lock);                             // give the key back and sleep; relock when woken
            }
            T x = m_items.front();                         // here: locked and not empty
            m_items.pop_front();
            return x;
        }   

        long long waits()
        {
            return m_waits;
        }
    
    private:
        std::deque<T> m_items;
        std::mutex m_mutex;
        std::condition_variable m_cv;
        long long m_waits = 0;
};



struct Op
{
    int type {};      // 0 limit, 1 market, 2 cancel, 3 reduce, 4 changePrice
    int id {};
    Side side {};
    int price {};
    int qty {};
    long long sentNs{};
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
    long long sentNs{};
};

long long nowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void generator(const std::vector<Op>& ops, Queue<Op>& belt1, long long gapNs)
{
    long long start = nowNs();
    long long i = 0;
    for(Op operation : ops)
    {
        if (gapNs == 0)
            operation.sentNs = nowNs();
        else
        {
            long long due = start + i*gapNs;
            while (nowNs() < due) {}
            operation.sentNs = due;
        }
        belt1.push(operation);
        i++;
    }
    Op STOP;
    STOP.type = -1;
    belt1.push(STOP);
}

void engine(Queue<Op>& belt1, Queue<Result>& belt2, bool sendResults, long long& engineTrades)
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
        r.sentNs = op.sentNs;
        if(sendResults)
            belt2.push(r);
        engineTrades += r.trades.size();

    }
    return;
}

void printTrades(const std::vector<Trade>& trades)
{
    for (int k = 0; k < (int)trades.size(); ++k)
        std::cout << " T" << trades[k].incomingId << "/" << trades[k].restingId
                  << "@" << trades[k].price << "x" << trades[k].qty;
}

void logger(Queue<Result>& belt2, long long& totalTrades, bool flag, std::vector<long long>& lat)
{
    while(true)
    {
        Result r = belt2.pop();
        if (r.opIndex == -1)
        {
            break;
        }
        lat.push_back(nowNs() - r.sentNs);
        if (!flag)
        {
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
        totalTrades += r.trades.size();
    }
    return;
}

long long percentile(const std::vector<long long>& sorted, double p)
{
    if (sorted.empty()) return 0;
    std::size_t index = (std::size_t)(p / 100.0 * (sorted.size() - 1));
    return sorted[index];
}

int main(int argc, char* argv[])
{
    bool flag = false;
    bool sendResults = true;
    bool genCalled = false;
    std::vector<long long> lat;
    lat.reserve(1000000);
    std::vector<Op> ops = makeOps(1000000, 42);
    Queue<Op> belt1;
    Queue<Result> belt2;
    long long totalTrades = 0;
    long long engineTrades = 0;
    long long gapNs = 0;
    if (argc >= 2 && (std::string)argv[1] == "bench") 
        flag = true;
    if(argc >=2 && (std::string)argv[1] == "prefill")
    {
        generator(ops, belt1, 0);
        genCalled = true;
        flag = true;
    }
    if(argc >= 2 && (std::string)argv[1] == "nolog")
    {
        flag = true;
        genCalled = true;
        sendResults = false;
        generator(ops, belt1, 0);
    }
    if(argc >= 2 && (std::string)argv[1] == "latency")
        flag = true;
    if(argc >= 3 && (std::string)argv[1] == "paced")
    {
        flag = true;
        gapNs = std::atoi(argv[2]);
    }
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    std::thread gen;
    std::thread eng;
    if (!genCalled) 
        gen = std::thread(generator, std::cref(ops), std::ref(belt1), gapNs);
    eng = std::thread(engine, std::ref(belt1), std::ref(belt2), sendResults, std::ref(engineTrades));
    std::thread log(logger, std::ref(belt2), std::ref(totalTrades), flag, std::ref(lat));
    if (!genCalled)
        gen.join();
    eng.join();
    log.join();
    std::chrono::steady_clock::time_point t1 = std::chrono::steady_clock::now();
    if (flag)
    {
        std::cout << "Belt1.waits(): " << belt1.waits() << "\n";
        std::cout << "Belt2.waits(): " << belt2.waits() << "\n";
        std::cout << "Total trades : " << totalTrades << "\n";
        std::cout << "Total trades in Engine: " << engineTrades << "\n";
        std::cout << "Time taken = " << std::chrono::duration_cast<std::chrono::nanoseconds>(t1-t0).count() / 1000000.0 << " ns/op\n"; 
    }
    if((argc >=2 && (std::string)argv[1] == "latency") || (argc >= 3 && (std::string)argv[1] == "paced"))
    {
        std::sort(lat.begin(), lat.end());
        std::cout << "p50: " << percentile(lat, 50)/1000.0 << "us\n";
        std::cout << "p90: " << percentile(lat, 90)/1000.0 << "us\n";
        std::cout << "p99: " << percentile(lat, 99)/1000.0 << "us\n";
        std::cout << "p99.9: " << percentile(lat, 99.9)/1000.0 << "us\n";
        std::cout << "p99.99: " << percentile(lat, 99.99)/1000.0 << "us\n";
        std::cout << "max: " << (lat.empty() ? 0 : lat.back())/1000.0 << "us\n";
    }
    return 0;
}