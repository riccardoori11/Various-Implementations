#include <catch2/catch_test_macros.hpp>

#include "unordered_map.hpp"
#include "string.hpp"

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

// These tests describe what ricc::unordered_map needs so the compiler project
// (~/compiler) can use it instead of std::unordered_map. The compiler uses:
//
//     ricc::unordered_map<ricc::String, TokenType> keywords{{"int", ...}, ...};  // lexxer.hpp
//     ricc::unordered_map<TokenType, std::size_t>   map{...};                    // evaluator.hpp
//     ricc::unordered_map<ricc::String, Binding>    bindings;                    // Environment.hpp
//     find(key) (const and non-const), end(), it->first, it->second (writable),
//     operator[](key)
//
// Section 1 covers exactly that. The later sections are the rest of a usable
// map (insert/erase/rehash/copy/move...).
//
// Many tests will NOT COMPILE until the matching feature exists — that compile
// error is the failing test. Work through the sections in order and read only
// the FIRST compiler error each time.
//
// Interface (same as std, so the compiler switch is just a rename):
//
//     template <typename Key, typename T,
//               typename Hash = std::hash<Key>,
//               typename KeyEqual = std::equal_to<Key>>
//     class unordered_map {
//     public:
//         using key_type    = Key;
//         using mapped_type = T;
//         using value_type  = std::pair<const Key, T>;   // key can't be changed
//         using size_type   = std::size_t;
//         class iterator;        // *it is value_type&, it->first / it->second
//         class const_iterator;  // *it is const value_type&
//         ...
//     };
//
// Design hint: separate chaining. An array of buckets, each bucket a linked
// list of nodes holding a value_type. bucket = hash(key) % bucket_count().
// When size() / bucket_count() > max_load_factor() (1.0 by default), grow the
// bucket array (roughly double) and move every node to its new bucket. Moving
// the NODES (not the values) means rehashing never copies or moves a key/value,
// and references to elements stay valid.

namespace {

// Counts live objects, so tests can check that every value is destroyed exactly
// once (no leaks, no double destroy).
struct Counted {
    static inline int alive = 0;
    int value;

    Counted(int v = 0) : value(v) { ++alive; }
    Counted(const Counted& o) : value(o.value) { ++alive; }
    Counted(Counted&& o) noexcept : value(o.value) { ++alive; }
    Counted& operator=(const Counted&) = default;
    Counted& operator=(Counted&&) noexcept = default;
    ~Counted() { --alive; }
};

// A value that can only be moved (like ricc::unique_ptr).
struct MoveOnly {
    int value;
    explicit MoveOnly(int v = 0) : value(v) {}
    MoveOnly(const MoveOnly&) = delete;
    MoveOnly& operator=(const MoveOnly&) = delete;
    MoveOnly(MoveOnly&& o) noexcept : value(std::exchange(o.value, -1)) {}
    MoveOnly& operator=(MoveOnly&& o) noexcept {
        value = std::exchange(o.value, -1);
        return *this;
    }
};

// Every key lands in the same bucket, so lookups must compare keys with
// KeyEqual, not just compare hashes.
struct AllCollide {
    std::size_t operator()(int) const noexcept { return 42; }
};

// Keys equal ignoring case: checks that KeyEqual (not operator==) is used.
struct CaseInsensitiveHash {
    std::size_t operator()(const ricc::String& s) const {
        std::size_t h = 0;
        for (std::size_t i = 0; i < s.size(); ++i) {
            char c = s.data()[i];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            h = h * 31 + static_cast<unsigned char>(c);
        }
        return h;
    }
};
struct CaseInsensitiveEqual {
    bool operator()(const ricc::String& a, const ricc::String& b) const {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            char x = a.data()[i], y = b.data()[i];
            if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
            if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
            if (x != y) return false;
        }
        return true;
    }
};

// Counts copies and moves, to check rehashing relinks nodes instead.
struct Tracked {
    static inline int copies_or_moves = 0;
    int v;
    explicit Tracked(int x) : v(x) {}
    Tracked(const Tracked& o) : v(o.v) { ++copies_or_moves; }
    Tracked(Tracked&& o) noexcept : v(o.v) { ++copies_or_moves; }
};

