# Order Book: a limit order book and matching engine in C++

## What it does
The order book receives buy and sell orders for one instrument. Each new order is first matched against the waiting orders on the opposite side. Anything that is not filled (the whole order, or what is left after a partial fill) waits in the book on its own side until it is matched or cancelled.

## Order
Each order has 4 fields:
1. **ID**: a unique number, used to cancel or modify the order
2. **Side**: BUY (a bid) or SELL (an ask)
3. **Price**: the limit price per share, stored as an `int` number of ticks (e.g. ₹50.25 = 5025), because `float`/`double` cannot represent prices exactly
4. **Quantity**: how many shares are still open (it goes down as the order is filled)

## Data structures (v1)
- **Two maps, one per side:** `std::map<int, std::list<Order>> bids, asks;`, keyed by price. A `std::map` keeps its keys sorted, so the best price on each side is always at one end, with no searching.
- **A queue per price level:** the `std::list<Order>` at each price holds the orders at that price in arrival order. New orders `push_back`; matching takes from the `front`.
- **An id map for cancel:** `std::unordered_map<int, OrderLocation>`, where `OrderLocation` stores the order's side, its price, and a `std::list<Order>::iterator` pointing at it. With these, a cancel jumps straight to the order (no searching through the list) and knows which map and price level to tidy up afterwards.

## Operations
Every function that can trade returns a `std::vector<Trade>`, one `Trade` per fill: `{ incomingId, restingId, price, qty }`. A trade always happens at the resting (waiting) order's price.

1. **`addLimit(id, side, price, qty)` (limit order):** while the new order still has quantity and the best level on the opposite side crosses its price (a BUY crosses if its price ≥ best ask; a SELL crosses if its price ≤ best bid), trade with the order at the front of that level, for the smaller of the two quantities. Filled orders are removed, and empty levels are removed. Whatever quantity is left joins the back of the queue at its own price on its own side, and is recorded in the id map.
2. **`addMarket(id, side, qty)` (market order):** "fill as much as possible right now, at any price". It runs the same matching loop with an extreme price (`INT_MAX` for a BUY, `INT_MIN` for a SELL), so every level on the opposite side crosses. A market order **never rests**: if the opposite side runs out first, the unfilled quantity is dropped.
3. **`cancel(id)`:** look up the id in the id map to get its side, price and list iterator; erase the order from that list; if the list is now empty, erase that price level from the map; erase the id from the id map. Returns `false` if the id is not in the book.
4. **`reduce(id, byQty)`:** lowers an order's quantity by `byQty` **and keeps its place in the queue** (taking less can only help the orders behind it). The id map's iterator reaches the order directly, so no searching. Reducing by the whole quantity or more is the same as a cancel. Returns `false` for an unknown id or `byQty ≤ 0`.
5. **`changePrice(id, newPrice)`:** the order **loses its place**: it is cancelled and added again as a new limit order at the new price, at the back of that level's queue. If the new price crosses the other side, it trades immediately, like any new order. Same price or unknown id: nothing changes.
6. **best bid:** the highest price any buyer will pay = the **last** key of `bids` (`bids.rbegin()`).
7. **best ask:** the lowest price any seller will accept = the **first** key of `asks` (`asks.begin()`).

Inside the class, `addLimit` and `addMarket` share one private function, `match(id, side, price, qty)`, which runs the matching loop and passes the remaining `qty` back by reference. The only difference between them is what happens to the leftover: `addLimit` rests it, `addMarket` drops it.

## Rules
**Price-time priority:** orders are matched in two steps. First by price (the best price first), which the sorted map handles. Then, within one price, by time of arrival (earliest first), which the list's order handles.

**Partial fills:**
- If a waiting order is only partly filled by an incoming order, it keeps its place at the front of its queue with the reduced quantity.
- If an incoming order is only partly filled because no more opposite orders cross its price, the remaining quantity joins the back of the queue at its own price.

**Empty level removal:** a price level exists only while it has orders. If a list becomes empty after a fill or a cancel, that price is erased from the map. Otherwise best bid/ask would point at a level with no orders, and matching would call `front()` on an empty list (undefined behaviour).

## Worked example
Starting book (prices in ₹, queues in arrival order):
```
SELL (asks)
  50.50   200   [#7: 200]
  50.25    80   [#3: 50, #9: 30]     ← best ask
  ------------------------------- spread 0.25
  50.00   150   [#1: 100, #4: 50]    ← best bid
  49.75   300   [#2: 300]
BUY (bids)
```
New order **#10: BUY 60 @ 50.25**. It crosses, since 50.25 ≥ the best ask of 50.25.
1. Trade **50 @ 50.25** with #3 (it arrived before #9). #3 is fully filled and removed.
2. #10 still needs 10. Trade **10 @ 50.25** with #9. #9 keeps 20 and stays at the front of its queue.
3. #10 is fully filled, so it never enters the book.

Book afterwards:
```
SELL (asks)
  50.50   200   [#7: 200]
  50.25    20   [#9: 20]             ← best ask
  -------------------------------
  50.00   150   [#1: 100, #4: 50]    ← best bid
  49.75   300   [#2: 300]
BUY (bids)
```
If a new order does not cross (e.g. BUY 70 @ 49.90), no trade happens: a new 49.90 level is created on the BUY side and the order waits there.

## Build and test
In WSL, from the repo folder:
```
cmake -S . -B build && cmake --build build && ./build/orderbook
```
`src/main.cpp` runs 68 PASS/FAIL checks: resting orders and cancel, the worked example above, partial fills on both sides, market orders (including one into an empty side), reduce, and price changes that do and don't trade.

## Roadmap
- **v1:** correct and tested (`std::map` + `std::list` + `std::unordered_map`)
- **v2:** fast (flat arrays of price levels, preallocated orders, no allocation on the hot path), benchmarked against v1
- **v3:** multithreaded pipeline with a lock-free queue