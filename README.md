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

## Data structures (v2)
v2 keeps exactly the same rules and the same functions, and replaces every container on the hot path. Each change was a separate step, measured on its own (see Performance):
- **A. Reused trade list:** the book owns one `std::vector<Trade>` and clears it at the start of each call; functions return `const std::vector<Trade>&`. `clear()` keeps the capacity, so after the first big burst no call allocates. Catch: the next call overwrites the list, so a caller who wants to keep the trades must copy them.
- **B. Order pool + index-linked queues:** all orders live in one `std::vector<Order>` (the pool); a "slot" is an index into it. Each order stores `prev` / `next` slot numbers, and each price level is just `{head, tail}`. Removed orders' slots go on a free list and are reused, so resting an order never allocates. Indices (not pointers) stay valid when the pool grows. Queue order comes from the links, not from slot numbers, so a reused low slot still joins the back of its queue.
- **C. Flat price arrays:** `m_bidLevels[price]` / `m_askLevels[price]` are plain arrays of levels for every price from 1 to `MAX_PRICE` (100,000 ticks), so finding a level is one array access (no tree walk, no allocation). The book tracks the best bid and best ask itself; when the best level empties it scans to the next non-empty price (usually a few steps, since orders cluster near the best price; worst case the whole array).
- **D. id → slot vector:** `m_idToSlot[id]` gives an order's slot directly (`-1` = not in the book), replacing the `unordered_map` (no hashing, no node allocated or freed per order). It assumes ids are non-negative and below `MAX_ID` (10,000,000).
- **Page-fault fix:** `m_idToSlot` is filled with `-1` for all `MAX_ID` ids in the constructor (40 MB, touched once at startup), so it never grows or touches fresh memory while trading. The invariant checker only walks ids up to the highest one used.

