#pragma once
#include "vector.hpp"
#include <functional>
#include <ranges>
#include <vector>
namespace ricc{

template<typename Key ,typename T, typename Hash = std::hash<Key>, typename KeyEqual = std::equal_to<Key>>
class unordered_map{

private:

		static constexpr std::size_t INIT_SIZE{16};

		struct Node{
				T value{};
				Node* next{nullptr};
				Key key;

				Node() = default;

				Node(const T& value, Key key): value(value), key(key)
				{
				}

				Node(T&& value): value(std::move(value)),key(std::move(key))
				{
				}
		};


		std::vector<Node*> buckets{INIT_SIZE,nullptr};
		std::size_t size_{};

		Hash functor{};
		KeyEqual key_equal{};

public:

unordered_map() = default;

std::size_t size() const noexcept {

		return size_;
}

private:

class Iterator{

		Node* curr{};

public:

		Iterator() = default;
		Iterator(Node* p):curr(p)
		{
		}
		Iterator& operator++(){

				curr = curr->next;
				return *this;
		}
		Iterator operator++(int){

				Iterator temp = *this;
				operator++();
				return temp;
		}

		bool operator == (const Iterator& other){

				return curr == other.curr;
		}

};

public:

Iterator begin(){
		return {*buckets.begin()};
}

const Iterator cbegin() const{
		return *buckets.begin();
}



};



};
