#include "market_data.hpp"
#include "types.hpp"
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <string>

namespace meow {

bool L1Data::has_bid() const noexcept {return bid_price != INVALID_PRICE;}
bool L1Data::has_ask() const noexcept {return ask_price != INVALID_PRICE;}
bool L1Data::has_both() const noexcept {return has_bid()&& has_ask();}

Price L1Data::spread() const noexcept {
        return has_both() ? ask_price - bid_price : INVALID_PRICE;
}

Price L1Data::mid() const noexcept {
        return has_both() ? (bid_price + ask_price)/2 : INVALID_PRICE;
}

std::string L1Data::to_string() const {
        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "[L1 t=" << t << "] BID=";
        if(has_bid()) {
                ss << static_cast<double>(bid_price) / SCALE_PRICE << " x " << bid_quantity << " (" << bid_orders << " orders)";
        } else {
                ss << "--";
        }
        ss << "  ASK=";
        if(has_ask()) {
                ss << static_cast<double>(ask_price) / SCALE_PRICE << " x " << ask_quantity << " (" << ask_orders << " orders)";
        } else {
                ss << "--";
        }
        if(has_both()) {
                ss << " spread=" << static_cast<double>(spread()) / SCALE_PRICE;
        }

        return ss.str();
}

std::string L2Data::to_string(size_t depth) const {
    std::ostringstream ss;
    ss << "[L2 t=" << t << " depth=" << depth << "]\n";
    size_t rows = std::min(std::max(bids.size(), asks.size()), depth);
    ss << std::setw(18) << "BIDS" << "  |  " << "ASKS\n";
    ss << std::string(42, '-') << "\n";
    for (size_t i = 0; i < rows; ++i) {
        if (i < bids.size())
            ss << std::fixed << std::setprecision(2)
               << std::setw(8) << static_cast<double>(bids[i].price) / SCALE_PRICE 
               << " x " << std::setw(6) << bids[i].total_quantity;
        else
            ss << std::setw(18) << " ";
        ss << "  |  ";
        if (i < asks.size())
            ss << std::fixed << std::setprecision(2)
               << std::setw(8) << static_cast<double>(asks[i].price) / SCALE_PRICE 
               << " x " << std::setw(6) << asks[i].total_quantity;
        ss << "\n";
    }
    return ss.str();
}

std::string L3Data::to_string(size_t per_side) const {
    std::ostringstream ss;
    ss << "[L3 t=" << t << "]\n";
    auto dump = [&](const std::vector<L3>& entries, const char* label) {
        ss << "  " << label << " (" << entries.size() << " orders):\n";
        size_t limit = std::min(entries.size(), per_side);
        for (size_t i = 0; i < limit; ++i) {
            const L3& e = entries[i];
            ss << "    #" << std::setw(5) << e.order_id
               << "  px=" << std::fixed << std::setprecision(2)
               << std::setw(8) << static_cast<double>(e.price) / SCALE_PRICE
               << "  qty=" << std::setw(6) << e.rem_quantity
               << "/" << e.og_quantity
               << "  seq=" << e.t
               << "  " << status_type(e.status) << "\n";
        }
    };
    dump(bids, "BIDS");
    dump(asks, "ASKS");
    return ss.str();
}
}
