cmake_minimum_required(VERSION 3.20)
project(OrderBook CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-O2 -Wall -Wextra)

add_executable(orderbook src/main.cpp src/orderbook.cpp)
add_executable(replay src/replay.cpp src/orderbook.cpp)
add_executable(bench src/bench.cpp src/orderbook.cpp)