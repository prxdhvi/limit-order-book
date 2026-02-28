/**
 * orderbook_test.cpp
 * Comprehensive unit tests for the meow order book engine.
 *
 * Build (from the directory containing your source files):
 *   g++ -std=c++17 -O2 -Wall -I. \
 *       orderbook_test.cpp \
 *       orderbook.cpp orderpool.cpp order.cpp \
 *       price_level.cpp market_data.cpp types.cpp \
 *       -lgtest -lgtest_main -pthread \
 *       -o orderbook_test
 *   ./orderbook_test
 *
 * Or with CMake (add to CMakeLists.txt):
 *   find_package(GTest REQUIRED)
 *   add_executable(orderbook_test orderbook_test.cpp <sources>)
 *   target_link_libraries(orderbook_test GTest::GTest GTest::Main pthread)
 */

#include "final.hpp"   // pulls in all headers
#include <gtest/gtest.h>
#include <vector>
#include <string>

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

using namespace meow;

/// Convert a human-readable price (e.g. 10.50) to the internal fixed-point repr.
static constexpr Price px(double p) {
    return static_cast<Price>(p * SCALE_PRICE + 0.5);
}

// ─────────────────────────────────────────────────────────────────────────────
// Fixture
// ─────────────────────────────────────────────────────────────────────────────

struct BookTest : ::testing::Test {
    OrderBook book{"TEST", 1024};

    std::vector<Trade>    trades;
    std::vector<L1Data>   l1_updates;

    void SetUp() override {
        book.on_trade([this](const Trade& t) { trades.push_back(t); });
        book.on_l1_update([this](const L1Data& d) { l1_updates.push_back(d); });
    }