// Throws once `budget` calls have been used up (-1 = never throws).
struct ThrowingHash {
    static inline int budget = -1;
    std::size_t operator()(int k) const {
        if (budget == 0) throw std::runtime_error("hash");
        if (budget > 0) --budget;
        return static_cast<std::size_t>(k);
    }
};

// Same shapes as the compiler's types.
enum class TokenType { INT, DOUBLE, BOOL, FLOAT, RETURN, IF, ELSE, TRUE, FALSE };

struct Binding {
    TokenType type{TokenType::INT};
    int value{0};
};

template <typename Map>
int sum_values(const Map& m) {
    int total = 0;
    for (const auto& kv : m) total += kv.second;
    return total;
}

}  // namespace

// ===========================================================================
// 1. What the compiler uses
// ===========================================================================

TEST_CASE("unordered_map: default constructed map is empty", "[unordered_map][compiler]") {
    ricc::unordered_map<int, int> m;
    CHECK(m.empty());
    CHECK(m.size() == 0);
    CHECK(m.begin() == m.end());
    CHECK(m.find(1) == m.end());
}

TEST_CASE("unordered_map: initializer list of String keys (lexxer keywords)", "[unordered_map][compiler]") {
    const ricc::unordered_map<ricc::String, TokenType> keywords{
        {"int", TokenType::INT},
        {"bool", TokenType::BOOL},
        {"double", TokenType::DOUBLE},
        {"return", TokenType::RETURN},
        {"if", TokenType::IF},
        {"else", TokenType::ELSE},
        {"true", TokenType::TRUE},
        {"false", TokenType::FALSE},
    };

    CHECK(keywords.size() == 8);

    ricc::String id{"return"};
    auto it = keywords.find(id);
    REQUIRE(it != keywords.end());
    CHECK(it->first == ricc::String{"return"});
    CHECK(it->second == TokenType::RETURN);

    CHECK(keywords.find(ricc::String{"if"})->second == TokenType::IF);
    CHECK(keywords.find(ricc::String{"false"})->second == TokenType::FALSE);
    CHECK(keywords.find(ricc::String{"x"}) == keywords.end());
    CHECK(keywords.find(ricc::String{"in"}) == keywords.end());     // prefix of "int"
    CHECK(keywords.find(ricc::String{"intx"}) == keywords.end());   // "int" is a prefix
    CHECK(keywords.find(ricc::String{""}) == keywords.end());
}

TEST_CASE("unordered_map: enum class keys (evaluator MatchesType)", "[unordered_map][compiler]") {
    static const ricc::unordered_map<TokenType, std::size_t> map{
        {TokenType::INT, 0},
        {TokenType::DOUBLE, 1},
        {TokenType::BOOL, 2},
        {TokenType::FLOAT, 3},
    };

    const auto it = map.find(TokenType::BOOL);
    REQUIRE(it != map.end());
    CHECK(it->second == 2);
    CHECK(map.find(TokenType::FLOAT)->second == 3);
    CHECK(map.find(TokenType::RETURN) == map.end());
}

TEST_CASE("unordered_map: operator[] inserts a default value, then returns the same one", "[unordered_map][compiler]") {
    ricc::unordered_map<ricc::String, Binding> bindings;

    Binding& b = bindings[ricc::String{"x"}];
    CHECK(bindings.size() == 1);
    CHECK(b.type == TokenType::INT);   // value-initialized
    CHECK(b.value == 0);

    b.value = 7;
    CHECK(bindings[ricc::String{"x"}].value == 7);   // same element, not a new one
    CHECK(bindings.size() == 1);

    bindings[ricc::String{"y"}] = Binding{TokenType::BOOL, 1};
    CHECK(bindings.size() == 2);
    CHECK(bindings[ricc::String{"y"}].type == TokenType::BOOL);
}

