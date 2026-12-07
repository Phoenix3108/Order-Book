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
    return 0;
}