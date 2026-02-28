#include "types.hpp"

namespace meow {
const char* side_type(Side s) noexcept {
        return s == Side::Buy ? "BUY" : "SELL";
}

const char* status_type(OrderStatus s) noexcept {
        switch (s) {
                case OrderStatus::New: return "New";
                case OrderStatus::PartiallyFilled: return "PartiallyFilled";
                case OrderStatus::Filled: return "Filled";
                case OrderStatus::Cancelled: return "Cancelled";
                case OrderStatus::Rejected: return "Rejected";
        }
        return "???";
}
}