TEST_CASE("unordered_map: operator[] with an rvalue key", "[unordered_map][compiler]") {
    ricc::unordered_map<ricc::String, int> m;
    ricc::String key{"a fairly long key that will not fit in a small buffer"};
    m[std::move(key)] = 5;
    CHECK(m[ricc::String{"a fairly long key that will not fit in a small buffer"}] == 5);
    CHECK(m.size() == 1);
}

TEST_CASE("unordered_map: Environment define / Get / Set pattern", "[unordered_map][compiler]") {
    ricc::unordered_map<ricc::String, Binding> bindings;
    const ricc::String name{"counter"};

    // define: find must say "not there", then operator[] inserts
    REQUIRE(bindings.find(name) == bindings.end());
    bindings[name] = Binding{TokenType::INT, 1};

    // Get: through a const map
    const auto& cb = bindings;
    const auto cit = cb.find(name);
    REQUIRE(cit != cb.end());
    CHECK(cit->second.value == 1);

    // Set: write through a non-const iterator
    auto it = bindings.find(name);
    REQUIRE(it != bindings.end());
    it->second.value = 42;
    CHECK(bindings.find(name)->second.value == 42);
    CHECK(bindings.size() == 1);
}

TEST_CASE("unordered_map: iterator types", "[unordered_map][compiler]") {
    using Map = ricc::unordered_map<int, int>;
    using value_type = std::pair<const int, int>;

    STATIC_REQUIRE(std::is_same_v<Map::value_type, value_type>);
    STATIC_REQUIRE(std::is_same_v<Map::key_type, int>);
    STATIC_REQUIRE(std::is_same_v<Map::mapped_type, int>);
    STATIC_REQUIRE(std::is_same_v<decltype(*std::declval<Map&>().find(1)), value_type&>);
    STATIC_REQUIRE(std::is_same_v<decltype(*std::declval<const Map&>().find(1)), const value_type&>);
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<Map&>().begin()), Map::iterator>);
    STATIC_REQUIRE(std::is_same_v<decltype(std::declval<const Map&>().begin()), Map::const_iterator>);
    // The key inside the map must not be writable (it would end up in the wrong bucket).
    STATIC_REQUIRE(!std::is_assignable_v<decltype((std::declval<Map&>().begin()->first)), int>);
}

// ===========================================================================
// 2. Lookup
// ===========================================================================

TEST_CASE("unordered_map: contains, count and at", "[unordered_map]") {
    ricc::unordered_map<int, int> m{{1, 10}, {2, 20}};

    CHECK(m.contains(1));
    CHECK_FALSE(m.contains(3));
    CHECK(m.count(2) == 1);
    CHECK(m.count(3) == 0);

    CHECK(m.at(1) == 10);
    m.at(1) = 11;
    CHECK(m.at(1) == 11);

    const auto& cm = m;
    CHECK(cm.at(2) == 20);

    CHECK_THROWS_AS(m.at(3), std::out_of_range);
    CHECK_THROWS_AS(cm.at(3), std::out_of_range);
    CHECK(m.size() == 2);   // at() never inserts
}

TEST_CASE("unordered_map: find does not insert", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    CHECK(m.find(5) == m.end());
    CHECK(m.size() == 0);
    CHECK_FALSE(m.contains(5));
}

TEST_CASE("unordered_map: keys that all collide are still kept apart", "[unordered_map]") {
    ricc::unordered_map<int, int, AllCollide> m;
    for (int i = 0; i < 50; ++i) m[i] = i * 2;

    CHECK(m.size() == 50);
    for (int i = 0; i < 50; ++i) {
        auto it = m.find(i);
        REQUIRE(it != m.end());
        CHECK(it->first == i);
        CHECK(it->second == i * 2);
    }
    CHECK(m.find(50) == m.end());
}

TEST_CASE("unordered_map: custom KeyEqual is used", "[unordered_map]") {
    ricc::unordered_map<ricc::String, int, CaseInsensitiveHash, CaseInsensitiveEqual> m;
    m[ricc::String{"Hello"}] = 1;
    m[ricc::String{"HELLO"}] = 2;   // same key

    CHECK(m.size() == 1);
    CHECK(m.find(ricc::String{"hello"})->second == 2);
    CHECK(m.find(ricc::String{"hello"})->first == ricc::String{"Hello"});   // first key is kept
}

