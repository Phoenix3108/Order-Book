#include "ring.h"
#include <iostream>

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << "\n";
}

int main()
{
    // ---- 1-3: empty, fill until full, empty in order ----
    Ring<int, 4> r;                       // 4 slots -> holds at most 3
    int x = 0;
    check(!r.pop(x), "new ring is empty");
    check(r.push(1), "push 1");
    check(r.push(2), "push 2");
    check(r.push(3), "push 3");
    check(!r.push(4), "push 4 fails: full");
    check(r.pop(x) && x == 1, "pop 1");
    check(r.pop(x) && x == 2, "pop 2");
    check(r.pop(x) && x == 3, "pop 3");
    check(!r.pop(x), "empty again");

    // ---- 4: wrap around the circle many times, order kept ----
    bool wrapOk = true;
    for (int i = 0; i < 100; ++i)
    {
        if (!r.push(2 * i) || !r.push(2 * i + 1))
            wrapOk = false;
        int a = -1, b = -1;
        if (!r.pop(a) || !r.pop(b) || a != 2 * i || b != 2 * i + 1)
            wrapOk = false;
    }
    check(wrapOk, "100 rounds of push 2 / pop 2: all succeed, in order");
    check(!r.pop(x), "empty after the wrap test");

    // ---- 5: the hand trace from Sun 27 (A=1, B=2, ...) on a fresh ring ----
    Ring<int, 4> r2;
    check(r2.push(1), "trace: push A");
    check(r2.push(2), "trace: push B");
    check(r2.pop(x) && x == 1, "trace: pop -> A");
    check(r2.push(3), "trace: push C");
    check(r2.push(4), "trace: push D (tail wraps to 0)");
    check(!r2.push(5), "trace: push E fails (full)");
    check(r2.pop(x) && x == 2, "trace: pop -> B");
    check(r2.pop(x) && x == 3, "trace: pop -> C");
    check(r2.pop(x) && x == 4, "trace: pop -> D");
    check(!r2.pop(x), "trace: now empty");

    return 0;
}