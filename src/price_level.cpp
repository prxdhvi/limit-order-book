#include "price_level.hpp"
#include "order.hpp"
#include "types.hpp"
#include <cstdint>

namespace meow {

PriceLevel::PriceLevel(Price p) noexcept
        : price_(p),head_(nullptr),tail_(nullptr), total_quantity_(0), orders_(0)
{}

void PriceLevel::push_back(Order* o) noexcept {
        o->prev_level = tail_;
        o->next_level = nullptr;
        if(tail_) tail_->next_level =o;
        else head_=o;
        tail_ = o;
        total_quantity_ += o->rem_quantity;
        orders_ +=1;
}

void PriceLevel::remove(Order* o) noexcept {
        if(o->prev_level) o->prev_level->next_level = o->next_level;
        else head_ = o->next_level;
        if(o->next_level) o->next_level->prev_level = o->prev_level;
        else tail_ = o->prev_level;
        o->prev_level = o->next_level = nullptr;
        total_quantity_ -= o->rem_quantity;
        orders_--;
}

Order* PriceLevel::pop_front() noexcept {
        Order* o = head_;
        if(!o) return nullptr;
        head_ = o->next_level;
        if(head_) head_->prev_level = nullptr;
        else tail_ = nullptr;
        o->prev_level = o->next_level = nullptr;
        orders_--;
        return o;
}

void PriceLevel::fill(Quantity q) noexcept {
        total_quantity_ -= q;
}

Price PriceLevel::price() const noexcept {return price_;}
bool PriceLevel::empty() const noexcept {return head_ == nullptr;}
Quantity PriceLevel::total_quantity() const noexcept {return total_quantity_;}
uint32_t PriceLevel::orders() const noexcept {return orders_;}
Order* PriceLevel::front() const noexcept { return head_;}
Order* PriceLevel::back() const noexcept {return tail_;}

}