    void clear_events() {
        trades.clear();
        l1_updates.clear();
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// 1. OrderPool
// ─────────────────────────────────────────────────────────────────────────────

TEST(OrderPoolTest, CapacityAndInitialAvailability) {
    OrderPool pool(8);
    EXPECT_EQ(pool.capacity(), 8u);
    EXPECT_EQ(pool.available(), 8u);
}

TEST(OrderPoolTest, AllocAndFree) {
    OrderPool pool(4);
    Order* o = pool.alloc(1, px(10), 100u, Side::Buy, OrderType::Limit, "SYM", 0u);
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(pool.available(), 3u);

    pool.free(o);
    EXPECT_EQ(pool.available(), 4u);
}

TEST(OrderPoolTest, ExhaustPool) {
    OrderPool pool(2);
    Order* a = pool.alloc(1, px(1), 1u, Side::Buy, OrderType::Limit, "X", 0u);
    Order* b = pool.alloc(2, px(1), 1u, Side::Buy, OrderType::Limit, "X", 0u);
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(pool.available(), 0u);

    Order* c = pool.alloc(3, px(1), 1u, Side::Buy, OrderType::Limit, "X", 0u);
    EXPECT_EQ(c, nullptr);  // pool exhausted

    pool.free(a);
    Order* d = pool.alloc(4, px(1), 1u, Side::Buy, OrderType::Limit, "X", 0u);
    EXPECT_NE(d, nullptr);  // recycled slot
}

// ─────────────────────────────────────────────────────────────────────────────
// 2. PriceLevel
// ─────────────────────────────────────────────────────────────────────────────

struct PriceLevelTest : ::testing::Test {
    // We need live Order objects; use a small pool.
    OrderPool pool{16};
    PriceLevel lvl{px(100)};

    Order* make(OrderId id, Quantity q = 10) {
        return pool.alloc(id, px(100), q, Side::Buy, OrderType::Limit, "SYM", 0u);
    }
};

TEST_F(PriceLevelTest, EmptyOnCreation) {
    EXPECT_TRUE(lvl.empty());
    EXPECT_EQ(lvl.total_quantity(), 0u);
    EXPECT_EQ(lvl.orders(), 0u);
    EXPECT_EQ(lvl.price(), px(100));
}

TEST_F(PriceLevelTest, PushBackAndFront) {
    Order* a = make(1, 50);
    Order* b = make(2, 30);
    lvl.push_back(a);
    lvl.push_back(b);

    EXPECT_EQ(lvl.orders(), 2u);
    EXPECT_EQ(lvl.total_quantity(), 80u);
    EXPECT_EQ(lvl.front(), a);
    EXPECT_EQ(lvl.back(), b);
}

TEST_F(PriceLevelTest, Remove) {
    Order* a = make(1, 50);
    Order* b = make(2, 30);
    Order* c = make(3, 20);
    lvl.push_back(a);
    lvl.push_back(b);
    lvl.push_back(c);

    lvl.remove(b); // remove middle
    EXPECT_EQ(lvl.orders(), 2u);
    EXPECT_EQ(lvl.total_quantity(), 70u);
    EXPECT_EQ(lvl.front(), a);
    EXPECT_EQ(lvl.back(), c);
}

TEST_F(PriceLevelTest, PopFront) {
    Order* a = make(1, 50);
    Order* b = make(2, 30);
    lvl.push_back(a);
    lvl.push_back(b);

    Order* popped = lvl.pop_front();
    EXPECT_EQ(popped, a);
    EXPECT_EQ(lvl.front(), b);
    EXPECT_EQ(lvl.orders(), 1u);
}

TEST_F(PriceLevelTest, FillReducesTotalQuantity) {
    Order* a = make(1, 100);
    lvl.push_back(a);
    lvl.fill(40);
    EXPECT_EQ(lvl.total_quantity(), 60u);
}

TEST_F(PriceLevelTest, ForEach) {
    Order* a = make(1, 10);
    Order* b = make(2, 20);
    lvl.push_back(a);
    lvl.push_back(b);

    std::vector<OrderId> ids;
    lvl.for_each([&](const Order* o) { ids.push_back(o->id); });
    ASSERT_EQ(ids.size(), 2u);
    EXPECT_EQ(ids[0], 1u);
    EXPECT_EQ(ids[1], 2u);
}

// ─────────────────────────────────────────────────────────────────────────────
// 3. Basic Submit / Resting
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, SubmitLimitBidRests) {
    OrderId id = book.submit(px(100), 50, Side::Buy);
    EXPECT_NE(id, INVALID_ID);
    EXPECT_EQ(book.bid_levels(), 1u);
    EXPECT_EQ(book.ask_levels(), 0u);
    EXPECT_EQ(book.total_bids(), 50u);
    EXPECT_EQ(book.total_asks(), 0u);
    EXPECT_EQ(book.current_order_count(), 1u);
}

TEST_F(BookTest, SubmitLimitAskRests) {
    OrderId id = book.submit(px(100), 50, Side::Sell);
    EXPECT_NE(id, INVALID_ID);
    EXPECT_EQ(book.ask_levels(), 1u);
    EXPECT_EQ(book.bid_levels(), 0u);
    EXPECT_EQ(book.total_asks(), 50u);
}

TEST_F(BookTest, ZeroQuantityReturnsInvalid) {
    OrderId id = book.submit(px(100), 0, Side::Buy);
    EXPECT_EQ(id, INVALID_ID);
}

TEST_F(BookTest, NonPositivePriceForLimitReturnsInvalid) {
    EXPECT_EQ(book.submit(0, 10, Side::Buy), INVALID_ID);
    EXPECT_EQ(book.submit(-1, 10, Side::Buy), INVALID_ID);
}

TEST_F(BookTest, FindOrderAfterSubmit) {
    OrderId id = book.submit(px(99), 10, Side::Buy);
    const Order* o = book.find(id);
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(o->price, px(99));
    EXPECT_EQ(o->rem_quantity, 10u);
    EXPECT_EQ(o->side, Side::Buy);
}

TEST_F(BookTest, FindUnknownIdReturnsNull) {
    EXPECT_EQ(book.find(9999), nullptr);
}

TEST_F(BookTest, SequenceIncreasesOnEachSubmit) {
    uint64_t s0 = book.sequence();
    book.submit(px(100), 10, Side::Buy);
    EXPECT_GT(book.sequence(), s0);
    uint64_t s1 = book.sequence();
    book.submit(px(101), 10, Side::Sell);
    EXPECT_GT(book.sequence(), s1);
}

// ─────────────────────────────────────────────────────────────────────────────
// 4. Matching – Limit vs Limit
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, FullMatchLimitVsLimit) {
    book.submit(px(100), 50, Side::Buy);   // rests
    book.submit(px(100), 50, Side::Sell);  // aggresses and fills

    EXPECT_EQ(book.trade_count(), 1u);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].price, px(100));
    EXPECT_EQ(trades[0].quantity, 50u);

    EXPECT_EQ(book.bid_levels(), 0u);
    EXPECT_EQ(book.ask_levels(), 0u);
    EXPECT_EQ(book.total_bids(), 0u);
    EXPECT_EQ(book.total_asks(), 0u);
    EXPECT_EQ(book.current_order_count(), 0u);
}