## Operations
Every function that can trade returns its trades, one `Trade` per fill: `{ incomingId, restingId, price, qty }` (v1 returns a new `std::vector<Trade>`; v2 returns a `const std::vector<Trade>&` to a list it reuses). A trade always happens at the resting (waiting) order's price. The descriptions below use v1's containers; v2 does the same steps with the structures above.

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
- v2 only: prices above `MAX_PRICE` (100,000 ticks) and ids outside `0 .. MAX_ID - 1` are rejected, because they index fixed-size arrays.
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
./build/orderbook              # v1: 142 PASS/FAIL checks
./build/orderbook_v2           # v2: 161 PASS/FAIL checks (the same 142 + 19 v2-only)
./build/replay_v2 100000 42    # seeded random replay with invariant checks (also ./build/replay for v1)
./build/tradelog 1000000 42 > /tmp/v1.txt && ./build/tradelog_v2 1000000 42 > /tmp/v2.txt && cmp /tmp/v1.txt /tmp/v2.txt && echo SAME
./build/bench_v2               # throughput (also ./build/bench for v1)
./build/latency_v2             # per-operation latency percentiles (also ./build/latency for v1)
bash tools/bench_steps.sh      # rebuilds every v2 step from its commit and benchmarks them back-to-back
```
Three layers of checks, each catching what the others miss:
- **Unit tests** (`src/main.cpp`, same file for v1 and v2): resting orders and cancel, the worked example above, partial fills on both sides, market orders (including into an empty side), reduce, price changes that do and don't trade, edge cases (duplicate ids, zero/negative price and quantity, a rejected price change, exact-size fills, clearing a whole level or side, one tick away from crossing, every operation on an empty book), and queue internals (a reused slot keeps time order, cancelling from the middle of a queue, the best price skipping an empty level, a sweep across several levels). v2 adds tests for the price range (`MAX_PRICE`) and order ids (`MAX_ID`, negative ids). These check the **rules**.
- **Invariants + random replay:** `checkInvariants()` verifies that the book is healthy: (1) never crossed, (2) no empty price levels, (3) every resting order has qty > 0, (4) every order sits at its own price on its own side, (5) the number of orders equals the number of id entries, (6) every id points at that exact order. v2 adds: queue links are consistent both ways, every slot is either in use or on the free list, there are no stale id entries, and the stored best bid/ask equal the best found by walking the levels. `src/replay.cpp` runs 100,000 random operations (50% limit, 5% market, 25% cancel, 10% reduce, 10% price change; prices in a narrow band so orders cross often; cancels/reduces/price changes also hit ids that are already gone) from a fixed seed, with `checkInvariants()` after every step, so any failure reproduces exactly. These check the **structure**. Planted bugs to prove it: removing the empty-level erase was caught at step 3, matching with `<` instead of `<=` at step 139, and (v2) freeing a slot twice at step 3.
- **Differential test** (`src/tradelog.cpp`): v1 is simple and already trusted, so it is the answer key for v2. Both run the same 1,000,000 random operations and print one line per operation (every trade with its ids, price and quantity; whether each cancel/reduce found its order; the best bid/ask and their volumes afterwards), and the two outputs are compared byte for byte. **They are identical for seeds 42, 7 and 2025** (3M operations, ~1.42M trades). This checks **every answer**: a planted bug that used the wrong price whenever a fill was exactly 7 shares passed all unit tests and the replay's invariant checks, and was caught by the differential test at operation 277.

## Performance
**Workload:** `src/bench.cpp` generates 1,000,000 operations up front (same mix as the replay, seed 42, so random-number generation is not timed), then times applying them to a fresh book with `std::chrono::steady_clock`, 5 runs; the invariants are checked once, after the timed part. Every run of every version makes the same 473,109 trades. Prices stay within 101 ticks (~48 levels per side), and the book grows steadily to ~46,000 resting orders by the end (cancels pick random ids, most of them already gone). Single thread, g++ 13.3 with `-O2`, WSL2 Ubuntu 24.04 on a laptop.

### Throughput: each v2 step
Every step was rebuilt from its own commit and all versions were benchmarked in one session, alternating (v1, A, B, C, D, final, v1, …), 3 rounds × 5 runs = 15 runs each (`tools/bench_steps.sh`). Comparing numbers from different days is not reliable: v1 alone measured anywhere from ~104 to ~153 ns/op on different days with no code change.

| Version | What changed | Median ns/op | Fastest ns/op | vs v1 | Allocations per op |
| --- | --- | --- | --- | --- | --- |
| v1 | `std::map` + `std::list` + `unordered_map` | 112.2 | 107.5 | 1.00× | 1.32 |
| A | + reuse the trades vector | 101.0 | 98.2 | 1.11× | 0.86 |
| B | + order pool, index-linked queues | 91.9 | 88.1 | 1.22× | 0.54 |
| C | + flat price arrays, tracked best bid/ask | 66.2 | 63.8 | 1.70× | 0.33 |
| D | + id → slot vector instead of `unordered_map` | 38.1 | 37.1 | 2.94× | ~0.00005 |
| **v2 final** | + pre-filled id vector (page-fault fix) | **33.6** | **32.9** | **3.34×** | ~0 |

**v2: ~34 ns per operation (~30 M operations/second), 3.3× faster than v1.** Allocations were counted by replacing the global `operator new` with a counting version. Each step's gain applies to the time that is left, so the gains multiply rather than add. The biggest single step was D: the hash map was used on almost every operation (a duplicate check and an insert on every add, a lookup and an erase on every cancel and every fully filled order), and each use hashed the id and followed a pointer to a separately allocated node.

### Latency: per operation
`src/latency.cpp` runs the same 1M operations but reads the clock before and after **each** operation, stores the 1M durations, sorts them and reports percentiles (p99 = only 1 operation in 100 is slower). Reading the clock twice costs ~21 ns, which is included in every number below (so per-op numbers look slower than the throughput above). Average of runs 2–3; ns:

| | p50 | p90 | p99 | p99.9 | p99.99 | max |
| --- | --- | --- | --- | --- | --- | --- |
| v1 | 112 | 248 | 491 | 752 | ~10,000 | ~1.1 ms |
| v2 final | 52 | 93 | 166 | 263 | ~3,600 | ~0.25 ms |
| v2 better by | 2.2× | 2.7× | 3.0× | 2.9× | ~2.8× | ~4× |

What the latency measurements showed:
- **A faster average does not mean a faster tail.** Before the page-fault fix, v2 (step D) was 2.9× faster on average but only 2.4× better at p99.9, and for limit orders its p99.9 was *worse* than v1's (~1.2 µs vs ~0.8 µs). The cause was page faults: `m_idToSlot` grew by 4 bytes per new id, so every 1,024th new id was the first write to a fresh 4 KB page (~1 µs), which is 1 limit order in ~1,000, exactly the p99.9 position. Filling the vector once in the constructor brought limit p99.9 down to ~300 ns and also made the average ~12% faster (no growth, no copying, no resize call per new order).
- **The slowest single operations were containers growing:** in v1, the `unordered_map` rebuilding its bucket table (~1–1.5 ms); in v2 before the fix, `m_idToSlot` doubling and copying (~0.5 ms, at ids 195,489 and 390,969). These repeat at the same operation every run (the operations are seeded). The remaining v2 max (~0.25 ms) is most likely the order pool doubling; reserving the pool up front would remove it.
- **p99.99 and the occasional multi-millisecond max are the machine, not the code:** the OS interrupting the program, other programs, WSL. They land on a different operation each run, so the max is reported as a rough figure, not a precise one. Real trading systems reduce this by reserving a CPU core for the trading thread.

## Roadmap
- **v1 (done):** correct and tested (`std::map` + `std::list` + `std::unordered_map`), ~112 ns/op
- **v2 (done):** order pool, flat price arrays, id → slot vector, no allocation on the hot path; checked against v1 by a differential test; ~34 ns/op (3.3× faster), p99.9 263 ns vs 752 ns
- **v3:** multithreaded pipeline (order generator → matching engine → trade logger) with a lock-free single-producer/single-consumer queue, measured against a mutex queue