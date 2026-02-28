#include "order.hpp"
#include "types.hpp"
#include <cstring>
#include <string>

namespace meow {

Order::Order(OrderId id_, Price p_, Quantity qty_, Side s, OrderType type_, const char* symbol_, Time t_) 
        : id(id_), price(p_), og_quantity(qty_), rem_quantity(qty_), t(t_), side(s), type(type_) 
{
        std::strncpy(symbol, symbol_,15);
        symbol[15]= '\0';
}

bool Order::is_valid() const noexcept {
        return status == OrderStatus::New || status == OrderStatus::PartiallyFilled;
}

bool Order::is_fulfilled() const noexcept {
        return rem_quantity == 0;
}
Quantity Order::filled() const noexcept {
        return og_quantity - rem_quantity;
}

std::string Order::to_string() const {
        return std::string("[Order Id: ") + std::to_string(id) + " " + side_type(side) + " px=" +std::to_string(price/SCALE_PRICE) +'.'+ std::to_string(price % SCALE_PRICE)
                + " quantity=" + std::to_string(rem_quantity) + '/' + std::to_string(og_quantity) + " t=" + std::to_string(t)+ status_type(status) + ']';
}



std::string Trade::to_string() const {

        return std::string("[Trade ")  + side_type(aggressive_side) + " agg=" +std::to_string(aggressive_id) +" pass="+ std::to_string(passive_id) +" px=" +std::to_string(price/SCALE_PRICE) +'.'+ std::to_string(price % SCALE_PRICE)
                + " quantity=" + std::to_string(quantity) + " t=" + std::to_string(t)+  ']';
}
}