TEST_F(BookTest, PartialMatchAggressive) {
    book.submit(px(100), 30, Side::Buy);   // rests
    OrderId sell_id = book.submit(px(100), 50, Side::Sell);  // partially fills

    EXPECT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].quantity, 30u);

    // sell remainder should rest
    EXPECT_EQ(book.ask_levels(), 1u);
    EXPECT_EQ(book.total_asks(), 20u);
    EXPECT_EQ(book.bid_levels(), 0u);

    const Order* o = book.find(sell_id);
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(o->rem_quantity, 20u);
    EXPECT_EQ(o->status, OrderStatus::PartiallyFilled);
}

TEST_F(BookTest, PartialMatchPassive) {
    // Passive order partially consumed, remains in book
    OrderId bid_id = book.submit(px(100), 100, Side::Buy);
    book.submit(px(100), 40, Side::Sell);

    EXPECT_EQ(trades[0].quantity, 40u);
    EXPECT_EQ(book.total_bids(), 60u);

    const Order* o = book.find(bid_id);
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(o->rem_quantity, 60u);
}

TEST_F(BookTest, PricePriority_BestBidMatchesFirst) {
    book.submit(px(99),  50, Side::Buy);
    book.submit(px(100), 50, Side::Buy);  // better price

    book.submit(px(99), 50, Side::Sell);  // should fill at 100 (best bid)

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].price, px(100));
    EXPECT_EQ(book.total_bids(), 50u);  // px(99) level remains
}

TEST_F(BookTest, PricePriority_BestAskMatchesFirst) {
    book.submit(px(101), 50, Side::Sell);
    book.submit(px(100), 50, Side::Sell);  // better ask

    book.submit(px(101), 50, Side::Buy);   // should fill at 100

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].price, px(100));
    EXPECT_EQ(book.total_asks(), 50u);  // px(101) remains
}

TEST_F(BookTest, TimePriority_FIFOAtSamePrice) {
    OrderId first  = book.submit(px(100), 10, Side::Buy);
    OrderId second = book.submit(px(100), 10, Side::Buy);

    // Sell 10 — should fill the first-in bid
    book.submit(px(100), 10, Side::Sell);

    EXPECT_EQ(book.find(first), nullptr);   // fully filled, retired
    EXPECT_NE(book.find(second), nullptr);  // still resting
}

TEST_F(BookTest, MultiLevelMatch) {
    book.submit(px(102), 20, Side::Buy);
    book.submit(px(101), 30, Side::Buy);
    book.submit(px(100), 50, Side::Buy);

    // Sell sweeps all three levels
    book.submit(px(100), 100, Side::Sell);

    EXPECT_EQ(trades.size(), 3u);
    EXPECT_EQ(book.bid_levels(), 0u);
    EXPECT_EQ(book.total_bids(), 0u);
}

TEST_F(BookTest, SellBelowBestBidDoesNotMatch) {
    book.submit(px(100), 50, Side::Buy);
    // Sell limit above best bid — should not match, should rest
    book.submit(px(101), 50, Side::Sell);

    EXPECT_EQ(trades.size(), 0u);
    EXPECT_EQ(book.bid_levels(), 1u);
    EXPECT_EQ(book.ask_levels(), 1u);
}

