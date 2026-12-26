#include <catch2/catch_test_macros.hpp>

#include "shared_ptr.hpp"
#include "string.hpp"
#include "unordered_set.hpp"

#include <iterator>
#include <type_traits>
#include <utility>

// The compiler uses ricc::unordered_set<ricc::shared_ptr<EnvironmentFrame>>
// (evaluator.hpp, captured_environments) to keep captured scopes alive.

namespace {
struct Frame {
    static inline int alive = 0;
    Frame() { ++alive; }
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;
    ~Frame() { --alive; }
};
}  // namespace

TEST_CASE("unordered_set: shared_ptr keys keep their objects alive", "[unordered_set][compiler]") {
    Frame::alive = 0;
    {
        ricc::unordered_set<ricc::shared_ptr<Frame>> captured;
        auto frame = ricc::make_shared<Frame>();
        CHECK(captured.insert(frame).second);
        CHECK_FALSE(captured.insert(frame).second);   // same frame captured twice
        CHECK(captured.size() == 1);
        CHECK(frame.use_count() == 2);

        frame.reset();
        CHECK(Frame::alive == 1);   // the set still owns it

        for (int i = 0; i < 100; ++i) captured.insert(ricc::make_shared<Frame>());
        CHECK(captured.size() == 101);
        CHECK(Frame::alive == 101);
    }
    CHECK(Frame::alive == 0);
}

TEST_CASE("unordered_set: insert, find, contains, count", "[unordered_set]") {
    ricc::unordered_set<ricc::String> s{"a", "b", "a"};
    CHECK(s.size() == 2);
    CHECK(s.contains(ricc::String{"a"}));
    CHECK(s.count(ricc::String{"c"}) == 0);
    CHECK(*s.find(ricc::String{"b"}) == ricc::String{"b"});
    CHECK(s.find(ricc::String{"c"}) == s.end());
    CHECK(s.emplace("c").second);
    CHECK_FALSE(s.emplace("c").second);
    CHECK(s.size() == 3);
}

TEST_CASE("unordered_set: elements are read-only", "[unordered_set]") {
    using Set = ricc::unordered_set<int>;
    STATIC_REQUIRE(std::is_same_v<decltype(*std::declval<Set&>().begin()), const int&>);
}

TEST_CASE("unordered_set: grows and iterates over everything once", "[unordered_set]") {
    ricc::unordered_set<int> s;
    for (int i = 0; i < 1000; ++i) s.insert(i);
    CHECK(s.load_factor() <= s.max_load_factor());
    CHECK(std::distance(s.begin(), s.end()) == 1000);
    long total = 0;
    for (int x : s) total += x;
    CHECK(total == 499500);
}

TEST_CASE("unordered_set: erase and clear", "[unordered_set]") {
    ricc::unordered_set<int> s;
    for (int i = 0; i < 40; ++i) s.insert(i);
    CHECK(s.erase(0) == 1);
    CHECK(s.erase(0) == 0);
    for (auto it = s.begin(); it != s.end();) {
        if (*it % 2 == 0) it = s.erase(it);
        else ++it;
    }
    CHECK(s.size() == 20);
    for (int i = 0; i < 40; ++i) CHECK(s.contains(i) == (i % 2 == 1));
    s.clear();
    CHECK(s.empty());
    CHECK(s.insert(7).second);
}

TEST_CASE("unordered_set: copy, move, swap, equality", "[unordered_set]") {
    ricc::unordered_set<int> a{1, 2, 3};
    ricc::unordered_set<int> b(a);
    CHECK(a == b);
    b.insert(4);
    CHECK(a != b);
    CHECK_FALSE(a.contains(4));

    ricc::unordered_set<int> c(std::move(b));
    CHECK(c.size() == 4);
    a.swap(c);
    CHECK(a.size() == 4);
    CHECK(c.size() == 3);
    c = a;
    CHECK(c == a);
}
