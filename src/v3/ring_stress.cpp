#include <iostream>
#include <thread>
#include <chrono>
#include "ring.h"

void producer(Ring<long long, 1024>& r)
{
    for(long long i = 0; i < 10000000; ++i)
    {
        while(!r.push(i)){}
    }
    return;
}

void consumer(Ring<long long, 1024>& r,long long& mismatch)
{
    long long out = -1;
    long long expected = 0;   
    while(true)
    {
        if (expected >= 10000000)break;
        while(!r.pop(out)){};
        if (out != expected)
            mismatch++;
        expected++;
    }
    return;
}

int main()
{
    Ring<long long, 1024> r;
    long long mismatch = 0;
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    std::thread prod(producer, std::ref(r));
    std::thread cons(consumer, std::ref(r), std::ref(mismatch)); 
    prod.join();
    cons.join();
    std::chrono::steady_clock::time_point t1 = std::chrono::steady_clock::now();
    std::cout << "Mismatch: " << mismatch << "\n";
    std::cout << "Time per operation(ns/op): " << std::chrono::duration_cast<std::chrono::nanoseconds>(t1-t0).count() / 10000000.0 << "\n";
    return 0;
}