// ─────────────────────────────────────────────────────────────────────────────
// 5. Market Orders
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, MarketOrderFullyFilled) {
    book.submit(px(100), 50, Side::Buy);   // passive resting ask
    // Note: for a market sell, there must be bids
    book.submit(px(200), 50, Side::Sell, OrderType::Market);

    EXPECT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].quantity, 50u);
    EXPECT_EQ(book.ask_levels(), 0u);
    EXPECT_EQ(book.bid_levels(), 0u);
}

TEST_F(BookTest, MarketOrderNoLiquidityLeftover) {
    // Market orders with no opposing liquidity should NOT rest in book
    OrderId id = book.submit(0, 50, Side::Buy, OrderType::Market);
    // Returns INVALID since price <= 0 and it's a market order; let's submit on sell side
    // Actually market orders pass price validation (type != Market check is inverted - let's verify)
    // From source: if(type != OrderType::Market && p <=0) return INVALID_ID;
    // So Market orders skip price check; we need to use a valid price value (but it won't be used)
    id = book.submit(px(1), 50, Side::Sell, OrderType::Market);
    EXPECT_NE(id, INVALID_ID);  // accepted
    // No bids exist, so it should be cancelled (not resting)
    EXPECT_EQ(book.ask_levels(), 0u);
    EXPECT_EQ(trades.size(), 0u);
}

TEST_F(BookTest, MarketOrderSweepsMultipleLevels) {
    book.submit(px(100), 10, Side::Sell);
    book.submit(px(101), 10, Side::Sell);
    book.submit(px(102), 10, Side::Sell);

    book.submit(px(1), 30, Side::Buy, OrderType::Market);

    EXPECT_EQ(trades.size(), 3u);
    EXPECT_EQ(book.ask_levels(), 0u);
}

// ─────────────────────────────────────────────────────────────────────────────
// 6. IOC Orders
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, IOC_FullyFilledIsRetired) {
    book.submit(px(100), 50, Side::Sell);
    OrderId id = book.submit(px(100), 50, Side::Buy, OrderType::IOC);

    EXPECT_EQ(trades.size(), 1u);
    EXPECT_EQ(book.find(id), nullptr);  // filled, retired
    EXPECT_EQ(book.bid_levels(), 0u);
}

TEST_F(BookTest, IOC_PartialFillCancelsRemainder) {
    book.submit(px(100), 20, Side::Sell);
    OrderId id = book.submit(px(100), 50, Side::Buy, OrderType::IOC);

    EXPECT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].quantity, 20u);
    // remainder (30) should NOT rest
    EXPECT_EQ(book.bid_levels(), 0u);
    EXPECT_EQ(book.find(id), nullptr);
}

TEST_F(BookTest, IOC_NoFillCancels) {
    // No asks in book
    OrderId id = book.submit(px(100), 50, Side::Buy, OrderType::IOC);
    EXPECT_NE(id, INVALID_ID);  // submitted OK
    EXPECT_EQ(trades.size(), 0u);
    EXPECT_EQ(book.bid_levels(), 0u);  // not resting
}

// ─────────────────────────────────────────────────────────────────────────────
// 7. FOK Orders
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, FOK_FilledWhenLiquiditySufficient) {
    book.submit(px(100), 50, Side::Sell);
    book.submit(px(100), 50, Side::Sell);  // total 100 @ 100

    OrderId id = book.submit(px(100), 80, Side::Buy, OrderType::FOK);
    EXPECT_NE(id, INVALID_ID);
    EXPECT_GT(trades.size(), 0u);
    // Check total filled = 80
    Quantity total_traded = 0;
    for (const auto& t : trades) total_traded += t.quantity;
    EXPECT_EQ(total_traded, 80u);
}

TEST_F(BookTest, FOK_RejectedWhenInsufficientLiquidity) {
    book.submit(px(100), 30, Side::Sell);  // only 30, need 50
    OrderId id = book.submit(px(100), 50, Side::Buy, OrderType::FOK);

    EXPECT_EQ(id, INVALID_ID);   // rejected
    EXPECT_EQ(trades.size(), 0u); // no partial fills
    EXPECT_EQ(book.ask_levels(), 1u); // passive order untouched
    EXPECT_EQ(book.total_asks(), 30u);
}

