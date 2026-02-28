#pragma once

#include "types.hpp"
#include <cstdint>
#include <vector>
#include <string>
#include <cstddef>

namespace meow {

// L1
struct L1Data {
        Price bid_price = INVALID_PRICE;
        Quantity bid_quantity =0;
        uint32_t bid_orders =0;
        Price ask_price = INVALID_PRICE;
        Quantity ask_quantity =0;
        uint32_t ask_orders =0;
        Time t =0;

        bool has_bid() const noexcept;
        bool has_ask() const noexcept;
        bool has_both() const noexcept;
        Price spread() const noexcept;
        Price mid() const noexcept;

        std::string to_string() const;
};

// L2 
struct L2{
        Price price;
        Quantity total_quantity;
        uint32_t orders;
};

struct L2Data {
        std::vector<L2> bids; // stores from highest to lowest
        std::vector<L2> asks; // stores from lowest to highest
        Time t =0;

        std::string to_string(size_t depth = 3) const;
};

// L3
struct L3{
        OrderId order_id;
        Price price;
        Quantity og_quantity;
        Quantity rem_quantity;
        Side side;
        OrderType type;
        OrderStatus status;
        Time t;
        char symbol[16];

};

struct L3Data {
        std::vector<L3> bids; // highest to lowest with FIFO for same price
        std::vector<L3> asks; // lowest to highest with FIFO for same price
        Time t =0;

        std::string to_string(size_t per_side = 10) const;
};
}