// ===========================================================================
// 3. Insert / emplace
// ===========================================================================

TEST_CASE("unordered_map: insert returns iterator and whether it inserted", "[unordered_map]") {
    ricc::unordered_map<int, ricc::String> m;

    auto [it, inserted] = m.insert({1, ricc::String{"one"}});
    CHECK(inserted);
    CHECK(it->first == 1);
    CHECK(it->second == ricc::String{"one"});

    auto [it2, inserted2] = m.insert({1, ricc::String{"uno"}});
    CHECK_FALSE(inserted2);
    CHECK(it2 == it);
    CHECK(it2->second == ricc::String{"one"});   // existing value is NOT overwritten
    CHECK(m.size() == 1);
}

TEST_CASE("unordered_map: insert a const value_type&", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    const std::pair<const int, int> kv{3, 30};
    auto [it, inserted] = m.insert(kv);
    CHECK(inserted);
    CHECK(it->second == 30);
}

TEST_CASE("unordered_map: emplace constructs in place", "[unordered_map]") {
    ricc::unordered_map<int, ricc::String> m;

    auto [it, inserted] = m.emplace(1, "one");
    CHECK(inserted);
    CHECK(it->second == ricc::String{"one"});

    auto [it2, inserted2] = m.emplace(1, "uno");
    CHECK_FALSE(inserted2);
    CHECK(it2->second == ricc::String{"one"});
    CHECK(m.size() == 1);
}

TEST_CASE("unordered_map: move-only values", "[unordered_map]") {
    ricc::unordered_map<int, MoveOnly> m;

    m.emplace(1, MoveOnly{10});
    m.insert({2, MoveOnly{20}});
    m[3] = MoveOnly{30};

    CHECK(m.size() == 3);
    CHECK(m.find(1)->second.value == 10);
    CHECK(m.find(2)->second.value == 20);
    CHECK(m.at(3).value == 30);

    for (int i = 4; i < 100; ++i) m.emplace(i, MoveOnly{i});   // forces rehashes
    CHECK(m.find(1)->second.value == 10);
    CHECK(m.find(99)->second.value == 99);
}

TEST_CASE("unordered_map: insert_or_assign and try_emplace", "[unordered_map]") {
    ricc::unordered_map<int, int> m;

    auto [a, ia] = m.insert_or_assign(1, 10);
    CHECK(ia);
    CHECK(a->second == 10);

    auto [b, ib] = m.insert_or_assign(1, 11);
    CHECK_FALSE(ib);
    CHECK(b->second == 11);   // overwritten

    auto [c, ic] = m.try_emplace(2, 20);
    CHECK(ic);
    CHECK(c->second == 20);

    auto [d, id] = m.try_emplace(2, 21);
    CHECK_FALSE(id);
    CHECK(d->second == 20);   // not overwritten
}

TEST_CASE("unordered_map: try_emplace doesn't move from the value if the key exists", "[unordered_map]") {
    ricc::unordered_map<int, MoveOnly> m;
    m.try_emplace(1, 10);

    MoveOnly v{99};
    m.try_emplace(1, std::move(v));
    CHECK(v.value == 99);   // untouched
    CHECK(m.at(1).value == 10);
}

// ===========================================================================
// 4. Iteration
// ===========================================================================

TEST_CASE("unordered_map: iteration visits every element exactly once", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    for (int i = 0; i < 100; ++i) m[i] = 1;

    std::vector<int> seen(100, 0);
    std::size_t steps = 0;
    for (auto& kv : m) {
        REQUIRE(kv.first >= 0);
        REQUIRE(kv.first < 100);
        ++seen[static_cast<std::size_t>(kv.first)];
        ++steps;
    }
    CHECK(steps == 100);
    for (int s : seen) CHECK(s == 1);
    CHECK(sum_values(m) == 100);
}

