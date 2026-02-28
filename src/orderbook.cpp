#include "orderbook.hpp"
#include "market_data.hpp"
#include "order.hpp"
#include "price_level.hpp"
#include "types.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>

namespace meow {

OrderBook::OrderBook(std::string symbol, size_t pool_capacity) 
        : symbol_(std::move(symbol)), pool_(pool_capacity)
{}

void OrderBook::on_trade(NotifyTrade notify) {notify_trade = std::move(notify);}
void OrderBook::on_l1_update(NotifyL1Update notify) {notify_l1 = std::move(notify);}

OrderId OrderBook::submit(Price p, Quantity q, Side side, OrderType type, OrderId id) {
        if(q == 0) return INVALID_ID;
        if(type != OrderType::Market && p <=0) return INVALID_ID;

        ++seq_;
        
        if(id==0) id = ++next_id_;
        Order* o = pool_.alloc(id, p, q, side, type, symbol_.c_str(), seq_);
        if(!o) return INVALID_ID;

        index_[id] = o;

        if(type == OrderType::FOK && !can_fill(o)) {
                o->status = OrderStatus::Rejected;
                index_.erase(id);
                pool_.free(o);
                return INVALID_ID;
        }

        match(o);

        if(o->is_fulfilled()) {
                o->status = OrderStatus::Filled;
                retire(o);
        } else if(type == OrderType::Market || type == OrderType::IOC || type == OrderType::FOK) {
                o->status = OrderStatus::Cancelled;
                retire(o);
        } else {
                rest(o);
        }

        if(notify_l1) notify_l1(l1());
        return id;
}

bool OrderBook::cancel(OrderId id) {
        auto it = index_.find(id);
        if(it==index_.end()) return false;

        Order* o = it->second;
        if(!o->is_valid()) return false;

        unrest(o);
        o->status = OrderStatus::Cancelled;
        retire(o);
        ++seq_;
        if(notify_l1) notify_l1(l1());
        return true;
}

OrderId OrderBook::modify(OrderId id, Price p_, Quantity q_) {
        auto it = index_.find(id);
        if(it== index_.end()) return INVALID_ID;

        Order* o = it->second;
        if(!o->is_valid()) return INVALID_ID;

        Side side = o->side;
        OrderType type = o->type;

        if(p_ == o->price && q_ < o->rem_quantity && q_ > 0) {
                Quantity diff = o->rem_quantity - q_;
                level(o)->fill(diff);
                if(side==Side::Buy) total_bids_ -= diff;
                else total_asks_ -= diff;
                o->rem_quantity -= diff;
                o->og_quantity -= diff;
                ++seq_;
                if(notify_l1) notify_l1(l1());
                return id;
        }

        cancel(id);
        return submit(p_, q_, side, type);
}


L1Data OrderBook::l1() const noexcept{
        L1Data d;
        d.t = seq_;
        if(!bids_.empty()) {
                const PriceLevel& lvl = *bids_.begin()->second;
                d.bid_price = lvl.price();
                d.bid_quantity = lvl.total_quantity();
                d.bid_orders = lvl.orders();
        }
        if(!asks_.empty()) {
                const PriceLevel& lvl = *asks_.begin()->second;
                d.ask_price = lvl.price();
                d.ask_quantity = lvl.total_quantity();
                d.ask_orders = lvl.orders();
        }
        return d;

}

L2Data OrderBook::l2(size_t depth) const {
        L2Data d;
        d.t = seq_;
        for(auto it = bids_.begin();it!= bids_.end() && d.bids.size() < depth;it++) {
                d.bids.push_back({it->second->price(),it->second->total_quantity(),it->second->orders()});
        } for(auto it = asks_.begin();it!= asks_.end() && d.asks.size() < depth;it++) {
                d.asks.push_back({it->second->price(),it->second->total_quantity(),it->second->orders()});
        }

        return d;

}

L3Data OrderBook::l3() const {
    L3Data d;
    d.t = seq_;
    auto append = [&](auto& map_ref, auto& vec) {
        for (auto it = map_ref.begin(); it != map_ref.end(); ++it) {
            it->second->for_each([&](const Order* o) {
                L3 e{};
                e.order_id      = o->id;
                e.price         = o->price;
                e.rem_quantity = o->rem_quantity;
                e.og_quantity  = o->og_quantity;
                e.t           = o->t;
                e.side          = o->side;
                e.type          = o->type;
                e.status        = o->status;
                std::memcpy(e.symbol, o->symbol, 16);
                vec.push_back(e);
            });
        }
    };
    append(bids_, d.bids);
    append(asks_, d.asks);
    return d;
}


uint64_t OrderBook::sequence() const noexcept {return seq_;}
uint64_t OrderBook::trade_count() const noexcept {return trade_count_;}
Quantity OrderBook::total_bids() const noexcept {return total_bids_;}
Quantity OrderBook::total_asks() const noexcept {return total_asks_;}
size_t OrderBook::bid_levels() const noexcept {return bids_.size();}
size_t OrderBook::ask_levels() const noexcept {return asks_.size();}
size_t OrderBook::current_order_count() const noexcept {return index_.size();}
const std::string& OrderBook::symbol() const noexcept {return symbol_;}

const Order* OrderBook::find(OrderId id) const noexcept {
        auto it = index_.find(id);
        return (it == index_.end()) ? nullptr : it->second;
}

void OrderBook::reset() noexcept {
        bids_.clear();
        asks_.clear();
        for(auto& [id,o] : index_) {
                pool_.free(o);
        }
        index_.clear();
        total_asks_ =0;
        total_bids_ =0;
        ++seq_;
}

void OrderBook::match(Order* aggressive) {
        if(aggressive->side == Side::Buy) {
                match_against(aggressive, asks_, total_asks_);
        } else {
                match_against(aggressive, bids_, total_bids_);
        }
}

template<typename M>
void OrderBook::match_against(Order* aggressive, M& passive_map, Quantity& passive_count) {
        while(!passive_map.empty() && aggressive->rem_quantity > 0) {
                auto it = passive_map.begin();
                PriceLevel& lvl = *it->second;

                if(aggressive->type != OrderType::Market) {
                        if(aggressive->side == Side::Buy && lvl.price() > aggressive->price) break;
                        if(aggressive->side == Side::Sell && lvl.price() < aggressive->price) break;
                }

                while(!lvl.empty() && aggressive->rem_quantity > 0) {
                        Order* passive = lvl.front();
                        Quantity filled = std::min(aggressive->rem_quantity,passive->rem_quantity);

                        aggressive->rem_quantity -= filled;
                        passive->rem_quantity -= filled;
                        lvl.fill(filled);
                        passive_count -=filled;

                        aggressive->status = (aggressive->rem_quantity == 0) ? OrderStatus::Filled : OrderStatus::PartiallyFilled;
                        passive->status = (passive->rem_quantity == 0) ? OrderStatus::Filled : OrderStatus::PartiallyFilled;

                        Trade t{aggressive->id, passive->id, lvl.price(), filled, aggressive->side, seq_};
                        ++trade_count_;

                        if(notify_trade) notify_trade(t);

                        if(passive->rem_quantity == 0) {
                                lvl.remove(passive);
                                retire(passive);
                        }
                }

                if(lvl.empty()) passive_map.erase(it);
        }
}

bool OrderBook::can_fill(const Order* o) const noexcept {
        Quantity need = o->rem_quantity;
        if(o->side == Side::Buy) {
                for(auto& [p,lvl] : asks_) {
                        if(p > o->price) break;
                        if(need <= lvl->total_quantity()) return true;
                        need -=lvl->total_quantity();
                }
        } else {
                for(auto& [p,lvl] : bids_) {
                        if(p < o->price) break;
                        if(need <= lvl->total_quantity()) return true;
                        need -=lvl->total_quantity();
                }

        }
        return need == 0;
}

void OrderBook::rest(Order* o) {
        if(o->side == Side::Buy) {
                auto& lvl = bids_[o->price];
                if(!lvl) lvl = std::make_unique<PriceLevel>(o->price);
                lvl->push_back(o);
                total_bids_ += o->rem_quantity;
        } else {
                 auto& lvl = asks_[o->price];
                if(!lvl) lvl = std::make_unique<PriceLevel>(o->price);
                lvl->push_back(o);
                total_asks_ += o->rem_quantity;

        }
}

void OrderBook::unrest(Order* o) {
        if(o->side == Side::Buy) {
                auto it = bids_.find(o->price);
                if(it == bids_.end()) return;
                total_bids_ -= o->rem_quantity;
                it->second->remove(o);
                if(it->second->empty()) bids_.erase(it);
        } else {
                 auto it = asks_.find(o->price);
                if(it == asks_.end()) return;
                total_asks_ -= o->rem_quantity;
                it->second->remove(o);
                if(it->second->empty()) asks_.erase(it);

        }
}

PriceLevel* OrderBook:: level(Order* o) {
        if(o->side == Side::Buy) {
                auto it = bids_.find(o->price);
                return (it == bids_.end()) ? nullptr : it->second.get();
        } else {
                auto it = asks_.find(o->price);
                return (it == asks_.end()) ? nullptr : it->second.get();
        }
}

void OrderBook::retire(Order* o) {
        index_.erase(o->id);
        pool_.free(o);
}
}
