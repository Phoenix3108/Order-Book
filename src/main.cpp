#include "orderbook.h"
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
    return 0;
}