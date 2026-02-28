#pragma once

#include "types.hpp"
#include "order.hpp"
#include "orderpool.hpp"
#include "price_level.hpp"
#include "market_data.hpp"

#include <map>
#include <unordered_map>
#include <functional>
#include <string>
#include <memory>

namespace meow {

using NotifyTrade = std::function<void(const Trade&)>;
using NotifyL1Update = std::function<void(const L1Data&)>;

// Order-Book
// Supported Order Types: Limit/GTC, Market, IOC, FOK
// Matching: price-time priority (FIFO for same price)

class OrderBook {
public:
        explicit OrderBook(std::string symbol, size_t pool_capacity = OrderPool::DEFAULT_CAPACITY);

        // Non-Copyable/Non-Movable because we have raw pointers into pool slab
        OrderBook(const OrderBook&) = delete;
        OrderBook& operator=(const OrderBook&) = delete;

        void on_trade(NotifyTrade notify);
        void on_l1_update(NotifyL1Update notify);

        //Order Entry:
        OrderId submit(Price price, Quantity q, Side side, OrderType type = OrderType::Limit, OrderId id = 0);
        bool cancel(OrderId id);
        OrderId modify(OrderId id, Price price_, Quantity q_);
        
        // Market L1/L2/L3 snapshots
        L1Data l1() const noexcept;
        L2Data l2(size_t depth = 10) const;
        L3Data l3() const;

        // Stats
        uint64_t sequence() const noexcept;
        uint64_t trade_count() const noexcept;
        Quantity total_bids() const  noexcept;
        Quantity total_asks() const noexcept;
        size_t bid_levels() const noexcept;
        size_t ask_levels() const noexcept;
        size_t current_order_count() const noexcept;
        const std::string& symbol() const noexcept;

        const Order* find(OrderId id) const noexcept;

        void reset() noexcept;
private:
        //Matching
        void match(Order* aggressive);

        template<typename M>
        void match_against(Order* aggressive, M& passive_map, Quantity& passive_count);

        bool can_fill(const Order* o) const noexcept;

        void rest(Order* o);
        void unrest(Order* o);
        PriceLevel* level(Order* o);
        void retire(Order* o);

        std::string symbol_;

        std::map<Price, std::unique_ptr<PriceLevel>,std::greater<Price>> bids_;
        std::map<Price, std::unique_ptr<PriceLevel>> asks_;

        std::unordered_map<OrderId, Order*> index_;

        OrderPool pool_;

        uint64_t seq_ =0;
        uint64_t trade_count_=0;
        Quantity total_bids_ = 0;
        Quantity total_asks_ = 0;
        OrderId next_id_ =0;

        NotifyTrade notify_trade;
        NotifyL1Update notify_l1;
        

};
}