TEST_F(BookTest, FOK_RejectedWhenNoPriceCross) {
    book.submit(px(99), 100, Side::Sell);
    // FOK buy at 98 — cannot cross at 99
    OrderId id = book.submit(px(98), 50, Side::Buy, OrderType::FOK);
    EXPECT_EQ(id, INVALID_ID);
    EXPECT_EQ(trades.size(), 0u);
}

// ─────────────────────────────────────────────────────────────────────────────
// 8. Cancel
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, CancelRestingOrder) {
    OrderId id = book.submit(px(100), 50, Side::Buy);
    EXPECT_TRUE(book.cancel(id));

    EXPECT_EQ(book.bid_levels(), 0u);
    EXPECT_EQ(book.total_bids(), 0u);
    EXPECT_EQ(book.find(id), nullptr);
    EXPECT_EQ(book.current_order_count(), 0u);
}

TEST_F(BookTest, CancelNonExistentReturnsFalse) {
    EXPECT_FALSE(book.cancel(99999));
}

TEST_F(BookTest, CancelAlreadyFilledReturnsFalse) {
    book.submit(px(100), 50, Side::Sell);
    OrderId id = book.submit(px(100), 50, Side::Buy);  // fills immediately, retired
    // id no longer in index
    EXPECT_FALSE(book.cancel(id));
}

TEST_F(BookTest, CancelTriggersL1Update) {
    size_t before = l1_updates.size();
    OrderId id = book.submit(px(100), 50, Side::Buy);
    book.cancel(id);
    EXPECT_GT(l1_updates.size(), before);
}

TEST_F(BookTest, CancelMiddleOfLevel) {
    OrderId a = book.submit(px(100), 10, Side::Buy);
    OrderId b = book.submit(px(100), 20, Side::Buy);
    OrderId c = book.submit(px(100), 30, Side::Buy);

    EXPECT_TRUE(book.cancel(b));
    EXPECT_EQ(book.total_bids(), 40u);  // 10 + 30
    EXPECT_EQ(book.bid_levels(), 1u);

    // a and c should still fill in order
    book.submit(px(100), 40, Side::Sell);
    EXPECT_EQ(book.bid_levels(), 0u);
}

// ─────────────────────────────────────────────────────────────────────────────
// 9. Modify
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, ModifyQuantityDownSamePrice) {
    OrderId id = book.submit(px(100), 100, Side::Buy);
    OrderId ret = book.modify(id, px(100), 60);
    EXPECT_EQ(ret, id);
    EXPECT_EQ(book.total_bids(), 60u);
    const Order* o = book.find(id);
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(o->rem_quantity, 60u);
}

TEST_F(BookTest, ModifyPriceCancel_Resubmit) {
    OrderId id = book.submit(px(100), 50, Side::Buy);
    OrderId new_id = book.modify(id, px(105), 50);

    // Original id gone, new order at new price
    EXPECT_EQ(book.find(id), nullptr);
    EXPECT_NE(new_id, INVALID_ID);
    EXPECT_EQ(book.bid_levels(), 1u);
    const Order* o = book.find(new_id);
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(o->price, px(105));
}

TEST_F(BookTest, ModifyNonExistentReturnsInvalid) {
    EXPECT_EQ(book.modify(9999, px(100), 50), INVALID_ID);
}

TEST_F(BookTest, ModifyQuantityUpSamePriceCausesResubmit) {
    // Increasing qty at same price requires cancel + re-submit (loses priority)
    OrderId a = book.submit(px(100), 50, Side::Buy);
    OrderId b = book.submit(px(100), 50, Side::Buy);  // b is second

    book.modify(a, px(100), 100);  // increase — cancel & re-submit, loses priority

    // Now sell 50 — should fill b first (a is now at back of queue)
    book.submit(px(100), 50, Side::Sell);
    EXPECT_EQ(book.find(b), nullptr);   // b filled
}