TEST_CASE("unordered_map: iteration skips empty buckets", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    m.reserve(1000);   // lots of empty buckets
    m[7] = 1;
    m[500] = 2;

    CHECK(static_cast<std::size_t>(std::distance(m.begin(), m.end())) == 2);
    CHECK(sum_values(m) == 3);
}

TEST_CASE("unordered_map: modify values through iteration", "[unordered_map]") {
    ricc::unordered_map<int, int> m{{1, 1}, {2, 2}, {3, 3}};
    for (auto& [key, value] : m) value *= 10;
    CHECK(m.at(1) == 10);
    CHECK(m.at(2) == 20);
    CHECK(m.at(3) == 30);
}

TEST_CASE("unordered_map: iterator converts to const_iterator", "[unordered_map]") {
    ricc::unordered_map<int, int> m{{1, 1}};
    ricc::unordered_map<int, int>::const_iterator cit = m.begin();
    CHECK(cit->first == 1);
    CHECK(cit == m.cbegin());
    CHECK(m.cbegin() != m.cend());
}

TEST_CASE("unordered_map: post-increment returns the old position", "[unordered_map]") {
    ricc::unordered_map<int, int> m{{1, 1}, {2, 2}};
    auto it = m.begin();
    auto old = it++;
    CHECK(old == m.begin());
    CHECK(old != it);
    ++it;
    CHECK(it == m.end());
}

// ===========================================================================
// 5. Erase / clear
// ===========================================================================

TEST_CASE("unordered_map: erase by key", "[unordered_map]") {
    ricc::unordered_map<int, int> m{{1, 10}, {2, 20}, {3, 30}};

    CHECK(m.erase(2) == 1);
    CHECK(m.size() == 2);
    CHECK_FALSE(m.contains(2));
    CHECK(m.erase(2) == 0);
    CHECK(m.at(1) == 10);
    CHECK(m.at(3) == 30);
}

TEST_CASE("unordered_map: erase from the middle and the end of one bucket", "[unordered_map]") {
    ricc::unordered_map<int, int, AllCollide> m;
    for (int i = 0; i < 5; ++i) m[i] = i;

    CHECK(m.erase(2) == 1);   // somewhere in the chain
    CHECK(m.erase(0) == 1);
    CHECK(m.erase(4) == 1);
    CHECK(m.size() == 2);
    CHECK(m.at(1) == 1);
    CHECK(m.at(3) == 3);

    CHECK(m.erase(1) == 1);
    CHECK(m.erase(3) == 1);
    CHECK(m.empty());
    m[9] = 9;   // the bucket still works after being emptied
    CHECK(m.at(9) == 9);
}

TEST_CASE("unordered_map: erase(iterator) returns the next element", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    for (int i = 0; i < 20; ++i) m[i] = i;

    // remove the even keys while walking
    for (auto it = m.begin(); it != m.end();) {
        if (it->first % 2 == 0)
            it = m.erase(it);
        else
            ++it;
    }

    CHECK(m.size() == 10);
    for (int i = 0; i < 20; ++i) CHECK(m.contains(i) == (i % 2 == 1));
}

TEST_CASE("unordered_map: erase the last element returns end()", "[unordered_map]") {
    ricc::unordered_map<int, int> m{{1, 1}};
    CHECK(m.erase(m.begin()) == m.end());
    CHECK(m.empty());
}

TEST_CASE("unordered_map: clear destroys everything and the map is reusable", "[unordered_map]") {
    Counted::alive = 0;
    {
        ricc::unordered_map<int, Counted> m;
        for (int i = 0; i < 30; ++i) m.emplace(i, Counted{i});
        CHECK(Counted::alive == 30);

        m.clear();
        CHECK(Counted::alive == 0);
        CHECK(m.empty());
        CHECK(m.begin() == m.end());

        m.emplace(1, Counted{1});
        CHECK(m.at(1).value == 1);
        CHECK(Counted::alive == 1);
    }
    CHECK(Counted::alive == 0);
}

// ===========================================================================
// 6. Buckets / rehash
// ===========================================================================

