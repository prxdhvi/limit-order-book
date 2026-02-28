#pragma once

#include "types.hpp"
#include <string>

namespace meow {

// Order:
// Using a doubly linked list

struct Order {
        OrderId id = INVALID_ID;
        Price price = 0;
        Quantity og_quantity = 0;
        Quantity rem_quantity = 0;
        Time t = 0;
        Side side = Side::Buy;
        OrderType type = OrderType::Limit;
        OrderStatus status = OrderStatus::New;
        char symbol[16] = {};

        // PriceLevel chain using doubly linked list
        Order* prev_level = nullptr;
        Order* next_level = nullptr;

        Order() = default;

        Order(OrderId id_, Price p_, Quantity qty_, Side s, OrderType type_, const char* symbol_, Time t_ = 0);

        bool is_valid() const noexcept;
        bool is_fulfilled() const  noexcept;
        Quantity filled() const noexcept;

        std::string to_string() const;

};

struct Trade {
        OrderId aggressive_id;
        OrderId passive_id;
        Price price;
        Quantity quantity;
        Side aggressive_side;
        Time t;

        std::string to_string() const;
};


}
