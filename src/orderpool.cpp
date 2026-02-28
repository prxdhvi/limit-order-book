#include "orderpool.hpp"
#include "order.hpp"
#include <cassert>

namespace meow {

OrderPool::OrderPool(size_t capacity) {
        slab_.resize(capacity);
        free_.reserve(capacity);

        for(size_t i =capacity;i>0;i--) {
                free_.push_back(i-1);
        }
}

void OrderPool::free(Order* o) {
        assert(o >= slab_.data() && o<slab_.data() + slab_.size());
        size_t index = static_cast<size_t>(o - slab_.data());
        o->~Order();
        free_.push_back(index);
}

size_t OrderPool::available() const noexcept { return free_.size();}
size_t OrderPool::capacity() const noexcept { return slab_.size();}
}