// ─────────────────────────────────────────────────────────────────────────────
// 10. L1 / L2 / L3 Market Data
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, L1Empty) {
    L1Data d = book.l1();
    EXPECT_FALSE(d.has_bid());
    EXPECT_FALSE(d.has_ask());
    EXPECT_FALSE(d.has_both());
    EXPECT_EQ(d.spread(), INVALID_PRICE);
    EXPECT_EQ(d.mid(), INVALID_PRICE);
}

TEST_F(BookTest, L1WithBidAndAsk) {
    book.submit(px(100), 20, Side::Buy);
    book.submit(px(101), 30, Side::Sell);

    L1Data d = book.l1();
    EXPECT_TRUE(d.has_both());
    EXPECT_EQ(d.bid_price, px(100));
    EXPECT_EQ(d.bid_quantity, 20u);
    EXPECT_EQ(d.ask_price, px(101));
    EXPECT_EQ(d.ask_quantity, 30u);
    EXPECT_EQ(d.spread(), px(1));
    EXPECT_EQ(d.mid(), (px(100) + px(101)) / 2);
}

TEST_F(BookTest, L1CallbackFiredOnSubmit) {
    book.submit(px(100), 10, Side::Buy);
    EXPECT_GE(l1_updates.size(), 1u);
    EXPECT_EQ(l1_updates.back().bid_price, px(100));
}

TEST_F(BookTest, L2Depth) {
    book.submit(px(100), 10, Side::Buy);
    book.submit(px(99),  20, Side::Buy);
    book.submit(px(101), 15, Side::Sell);
    book.submit(px(102), 25, Side::Sell);

    L2Data d = book.l2(5);
    ASSERT_EQ(d.bids.size(), 2u);
    ASSERT_EQ(d.asks.size(), 2u);

    // Bids: highest first
    EXPECT_EQ(d.bids[0].price, px(100));
    EXPECT_EQ(d.bids[1].price, px(99));

    // Asks: lowest first
    EXPECT_EQ(d.asks[0].price, px(101));
    EXPECT_EQ(d.asks[1].price, px(102));
}

TEST_F(BookTest, L2DepthLimits) {
    for (int i = 1; i <= 10; ++i)
        book.submit(px(100 - i), 10, Side::Buy);

    L2Data d = book.l2(3);
    EXPECT_EQ(d.bids.size(), 3u);
}

TEST_F(BookTest, L3ContainsAllOrders) {
    OrderId a = book.submit(px(100), 10, Side::Buy);
    OrderId b = book.submit(px(100), 20, Side::Buy);
    OrderId c = book.submit(px(101), 15, Side::Sell);

    L3Data d = book.l3();
    EXPECT_EQ(d.bids.size(), 2u);
    EXPECT_EQ(d.asks.size(), 1u);

    // FIFO order within level
    EXPECT_EQ(d.bids[0].order_id, a);
    EXPECT_EQ(d.bids[1].order_id, b);
    EXPECT_EQ(d.asks[0].order_id, c);
}

TEST_F(BookTest, L1ToStringDoesNotCrash) {
    book.submit(px(100), 10, Side::Buy);
    book.submit(px(101), 20, Side::Sell);
    std::string s = book.l1().to_string();
    EXPECT_FALSE(s.empty());
}

TEST_F(BookTest, L2ToStringDoesNotCrash) {
    book.submit(px(100), 10, Side::Buy);
    std::string s = book.l2(5).to_string();
    EXPECT_FALSE(s.empty());
}

TEST_F(BookTest, L3ToStringDoesNotCrash) {
    book.submit(px(100), 10, Side::Buy);
    std::string s = book.l3().to_string();
    EXPECT_FALSE(s.empty());
}

// ─────────────────────────────────────────────────────────────────────────────
// 11. Reset
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, ResetClearsBook) {
    book.submit(px(100), 50, Side::Buy);
    book.submit(px(101), 50, Side::Sell);
    book.reset();

    EXPECT_EQ(book.bid_levels(), 0u);
    EXPECT_EQ(book.ask_levels(), 0u);
    EXPECT_EQ(book.total_bids(), 0u);
    EXPECT_EQ(book.total_asks(), 0u);
    EXPECT_EQ(book.current_order_count(), 0u);
}

