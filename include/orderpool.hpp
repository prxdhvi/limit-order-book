#pragma once

#include "order.hpp"
#include <vector>
#include <cassert>


namespace meow {
// OrderPool
// Slab allocator for Orders
//
// Allocation is O(1) - get a free list index, place new into slab
// Deallocation is O(1) - call destructor, push index to free list

class OrderPool {
public:
        static constexpr size_t DEFAULT_CAPACITY = 1e5;

        explicit OrderPool(size_t capacity = DEFAULT_CAPACITY);

        template<typename... Args>
        Order* alloc(Args&&... args) {
                if(free_.empty()) return nullptr;
                size_t index = free_.back();
                free_.pop_back();
                Order* o = &slab_[index];
                new (o) Order(std::forward<Args>(args)...);
                return o;
        }

        void free(Order* o);

        size_t available() const noexcept;
        size_t capacity() const noexcept;

private:
        std::vector<Order> slab_;
        std::vector<size_t> free_;

};

}