TEST_CASE("unordered_map: load factor stays under max_load_factor as it grows", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    CHECK(m.max_load_factor() == 1.0f);

    for (int i = 0; i < 1000; ++i) {
        m[i] = i;
        REQUIRE(m.load_factor() <= m.max_load_factor());
    }
    CHECK(m.bucket_count() >= 1000);
    CHECK(m.load_factor() == static_cast<float>(m.size()) / static_cast<float>(m.bucket_count()));
}

TEST_CASE("unordered_map: every element is still findable after rehashes", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    for (int i = 0; i < 5000; ++i) m[i * 7] = i;

    CHECK(m.size() == 5000);
    for (int i = 0; i < 5000; ++i) {
        auto it = m.find(i * 7);
        REQUIRE(it != m.end());
        CHECK(it->second == i);
    }
    CHECK(m.find(1) == m.end());
}

TEST_CASE("unordered_map: rehash keeps references to elements valid", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    m[1] = 100;
    int& ref = m[1];
    const int* addr = &ref;

    for (int i = 2; i < 2000; ++i) m[i] = i;   // many rehashes

    CHECK(&m[1] == addr);
    CHECK(ref == 100);
}

TEST_CASE("unordered_map: reserve and rehash", "[unordered_map]") {
    ricc::unordered_map<int, int> m;
    m.reserve(100);
    CHECK(m.bucket_count() >= 100);

    const auto buckets = m.bucket_count();
    for (int i = 0; i < 100; ++i) m[i] = i;
    CHECK(m.bucket_count() == buckets);   // reserve(n) means n inserts need no rehash

    m.rehash(1000);
    CHECK(m.bucket_count() >= 1000);
    for (int i = 0; i < 100; ++i) CHECK(m.at(i) == i);
}

TEST_CASE("unordered_map: rehash never copies or moves the values", "[unordered_map]") {
    // Rehashing should relink nodes, not rebuild the elements.
    ricc::unordered_map<int, Tracked> m;
    for (int i = 0; i < 10; ++i) m.emplace(std::piecewise_construct,
                                           std::forward_as_tuple(i),
                                           std::forward_as_tuple(i));
    Tracked::copies_or_moves = 0;
    m.rehash(5000);
    CHECK(Tracked::copies_or_moves == 0);
    CHECK(m.at(9).v == 9);
}

// ===========================================================================
// 7. Copy / move / swap / equality / lifetime
// ===========================================================================

TEST_CASE("unordered_map: copy constructor is a deep copy", "[unordered_map]") {
    ricc::unordered_map<ricc::String, int> a{{"x", 1}, {"y", 2}};
    ricc::unordered_map<ricc::String, int> b(a);

    CHECK(b.size() == 2);
    CHECK(b.at(ricc::String{"x"}) == 1);

    b[ricc::String{"x"}] = 99;
    b[ricc::String{"z"}] = 3;
    CHECK(a.at(ricc::String{"x"}) == 1);   // original untouched
    CHECK_FALSE(a.contains(ricc::String{"z"}));
}

TEST_CASE("unordered_map: copy assignment", "[unordered_map]") {
    ricc::unordered_map<int, int> a{{1, 1}, {2, 2}};
    ricc::unordered_map<int, int> b{{9, 9}};

    b = a;
    CHECK(b.size() == 2);
    CHECK_FALSE(b.contains(9));
    CHECK(b.at(2) == 2);

    a[1] = 100;
    CHECK(b.at(1) == 1);
}

TEST_CASE("unordered_map: self copy assignment", "[unordered_map]") {
    ricc::unordered_map<int, int> a{{1, 1}, {2, 2}};
    auto& alias = a;
    a = alias;
    CHECK(a.size() == 2);
    CHECK(a.at(1) == 1);
}

TEST_CASE("unordered_map: move constructor steals the nodes", "[unordered_map]") {
    ricc::unordered_map<int, int> a;
    for (int i = 0; i < 10; ++i) a[i] = i;
    const int* addr = &a.at(5);

    ricc::unordered_map<int, int> b(std::move(a));
    CHECK(b.size() == 10);
    CHECK(&b.at(5) == addr);   // same node, nothing was copied

    // A moved-from map must still be usable.
    a.clear();
    CHECK(a.empty());
    a[1] = 1;
    CHECK(a.at(1) == 1);
}