TEST_F(BookTest, ResetThenReuse) {
    book.submit(px(100), 50, Side::Buy);
    book.reset();

    OrderId id = book.submit(px(105), 20, Side::Sell);
    EXPECT_NE(id, INVALID_ID);
    EXPECT_EQ(book.ask_levels(), 1u);
}

// ─────────────────────────────────────────────────────────────────────────────
// 12. Order Object
// ─────────────────────────────────────────────────────────────────────────────

TEST(OrderTest, IsValidAndFulfilled) {
    Order o(1, px(100), 50, Side::Buy, OrderType::Limit, "SYM", 0);
    EXPECT_TRUE(o.is_valid());
    EXPECT_FALSE(o.is_fulfilled());
    EXPECT_EQ(o.filled(), 0u);

    o.rem_quantity = 0;
    EXPECT_TRUE(o.is_fulfilled());
    EXPECT_EQ(o.filled(), 50u);
}

TEST(OrderTest, IsValidOnlyForNewAndPartial) {
    Order o(1, px(100), 50, Side::Buy, OrderType::Limit, "SYM", 0);
    EXPECT_TRUE(o.is_valid());

    o.status = OrderStatus::PartiallyFilled;
    EXPECT_TRUE(o.is_valid());

    o.status = OrderStatus::Filled;
    EXPECT_FALSE(o.is_valid());

    o.status = OrderStatus::Cancelled;
    EXPECT_FALSE(o.is_valid());

    o.status = OrderStatus::Rejected;
    EXPECT_FALSE(o.is_valid());
}

TEST(OrderTest, SymbolCopied) {
    Order o(1, px(100), 10, Side::Sell, OrderType::Limit, "AAPL", 0);
    EXPECT_STREQ(o.symbol, "AAPL");
}

TEST(OrderTest, SymbolTruncatedAt15) {
    Order o(1, px(100), 10, Side::Sell, OrderType::Limit, "ABCDEFGHIJKLMNOPQ", 0);
    EXPECT_EQ(std::string(o.symbol).size(), 15u);
    EXPECT_EQ(o.symbol[15], '\0');
}

TEST(OrderTest, ToStringDoesNotCrash) {
    Order o(42, px(100), 25, Side::Buy, OrderType::Limit, "TEST", 5);
    EXPECT_FALSE(o.to_string().empty());
}

TEST(TradeTest, ToStringDoesNotCrash) {
    Trade t{1, 2, px(100), 50, Side::Buy, 7};
    EXPECT_FALSE(t.to_string().empty());
}

// ─────────────────────────────────────────────────────────────────────────────
// 13. Types helpers
// ─────────────────────────────────────────────────────────────────────────────

TEST(TypesTest, SideTypeStrings) {
    EXPECT_STREQ(side_type(Side::Buy),  "BUY");
    EXPECT_STREQ(side_type(Side::Sell), "SELL");
}

TEST(TypesTest, StatusTypeStrings) {
    EXPECT_STREQ(status_type(OrderStatus::New),             "New");
    EXPECT_STREQ(status_type(OrderStatus::PartiallyFilled), "PartiallyFilled");
    EXPECT_STREQ(status_type(OrderStatus::Filled),          "Filled");
    EXPECT_STREQ(status_type(OrderStatus::Cancelled),       "Cancelled");
    EXPECT_STREQ(status_type(OrderStatus::Rejected),        "Rejected");
}

// ─────────────────────────────────────────────────────────────────────────────
// 14. Callbacks
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, TradeCallbackCorrectFields) {
    OrderId bid_id  = book.submit(px(100), 50, Side::Buy);
    OrderId sell_id = book.submit(px(100), 50, Side::Sell);

    ASSERT_EQ(trades.size(), 1u);
    const Trade& t = trades[0];
    EXPECT_EQ(t.passive_id,    bid_id);
    EXPECT_EQ(t.aggressive_id, sell_id);
    EXPECT_EQ(t.price,         px(100));
    EXPECT_EQ(t.quantity,      50u);
    EXPECT_EQ(t.aggressive_side, Side::Sell);
}

