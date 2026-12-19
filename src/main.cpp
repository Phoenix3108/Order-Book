#ifdef USE_V2
#include "v2/orderbook.h"
#else
#include "orderbook.h"
#endif
#include <iostream>

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << "\n";
}

int main()
{
    OrderBook book;
    book.addLimit(7, Side::Sell, 5050, 200);
    book.addLimit(3, Side::Sell, 5025, 50);
    book.addLimit(9, Side::Sell, 5025, 30);
    book.addLimit(1, Side::Buy, 5000, 100);
    book.addLimit(4, Side::Buy, 5000, 50);
    book.addLimit(2, Side::Buy, 4975, 300);
    book.print();

    check(book.bestBid() == 5000, "best bid is 50.00");
    check(book.bestAsk() == 5025, "best ask is 50.25");
    check(book.volumeAt(Side::Sell, 5025) == 80, "80 for sale at 50.25");

    check(book.cancel(4), "cancel #4");
    check(book.volumeAt(Side::Buy, 5000) == 100, "100 left at 50.00");
    check(book.cancel(1), "cancel #1");
    check(book.bestBid() == 4975, "50.00 level gone, best bid now 49.75");
    check(!book.cancel(1), "cancelling #1 twice fails");
    book.print();

        // ---- matching tests (fresh book = README starting book) ----
    OrderBook m;
    m.addLimit(7, Side::Sell, 5050, 200);
    m.addLimit(3, Side::Sell, 5025, 50);
    m.addLimit(9, Side::Sell, 5025, 30);
    m.addLimit(1, Side::Buy, 5000, 100);
    m.addLimit(4, Side::Buy, 5000, 50);
    m.addLimit(2, Side::Buy, 4975, 300);

    // README example: #10 BUY 60 @ 50.25
    std::vector<Trade> t = m.addLimit(10, Side::Buy, 5025, 60);
    check(t.size() == 2, "#10 makes 2 trades");
    check(t[0].restingId == 3 && t[0].qty == 50 && t[0].price == 5025, "50 @ 50.25 with #3");
    check(t[1].restingId == 9 && t[1].qty == 10, "10 @ 50.25 with #9");
    check(m.volumeAt(Side::Sell, 5025) == 20, "#9 keeps 20");
    check(!m.cancel(3), "#3 fully filled, gone");
    check(!m.cancel(10), "#10 fully filled, never rested");

    // #11 SELL 120 @ 50.00
    std::vector<Trade> s = m.addLimit(11, Side::Sell, 5000, 120);
    check(s.size() == 2, "#11 makes 2 trades");
    check(s[0].restingId == 1 && s[0].qty == 100, "100 with #1");
    check(s[1].restingId == 4 && s[1].qty == 20, "20 with #4");
    check(m.volumeAt(Side::Buy, 5000) == 30, "#4 keeps 30");
    check(m.volumeAt(Side::Buy, 4975) == 300, "49.75 untouched");
    check(!m.cancel(11), "#11 never rested");

    // a buy that doesn't cross just rests
    std::vector<Trade> r = m.addLimit(12, Side::Buy, 4990, 70);
    check(r.empty(), "#12 doesn't cross, no trades");
    check(m.volumeAt(Side::Buy, 4990) == 70, "#12 rests at 49.90");
    m.print();

    // ---- market order tests (fresh book = README starting book) ----
    OrderBook mk;
    mk.addLimit(7, Side::Sell, 5050, 200);
    mk.addLimit(3, Side::Sell, 5025, 50);
    mk.addLimit(9, Side::Sell, 5025, 30);
    mk.addLimit(1, Side::Buy, 5000, 100);
    mk.addLimit(4, Side::Buy, 5000, 50);
    mk.addLimit(2, Side::Buy, 4975, 300);

    // #20 MARKET BUY 300: takes all 280 shares of asks, last 20 dropped
    std::vector<Trade> mb = mk.addMarket(20, Side::Buy, 300);
    check(mb.size() == 3, "#20 makes 3 trades");
    check(mb[0].restingId == 3 && mb[0].qty == 50 && mb[0].price == 5025, "50 @ 50.25 with #3");
    check(mb[1].restingId == 9 && mb[1].qty == 30 && mb[1].price == 5025, "30 @ 50.25 with #9");
    check(mb[2].restingId == 7 && mb[2].qty == 200 && mb[2].price == 5050, "200 @ 50.50 with #7");
    int filled = 0;
    for (const Trade& tr : mb)
        filled += tr.qty;
    check(filled == 280, "#20 filled 280 of 300");
    check(!mk.hasAsk(), "asks are now empty");
    check(!mk.cancel(20), "#20 never rested (leftover 20 dropped)");
    check(mk.bestBid() == 5000 && mk.volumeAt(Side::Buy, 5000) == 150, "bids untouched");

    // #21 MARKET BUY 10 into an empty ask side: nothing happens
    std::vector<Trade> mb2 = mk.addMarket(21, Side::Buy, 10);
    check(mb2.empty(), "#21 no asks, no trades");
    check(!mk.cancel(21), "#21 never rested");

    // #22 MARKET SELL 120: highest bid first
    std::vector<Trade> ms = mk.addMarket(22, Side::Sell, 120);
    check(ms.size() == 2, "#22 makes 2 trades");
    check(ms[0].restingId == 1 && ms[0].qty == 100 && ms[0].price == 5000, "100 @ 50.00 with #1");
    check(ms[1].restingId == 4 && ms[1].qty == 20 && ms[1].price == 5000, "20 @ 50.00 with #4");
    check(mk.volumeAt(Side::Buy, 5000) == 30, "#4 keeps 30");
    check(mk.volumeAt(Side::Buy, 4975) == 300, "49.75 untouched");
    mk.print();

        // ---- reduce tests (fresh book = README starting book) ----
    OrderBook rd;
    rd.addLimit(7, Side::Sell, 5050, 200);
    rd.addLimit(3, Side::Sell, 5025, 50);
    rd.addLimit(9, Side::Sell, 5025, 30);
    rd.addLimit(1, Side::Buy, 5000, 100);
    rd.addLimit(4, Side::Buy, 5000, 50);
    rd.addLimit(2, Side::Buy, 4975, 300);

    check(rd.reduce(1, 60), "reduce #1 by 60");
    check(rd.volumeAt(Side::Buy, 5000) == 90, "50.00 level now 40 + 50 = 90");
    check(!rd.reduce(99, 10), "reduce unknown id fails");
    check(!rd.reduce(1, 0), "reduce by 0 fails");
    check(!rd.reduce(1, -5), "reduce by negative fails");
    check(rd.volumeAt(Side::Buy, 5000) == 90, "failed reduces changed nothing");

    // #1 kept its place: a SELL 60 @ 50.00 hits #1 (40) first, then #4 (20)
    std::vector<Trade> rt = rd.addLimit(30, Side::Sell, 5000, 60);
    check(rt.size() == 2, "#30 makes 2 trades");
    check(rt[0].restingId == 1 && rt[0].qty == 40, "40 with #1 (kept its place)");
    check(rt[1].restingId == 4 && rt[1].qty == 20, "20 with #4");
    check(rd.volumeAt(Side::Buy, 5000) == 30, "#4 keeps 30");

    // reducing by all of it (or more) = cancel
    check(rd.reduce(4, 30), "reduce #4 by its full 30");
    check(rd.volumeAt(Side::Buy, 5000) == 0 && rd.bestBid() == 4975, "50.00 level gone");
    check(!rd.cancel(4), "#4 is gone from the index");
    check(rd.reduce(2, 500), "reduce #2 by more than it has");
    check(!rd.hasBid(), "bids now empty");
    rd.print();

        // ---- price change tests ----
    // (a) #4 moves down 50.00 -> 49.75: no trade, goes to the BACK of 49.75
    OrderBook pa;
    pa.addLimit(7, Side::Sell, 5050, 200);
    pa.addLimit(3, Side::Sell, 5025, 50);
    pa.addLimit(9, Side::Sell, 5025, 30);
    pa.addLimit(1, Side::Buy, 5000, 100);
    pa.addLimit(4, Side::Buy, 5000, 50);
    pa.addLimit(2, Side::Buy, 4975, 300);

    std::vector<Trade> pa1 = pa.changePrice(4, 4975);
    check(pa1.empty(), "#4 to 49.75: no trades");
    check(pa.volumeAt(Side::Buy, 5000) == 100, "50.00 now only #1");
    check(pa.volumeAt(Side::Buy, 4975) == 350, "49.75 now #2 + #4");
    // SELL 400 @ 49.75 takes #1 (100) then #2 (300) and stops: #4 is behind #2
    std::vector<Trade> pa2 = pa.addLimit(40, Side::Sell, 4975, 400);
    check(pa2.size() == 2, "#40 makes 2 trades");
    check(pa2[0].restingId == 1 && pa2[0].qty == 100, "100 with #1");
    check(pa2[1].restingId == 2 && pa2[1].qty == 300, "300 with #2 (ahead of #4)");
    check(pa.volumeAt(Side::Buy, 4975) == 50, "#4 untouched, last in queue");

    // (b) #1 moves up 50.00 -> 50.25: crosses, trades like a new order
    OrderBook pb;
    pb.addLimit(7, Side::Sell, 5050, 200);
    pb.addLimit(3, Side::Sell, 5025, 50);
    pb.addLimit(9, Side::Sell, 5025, 30);
    pb.addLimit(1, Side::Buy, 5000, 100);
    pb.addLimit(4, Side::Buy, 5000, 50);
    pb.addLimit(2, Side::Buy, 4975, 300);

    std::vector<Trade> pb1 = pb.changePrice(1, 5025);
    check(pb1.size() == 2, "#1 to 50.25: 2 trades");
    check(pb1[0].incomingId == 1 && pb1[0].restingId == 3 && pb1[0].qty == 50, "50 with #3");
    check(pb1[1].restingId == 9 && pb1[1].qty == 30, "30 with #9");
    check(pb.bestBid() == 5025 && pb.volumeAt(Side::Buy, 5025) == 20, "#1 rests 20 @ 50.25");
    check(pb.volumeAt(Side::Buy, 5000) == 50, "50.00 still has #4");
    check(pb.bestAsk() == 5050, "best ask now 50.50");

    // (c) nothing happens for an unknown id or the same price
    check(pb.changePrice(99, 5000).empty(), "unknown id: no trades");
    check(pb.changePrice(4, 5000).empty(), "same price: no trades");
    check(pb.volumeAt(Side::Buy, 5000) == 50 && pb.cancel(4), "#4 still there after same-price change");
    pb.print();

    // ---- edge cases: duplicate ids ----
    OrderBook dup;
    dup.addLimit(1, Side::Buy, 5000, 100);
    std::vector<Trade> d1 = dup.addLimit(1, Side::Buy, 4975, 50);       // same id, same side
    check(d1.empty(), "dup id (same side) rejected");
    check(dup.volumeAt(Side::Buy, 4975) == 0, "dup id did not rest at 49.75");
    check(dup.volumeAt(Side::Buy, 5000) == 100, "original #1 untouched");

    std::vector<Trade> d2 = dup.addLimit(1, Side::Sell, 5000, 30);      // same id, other side, would cross
    check(d2.empty(), "dup id (other side) rejected, no self-trade");
    check(dup.volumeAt(Side::Buy, 5000) == 100, "#1 still 100");

    std::vector<Trade> d3 = dup.addMarket(1, Side::Sell, 30);           // market with a resting id
    check(d3.empty(), "dup id market order rejected");
    check(dup.volumeAt(Side::Buy, 5000) == 100, "#1 still 100 after market dup");

    check(dup.cancel(1), "cancel #1 works");
    check(!dup.hasBid(), "book empty: no orphan order left behind");

    std::vector<Trade> d4 = dup.changePrice(1, 4900);                    // gone, nothing to change
    check(d4.empty() && !dup.hasBid(), "changePrice on cancelled id does nothing");
    dup.addLimit(5, Side::Buy, 5000, 10);
    dup.changePrice(5, 4990);                                            // cancel + re-add with SAME id must still work
    check(dup.volumeAt(Side::Buy, 4990) == 10, "changePrice still works (re-add after cancel)");

        // ---- edge cases: bad prices and quantities ----
    OrderBook bad;
    bad.addLimit(1, Side::Buy, 5000, 100);
    bad.addLimit(2, Side::Sell, 5050, 100);

    check(bad.addLimit(10, Side::Sell, -100, 50).empty(), "sell @ -100 rejected");
    check(bad.volumeAt(Side::Buy, 5000) == 100, "bids not swept by bad sell");
    check(bad.bestAsk() == 5050, "no ask resting at -100");
    check(!bad.cancel(10), "#10 not in book");

    check(bad.addLimit(11, Side::Sell, 0, 50).empty(), "sell @ 0 rejected");
    check(bad.volumeAt(Side::Buy, 5000) == 100 && bad.bestAsk() == 5050, "price 0 changed nothing");
    check(bad.addLimit(12, Side::Buy, -100, 50).empty() && !bad.cancel(12), "buy @ -100 rejected");

    check(bad.addLimit(13, Side::Buy, 5050, 0).empty() && !bad.cancel(13), "qty 0 rejected");
    check(bad.addLimit(14, Side::Buy, 5050, -10).empty() && !bad.cancel(14), "negative qty rejected");
    check(bad.addMarket(15, Side::Buy, 0).empty(), "market qty 0 rejected");
    check(bad.volumeAt(Side::Sell, 5050) == 100, "asks untouched by bad orders");

    // a rejected price change must leave the order exactly as it was
    std::vector<Trade> bp = bad.changePrice(1, 0);
    check(bp.empty(), "changePrice to 0 rejected");
    check(bad.volumeAt(Side::Buy, 5000) == 100, "#1 still resting at 50.00 after bad changePrice");
    check(bad.changePrice(1, -50).empty() && bad.volumeAt(Side::Buy, 5000) == 100, "changePrice to -50: #1 still there");
    check(bad.cancel(1), "#1 can still be cancelled");

        // ---- edge cases: exact boundaries (fresh README book each) ----
    OrderBook b1;
    b1.addLimit(7, Side::Sell, 5050, 200);
    b1.addLimit(3, Side::Sell, 5025, 50);
    b1.addLimit(9, Side::Sell, 5025, 30);
    b1.addLimit(1, Side::Buy, 5000, 100);
    b1.addLimit(4, Side::Buy, 5000, 50);
    b1.addLimit(2, Side::Buy, 4975, 300);
    std::vector<Trade> e1 = b1.addLimit(40, Side::Buy, 5025, 50);     // exactly #3's size
    check(e1.size() == 1 && e1[0].restingId == 3 && e1[0].qty == 50, "#40: one trade, 50 with #3");
    check(!b1.cancel(3), "#3 gone (filled exactly)");
    check(b1.volumeAt(Side::Sell, 5025) == 30, "#9 untouched");
    check(!b1.cancel(40), "#40 filled exactly, never rested");

    OrderBook b2;
    b2.addLimit(7, Side::Sell, 5050, 200);
    b2.addLimit(3, Side::Sell, 5025, 50);
    b2.addLimit(9, Side::Sell, 5025, 30);
    b2.addLimit(1, Side::Buy, 5000, 100);
    std::vector<Trade> e2 = b2.addLimit(41, Side::Buy, 5025, 80);     // exactly the whole 50.25 level
    check(e2.size() == 2, "#41: two trades");
    check(b2.volumeAt(Side::Sell, 5025) == 0 && b2.bestAsk() == 5050, "50.25 level erased, best ask 50.50");
    check(b2.volumeAt(Side::Sell, 5050) == 200, "50.50 untouched");
    check(!b2.cancel(41), "#41 never rested");

    OrderBook b3;
    b3.addLimit(3, Side::Sell, 5025, 50);
    b3.addLimit(1, Side::Buy, 5000, 100);
    std::vector<Trade> e3 = b3.addLimit(42, Side::Buy, 5024, 70);     // one tick below best ask
    check(e3.empty(), "#42 one tick below best ask: no trade");
    check(b3.bestBid() == 5024 && b3.volumeAt(Side::Buy, 5024) == 70, "#42 rests, new best bid 50.24");
    check(b3.bestAsk() - b3.bestBid() == 1, "spread is 1 tick");

    OrderBook b4;
    b4.addLimit(7, Side::Sell, 5050, 200);
    b4.addLimit(3, Side::Sell, 5025, 50);
    b4.addLimit(9, Side::Sell, 5025, 30);
    std::vector<Trade> e4 = b4.addLimit(43, Side::Buy, 5050, 280);    // exactly every share for sale
    check(e4.size() == 3, "#43: three trades");
    check(!b4.hasAsk(), "ask side empty");
    check(!b4.hasBid() && !b4.cancel(43), "#43 filled exactly, nothing rests");

        // ---- edge cases: sequences and the empty book ----
    OrderBook s1;
    s1.addLimit(7, Side::Sell, 5050, 200);
    s1.addLimit(3, Side::Sell, 5025, 50);
    s1.addLimit(9, Side::Sell, 5025, 30);
    s1.addLimit(50, Side::Buy, 5025, 20);                               // #3 partly filled: 30 left
    check(s1.volumeAt(Side::Sell, 5025) == 60, "#3 has 30 left, #9 30");
    check(s1.reduce(3, 30), "reduce #3 by its remaining 30");
    check(!s1.cancel(3), "#3 removed (reduce by all = cancel)");
    std::vector<Trade> s1t = s1.addLimit(52, Side::Buy, 5025, 10);
    check(s1t.size() == 1 && s1t[0].restingId == 9, "#9 now at the front of 50.25");

    OrderBook s2;
    s2.addLimit(7, Side::Sell, 5050, 200);
    s2.addLimit(3, Side::Sell, 5025, 50);
    s2.addLimit(9, Side::Sell, 5025, 30);
    s2.addLimit(51, Side::Buy, 5025, 20);                               // #3 partly filled: 30 left
    check(s2.changePrice(3, 5050).empty(), "#3 moves to 50.50, no trade");
    check(s2.volumeAt(Side::Sell, 5050) == 230, "#3 took its remaining 30, not 50");
    std::vector<Trade> s2t = s2.addLimit(53, Side::Buy, 5050, 260);    // #9 30, then #7 200, then #3 30
    check(s2t.size() == 3 && s2t[0].restingId == 9, "#53: three trades, #9 first");
    check(s2t.size() == 3 && s2t[1].restingId == 7 && s2t[2].restingId == 3, "#7 before #3 at 50.50 (#3 lost its place)");

    OrderBook empty;
    check(!empty.cancel(1), "empty book: cancel -> false");
    check(!empty.reduce(1, 10), "empty book: reduce -> false");
    check(empty.changePrice(1, 5000).empty(), "empty book: changePrice -> no trades");
    check(empty.addMarket(2, Side::Buy, 100).empty(), "empty book: market buy -> no trades");
    check(empty.addMarket(3, Side::Sell, 100).empty(), "empty book: market sell -> no trades");
    check(!empty.hasBid() && !empty.hasAsk(), "empty book still empty");

    check(m.checkInvariants() && mk.checkInvariants() && rd.checkInvariants()
        && pa.checkInvariants() && pb.checkInvariants() && dup.checkInvariants()
        && bad.checkInvariants() && s1.checkInvariants() && s2.checkInvariants(),
        "invariants hold on all test books");

        // ---- queue internals: slot reuse, cancel in the middle, best price after a level empties ----
    // (written for v2's pool + linked queues + tracked best price; v1 must give the same answers)
    OrderBook q1;
    q1.addLimit(1, Side::Buy, 100, 10);
    q1.addLimit(2, Side::Buy, 100, 10);
    q1.addLimit(3, Side::Buy, 100, 10);
    q1.cancel(1);                                             // frees #1's slot
    q1.addLimit(4, Side::Buy, 100, 10);                       // v2: reuses that freed slot (slot 0)
    std::vector<Trade> q1t = q1.addLimit(5, Side::Sell, 100, 25);
    check(q1t.size() == 3, "reused slot: three trades");
    check(q1t.size() == 3 && q1t[0].restingId == 2 && q1t[1].restingId == 3 && q1t[2].restingId == 4,
          "reused slot: time order #2, #3, #4 (queue order, not slot order)");
    check(q1t.size() == 3 && q1t[0].qty == 10 && q1t[1].qty == 10 && q1t[2].qty == 5, "reused slot: 10, 10, 5");
    check(q1.volumeAt(Side::Buy, 100) == 5, "#4 has 5 left");

    OrderBook q2;
    q2.addLimit(1, Side::Buy, 100, 10);
    q2.addLimit(2, Side::Buy, 100, 10);
    q2.addLimit(3, Side::Buy, 100, 10);
    check(q2.cancel(2), "cancel the middle order");
    check(q2.checkInvariants(), "links still correct right after the middle cancel");
    std::vector<Trade> q2t = q2.addLimit(4, Side::Sell, 100, 15);
    check(q2t.size() == 2 && q2t[0].restingId == 1 && q2t[0].qty == 10
          && q2t[1].restingId == 3 && q2t[1].qty == 5, "after middle cancel: #1 10, then #3 5");
    check(q2.cancel(3) && !q2.hasBid(), "last order gone: level and side empty");
    q2.addLimit(5, Side::Buy, 100, 7);                        // empty level used again
    check(q2.bestBid() == 100 && q2.volumeAt(Side::Buy, 100) == 7, "emptied level reused correctly");

    OrderBook q3;
    q3.addLimit(1, Side::Buy, 100, 10);
    q3.addLimit(2, Side::Buy, 98, 10);                        // gap: nothing at 99
    q3.addLimit(3, Side::Sell, 100, 10);                      // takes all of 100
    check(q3.hasBid() && q3.bestBid() == 98, "best bid skips the empty 99, lands on 98");
    check(!q3.hasAsk(), "the sell was fully filled, nothing rests");
    q3.addLimit(4, Side::Sell, 98, 10);                       // takes all of 98
    check(!q3.hasBid(), "last bid level gone: no bids");

    OrderBook q4;
    q4.addLimit(1, Side::Buy, 100, 10);
    q4.addLimit(2, Side::Buy, 98, 10);
    check(q4.cancel(2) && q4.bestBid() == 100, "a non-best level empties: best bid stays 100");
    q4.addLimit(3, Side::Sell, 103, 10);
    q4.addLimit(4, Side::Sell, 101, 10);
    check(q4.cancel(3) && q4.bestAsk() == 101, "a non-best ask level empties: best ask stays 101");

    OrderBook q5;                                             // one order sweeps three ask levels
    q5.addLimit(1, Side::Sell, 101, 10);
    q5.addLimit(2, Side::Sell, 102, 10);
    q5.addLimit(3, Side::Sell, 104, 10);
    q5.addLimit(4, Side::Sell, 106, 10);
    std::vector<Trade> q5t = q5.addLimit(5, Side::Buy, 104, 35);
    check(q5t.size() == 3 && q5t[0].price == 101 && q5t[1].price == 102 && q5t[2].price == 104,
          "sweep: trades at 101, 102, 104 (resting prices)");
    check(q5.bestBid() == 104 && q5.volumeAt(Side::Buy, 104) == 5, "sweep: leftover 5 rests as the best bid");
    check(q5.bestAsk() == 106, "sweep: best ask moved to 106");

    OrderBook q6;                                             // keep a COPY of the trades (v2 reuses its vector)
    q6.addLimit(1, Side::Sell, 100, 10);
    q6.addLimit(2, Side::Sell, 101, 10);
    std::vector<Trade> keep = q6.addLimit(3, Side::Buy, 100, 10);
    q6.addLimit(4, Side::Buy, 101, 10);                       // next call overwrites v2's internal vector
    check(keep.size() == 1 && keep[0].restingId == 1, "a copied trade list survives the next call");

    check(q1.checkInvariants() && q2.checkInvariants() && q3.checkInvariants()
        && q4.checkInvariants() && q5.checkInvariants() && q6.checkInvariants(),
        "invariants hold on the queue-internals books");

#ifdef USE_V2
    // ---- price range (v2 step C: flat price array, prices 1..MAX_PRICE) ----
    OrderBook pr;
    check(pr.addLimit(1, Side::Buy, 100001, 10).empty() && !pr.hasBid() && !pr.cancel(1), "price above MAX_PRICE rejected");
    check(pr.volumeAt(Side::Buy, 100001) == 0 && pr.volumeAt(Side::Sell, 250000) == 0, "volumeAt above MAX_PRICE is 0");
    pr.addLimit(2, Side::Sell, 100000, 5);                      // exactly MAX_PRICE is allowed
    pr.addLimit(3, Side::Sell, 99999, 5);
    check(pr.hasAsk() && pr.bestAsk() == 99999, "first ask sets best ask (no asks before)");
    check(pr.cancel(3) && pr.bestAsk() == 100000, "best ask found at MAX_PRICE after the best level empties");
    check(pr.changePrice(2, 100001).empty() && pr.volumeAt(Side::Sell, 100000) == 5, "changePrice above MAX_PRICE rejected, order untouched");
    pr.addLimit(4, Side::Buy, 1, 7);                             // lowest possible price
    pr.addLimit(5, Side::Buy, 50, 7);
    check(pr.cancel(5) && pr.bestBid() == 1, "best bid found at price 1 after a far scan");
    check(pr.cancel(4) && !pr.hasBid(), "last bid gone: no bids");
    check(pr.cancel(2) && !pr.hasAsk(), "last ask gone: no asks");
    check(pr.checkInvariants(), "invariants hold on the price-range book");
#endif
#ifdef USE_V2
    // ---- order ids (v2 step D: id -> slot vector, ids 0 .. MAX_ID - 1) ----
    OrderBook ib;
    check(ib.addLimit(-5, Side::Buy, 5000, 10).empty() && !ib.hasBid(), "negative id rejected");
    check(ib.addLimit(OrderBook::MAX_ID, Side::Buy, 5000, 10).empty() && !ib.hasBid(), "id == MAX_ID rejected");
    check(ib.addMarket(-1, Side::Buy, 10).empty(), "negative id market order rejected");
    check(!ib.cancel(-5) && !ib.cancel(OrderBook::MAX_ID) && !ib.cancel(2000000000), "cancel of impossible ids: false, no crash");
    check(!ib.reduce(-1, 5) && ib.changePrice(-1, 5000).empty(), "reduce / changePrice of a negative id: nothing");
    ib.addLimit(0, Side::Buy, 5000, 10);                                  // id 0 is allowed
    ib.addLimit(OrderBook::MAX_ID - 1, Side::Buy, 4990, 20);             // largest allowed id
    check(ib.volumeAt(Side::Buy, 5000) == 10 && ib.volumeAt(Side::Buy, 4990) == 20, "ids 0 and MAX_ID - 1 rest");
    check(ib.addLimit(0, Side::Sell, 6000, 5).empty() && !ib.hasAsk(), "id 0 duplicate still rejected");
    check(ib.cancel(OrderBook::MAX_ID - 1) && ib.bestBid() == 5000, "cancel the largest id");
    check(ib.cancel(0) && !ib.hasBid(), "cancel id 0");
    check(ib.checkInvariants(), "invariants hold on the id book");
#endif
    return 0;
}