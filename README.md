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

**Validation (an invalid request changes nothing):**
- `addLimit` rejects `price <= 0` or `qty <= 0`; `addMarket` rejects `qty <= 0`.
- `addLimit` and `addMarket` reject an id that is already resting in the book. Without this check the id map entry would be overwritten, leaving an "orphan" order that can never be cancelled, and an order could trade against another order with its own id (a self-trade).
- `changePrice` checks the new price **before** cancelling the old order. (An earlier version cancelled first, so a bad new price made the order disappear.)
- Rejected requests return an empty trade list (or `false`), and the book is left exactly as it was. Limitation: for `addLimit`/`addMarket`, "rejected" and "accepted but no trade" both return an empty list.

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

## Testing
In WSL, from the repo folder:
```
cmake -S . -B build && cmake --build build
./build/orderbook              # 123 PASS/FAIL checks
./build/replay 100000 42       # seeded random replay: arguments are steps and seed
./build/bench                  # timing, see Performance below
```
- **Unit tests** (`src/main.cpp`, 123 checks): resting orders and cancel, the worked example above, partial fills on both sides, market orders (including into an empty side), reduce, price changes that do and don't trade, and edge cases (duplicate ids, zero/negative price and quantity, a rejected price change, exact-size fills, clearing a whole level or side, one tick away from crossing, every operation on an empty book).
- **Invariants:** `checkInvariants()` verifies that the book is healthy: (1) never crossed (best bid < best ask), (2) no empty price levels, (3) every resting order has qty > 0, (4) every order sits at its own price on its own side, (5) the number of orders equals the number of id-map entries, (6) every id-map entry points at that exact order in its list.
- **Random replay** (`src/replay.cpp`): 100,000 random operations (50% limit, 5% market, 25% cancel, 10% reduce, 10% price change; prices in a narrow band so orders cross often; cancels/reduces/price changes also hit ids that are already gone) from a fixed seed, with `checkInvariants()` after every step. The same seed always replays the same sequence, so any failure can be reproduced exactly. To check that it really catches bugs, two deliberate bugs were planted: removing the empty-level erase was caught at step 3, and matching with `<` instead of `<=` was caught at step 139.

## Performance (v1 baseline)
`src/bench.cpp` generates 1,000,000 operations up front (same mix and seed as the replay, so random-number generation is not timed), then times applying them to a fresh book with `std::chrono::steady_clock`, 5 runs. The invariants are checked once, after the timed part.

| Run | Time for 1M ops | Throughput | Per op |
| --- | --- | --- | --- |
| 1 | 0.116 s | 8.63 M ops/s | 115.9 ns |
| 2 | 0.111 s | 9.05 M ops/s | 110.5 ns |
| 3 | 0.110 s | 9.13 M ops/s | 109.6 ns |
| 4 | 0.116 s | 8.61 M ops/s | 116.2 ns |
| 5 | 0.118 s | 8.50 M ops/s | 117.6 ns |

**Median: ~116 ns per operation (~8.6 M operations/second)**, single thread, g++ 13.3 with `-O2`, WSL2 Ubuntu 24.04 on a laptop. Every run made the same 473,109 trades and ended with a healthy book.

Notes on this number: prices stay within 101 ticks, so the book stays small (about 4,600 resting orders on about 48 price levels). It measures average cost (throughput), not the worst-case delay of a single operation. v2 will be measured on exactly the same workload.

## Roadmap
- **v1 (done):** correct and tested (`std::map` + `std::list` + `std::unordered_map`), ~116 ns/op baseline
- **v2:** fast (flat arrays of price levels, preallocated orders, no allocation on the hot path), benchmarked against v1
- **v3:** multithreaded pipeline with a lock-free queue