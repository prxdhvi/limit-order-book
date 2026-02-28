#pragma once

#include "order.hpp"
#include <cstdint>

namespace meow {

// PriceLevel
// Queue of all resting orders in the lob at a price tick

class PriceLevel {
public:
        explicit PriceLevel(Price p) noexcept;

        //They should be non-copyable since they are owned by the books price map
        PriceLevel(const PriceLevel&) = delete;
        PriceLevel& operator=(const PriceLevel&) = delete;

        // Operations
        void push_back(Order* o) noexcept;
        void remove(Order* o) noexcept;
        Order* pop_front() noexcept;
        void fill(Quantity q) noexcept;
        Price price() const noexcept;
        bool empty() const noexcept;
        Quantity total_quantity() const noexcept;
        uint32_t orders() const noexcept;
        Order* front() const noexcept;
        Order* back() const noexcept;

        template<typename F>
        void for_each(F&& f) const {
                for(Order* o = head_;o;o = o->next_level) { f(o);}
        }

private:
        Price price_;
        Order* head_;
        Order* tail_;
        Quantity total_quantity_;
        uint32_t orders_;

};
} 

