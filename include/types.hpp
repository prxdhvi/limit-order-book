#pragma once

#include <cstdint> 
#include <limits>

namespace meow {

// Type aliasing required types
using OrderId = uint64_t;
using Price = int64_t;   // real_price * PRICE_SCALE (to avoid floating point arithmetic)
using Quantity = uint64_t;
using Time = uint64_t;

constexpr int64_t SCALE_PRICE = 100;
constexpr Price INVALID_PRICE = std::numeric_limits<int64_t>::min();
constexpr OrderId INVALID_ID = 0;

// Enumerations for Order status and Order Types
enum class Side : uint8_t {
        Buy = 0,
        Sell =1,
};

enum class OrderType : uint8_t {
        Limit,
        GTC = Limit,
        Market,
        IOC,
        FOK,
};

enum class OrderStatus : uint8_t {
        New,
        PartiallyFilled,
        Filled,
        Cancelled,
        Rejected,
};


const char* side_type(Side s) noexcept;
const char* status_type(OrderStatus s) noexcept;

}