TEST_F(BookTest, MultipleTradesPerSubmit) {
    book.submit(px(100), 10, Side::Sell);
    book.submit(px(100), 10, Side::Sell);
    book.submit(px(100), 10, Side::Sell);

    book.submit(px(100), 30, Side::Buy);  // sweeps 3 resting orders

    EXPECT_EQ(trades.size(), 3u);
    for (const auto& t : trades) {
        EXPECT_EQ(t.quantity, 10u);
        EXPECT_EQ(t.price, px(100));
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// 15. Edge Cases & Stress
// ─────────────────────────────────────────────────────────────────────────────

TEST_F(BookTest, SequenceMonotonicallyIncreases) {
    uint64_t prev = book.sequence();
    for (int i = 0; i < 100; ++i) {
        book.submit(px(100 + i), 1, Side::Buy);
        EXPECT_GT(book.sequence(), prev);
        prev = book.sequence();
    }
}

TEST_F(BookTest, ManyOrdersManyLevels) {
    for (int i = 1; i <= 50; ++i)
        book.submit(px(i), 100, Side::Buy);
    for (int i = 51; i <= 100; ++i)
        book.submit(px(i), 100, Side::Sell);

    EXPECT_EQ(book.bid_levels(), 50u);
    EXPECT_EQ(book.ask_levels(), 50u);
}

TEST_F(BookTest, PoolExhaustedReturnsInvalid) {
    OrderBook small_book("X", 3);  // only 3 slots

    small_book.submit(px(100), 1, Side::Buy);
    small_book.submit(px(101), 1, Side::Buy);
    small_book.submit(px(102), 1, Side::Buy);

    OrderId id = small_book.submit(px(103), 1, Side::Buy);
    EXPECT_EQ(id, INVALID_ID);
}

TEST_F(BookTest, SymbolStoredCorrectly) {
    EXPECT_EQ(book.symbol(), "TEST");
}

TEST_F(BookTest, CustomOrderIdPreserved) {
    OrderId custom = 12345;
    OrderId returned = book.submit(px(100), 10, Side::Buy, OrderType::Limit, custom);
    EXPECT_EQ(returned, custom);
    const Order* o = book.find(custom);
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(o->id, custom);
}

TEST_F(BookTest, CrossedBookDoesNotOccur) {
    // After a match, bid should never exceed ask
    book.submit(px(100), 50, Side::Buy);
    book.submit(px(99),  50, Side::Sell);  // crosses — full fill expected

    L1Data d = book.l1();
    // If both sides remain (shouldn't happen), bid < ask
    if (d.has_both()) {
        EXPECT_LT(d.bid_price, d.ask_price);
    }
}

TEST_F(BookTest, LargeSweepMaintainsTradeCount) {
    for (int i = 0; i < 20; ++i)
        book.submit(px(100), 5, Side::Sell);

    book.submit(px(100), 100, Side::Buy);

    EXPECT_EQ(book.trade_count(), 20u);
    EXPECT_EQ(trades.size(), 20u);

    Quantity total = 0;
    for (const auto& t : trades) total += t.quantity;
    EXPECT_EQ(total, 100u);
}

TEST_F(BookTest, ModifyDownToZeroIsIgnored) {
    // Modify to qty=0 → not a valid downward modification (q_ > 0 guard)
    // Implementation: q_==0 falls through to cancel + submit(0), which returns INVALID_ID
    OrderId id = book.submit(px(100), 50, Side::Buy);
    OrderId ret = book.modify(id, px(100), 0);
    // Behaviour: falls into cancel + submit(0) path; submit returns INVALID_ID
    EXPECT_EQ(ret, INVALID_ID);
}

// ─────────────────────────────────────────────────────────────────────────────
// Main
// ─────────────────────────────────────────────────────────────────────────────

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
