#pragma once
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <type_traits>
#include <utility>
#include "unordered_map.hpp"
namespace ricc{

// A set is a map where only the keys matter, so this wraps ricc::unordered_map
// and stores an empty struct as the value. Hashing, chaining, growing, copying
// and cleanup all come from the map.
template<typename Key, typename Hash = std::hash<Key>, typename KeyEqual = std::equal_to<Key>>
class unordered_set{

private:

		struct Empty{
				friend bool operator==(const Empty&, const Empty&) = default;
		};
		using Map = unordered_map<Key, Empty, Hash, KeyEqual>;

		Map map;

public:

using key_type = Key;
using value_type = Key;
using size_type = std::size_t;

// Walks the map but hands out only the key. Always const: changing an element
// would leave it in the wrong bucket.
class const_iterator{

		friend class unordered_set;

		typename Map::const_iterator it{};

		explicit const_iterator(typename Map::const_iterator it):it(it)
		{
		}

public:

		using iterator_category = std::forward_iterator_tag;
		using difference_type = std::ptrdiff_t;
		using value_type = Key;
		using reference = const Key&;
		using pointer = const Key*;

		const_iterator() = default;

		reference operator*() const{
				return it->first;
		}

		pointer operator->() const{
				return &it->first;
		}

		const_iterator& operator++(){
				++it;
				return *this;
		}

		const_iterator operator++(int){
				const_iterator temp = *this;
				operator++();
				return temp;
		}

		friend bool operator==(const const_iterator& a, const const_iterator& b){
				return a.it == b.it;
		}
};
using iterator = const_iterator;

unordered_set() = default;

unordered_set(std::initializer_list<Key> init)
{
		for (const auto& key : init){
				insert(key);
		}
}

const_iterator begin() const{
		return const_iterator{map.begin()};
}

const_iterator end() const{
		return const_iterator{map.end()};
}

const_iterator cbegin() const{
		return begin();
}

const_iterator cend() const{
		return end();
}

size_type size() const noexcept{
		return map.size();
}

bool empty() const noexcept{
		return map.empty();
}

std::pair<iterator, bool> insert(const Key& key)
{
		auto [it, inserted] = map.try_emplace(key);
		return {iterator{it}, inserted};
}

std::pair<iterator, bool> insert(Key&& key)
{
		auto [it, inserted] = map.try_emplace(std::move(key));
		return {iterator{it}, inserted};
}

template <typename... Args>
std::pair<iterator, bool> emplace(Args&&... args)
{
		return insert(Key(std::forward<Args>(args)...));
}

const_iterator find(const Key& key) const{
		return const_iterator{map.find(key)};
}

bool contains(const Key& key) const{
		return map.contains(key);
}

size_type count(const Key& key) const{
		return map.count(key);
}

size_type erase(const Key& key){
		return map.erase(key);
}

iterator erase(const_iterator pos){
		return iterator{map.erase(pos.it)};
}

void clear() noexcept{
		map.clear();
}

void swap(unordered_set& other) noexcept{
		map.swap(other.map);
}

size_type bucket_count() const noexcept{
		return map.bucket_count();
}

float load_factor() const noexcept{
		return map.load_factor();
}

float max_load_factor() const noexcept{
		return map.max_load_factor();
}

void rehash(size_type count){
		map.rehash(count);
}

void reserve(size_type count){
		map.reserve(count);
}

friend bool operator==(const unordered_set& a, const unordered_set& b){
		return a.map == b.map;
}
};

}