TEST_CASE("unordered_map: move assignment", "[unordered_map]") {
    Counted::alive = 0;
    {
        ricc::unordered_map<int, Counted> a;
        ricc::unordered_map<int, Counted> b;
        a.emplace(1, Counted{1});
        b.emplace(2, Counted{2});
        b.emplace(3, Counted{3});

        b = std::move(a);
        CHECK(b.size() == 1);
        CHECK(b.at(1).value == 1);
        CHECK(Counted::alive == 1);   // b's old values were destroyed
    }
    CHECK(Counted::alive == 0);
}

TEST_CASE("unordered_map: move operations are noexcept", "[unordered_map]") {
    using Map = ricc::unordered_map<int, int>;
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<Map>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<Map>);
}

TEST_CASE("unordered_map: swap", "[unordered_map]") {
    ricc::unordered_map<int, int> a{{1, 1}};
    ricc::unordered_map<int, int> b{{2, 2}, {3, 3}};

    a.swap(b);
    CHECK(a.size() == 2);
    CHECK(b.size() == 1);
    CHECK(a.contains(3));
    CHECK(b.contains(1));
}

TEST_CASE("unordered_map: equality ignores order", "[unordered_map]") {
    ricc::unordered_map<int, int> a;
    ricc::unordered_map<int, int> b;
    for (int i = 0; i < 50; ++i) a[i] = i;
    for (int i = 49; i >= 0; --i) b[i] = i;
    b.rehash(512);   // different bucket layout

    CHECK(a == b);
    b[0] = 1;
    CHECK(a != b);
    b[0] = 0;
    b[50] = 50;
    CHECK(a != b);
}

TEST_CASE("unordered_map: no leaks or double destroys", "[unordered_map]") {
    Counted::alive = 0;
    {
        ricc::unordered_map<int, Counted> m;
        for (int i = 0; i < 200; ++i) m.emplace(i, Counted{i});
        for (int i = 0; i < 200; i += 3) m.erase(i);

        ricc::unordered_map<int, Counted> copy(m);
        CHECK(Counted::alive == static_cast<int>(m.size() * 2));

        m = copy;
        m = std::move(copy);
    }
    CHECK(Counted::alive == 0);
}

TEST_CASE("unordered_map: a throw while growing leaves the map unchanged", "[unordered_map]") {
    int failures = 0;
    for (int budget = 0; budget < 100; ++budget) {
        ThrowingHash::budget = -1;
        ricc::unordered_map<int, int, ThrowingHash> m;
        m[0] = 0;
        while (m.size() < m.bucket_count()) m[static_cast<int>(m.size())] = 0;   // full
        const auto full = m.size();

        ThrowingHash::budget = budget;
        bool threw = false;
        try {
            m[1000] = 1;   // has to grow
        } catch (const std::runtime_error&) {
            threw = true;
        }
        ThrowingHash::budget = -1;

        failures += threw;
        CHECK(m.size() == (threw ? full : full + 1));
        CHECK(m.contains(1000) != threw);
        for (int i = 0; i < static_cast<int>(full); ++i) CHECK(m.contains(i));
        CHECK(static_cast<std::size_t>(std::distance(m.begin(), m.end())) == m.size());
    }
    CHECK(failures > 0);
    CHECK(failures < 100);
}

TEST_CASE("unordered_map: a moved-from map can be used without clear()", "[unordered_map]") {
    ricc::unordered_map<int, int> a{{1, 1}};
    ricc::unordered_map<int, int> b(std::move(a));
    CHECK(a.load_factor() == 0.0f);
    CHECK_FALSE(a.contains(1));
    CHECK(a.erase(1) == 0);
    a.emplace(2, 2);
    CHECK(a.at(2) == 2);
    CHECK(b.at(1) == 1);
}
