#pragma once
#include <functional>
#include <memory>
#include <ranges>
#include <utility>
#include <vector>
namespace ricc{

template<typename Key ,typename T, typename Hash = std::hash<Key>, typename KeyEqual = std::equal_to<Key>>
class unordered_map{

private:

		static constexpr std::size_t INIT_SIZE{16};

		struct Node{
				Node* next{nullptr};
				std::pair<const Key, T > pair{};

				Node() = default;

				Node(Key key,const T& value): pair{key,value} 
				{
				}

				Node(Key&& key, T&& value):pair{std::move(key),std::move(value)}
				{
				}
		};

		

		std::vector<Node*> buckets{INIT_SIZE,nullptr};
		std::size_t size_{};

		Hash functor{};
		KeyEqual key_equal{};

public:

unordered_map() = default;


void swap(unordered_map& other) noexcept
{
		using std::swap;
		swap(buckets, other.buckets);
		swap(functor, other.functor);
		swap(key_equal, other.key_equal);
		swap(size_, other.size_);
}

// deep copy, doing buckets(other.buckets) creates a copy of its pointers
unordered_map(const unordered_map& other):buckets(other.buckets.size(),nullptr),size_(other.size_),functor(other.functor),key_equal(other.key_equal)
{
		for (std::size_t i{}; i < buckets.size(); ++i){
				auto* curr = other.buckets[i];
				if (curr != nullptr){
						Node* new_curr = new Node(curr->pair.first, curr->pair.second);
						buckets[i] = new_curr;
						while(curr -> next != nullptr)
						{
								new_curr->next = new Node(curr->next->pair.first,curr->next->pair.second);
								curr = curr->next;
								new_curr = new_curr->next;
						}
				}
		}
}

~unordered_map()
{
		for (std::size_t i{}; i < buckets.size(); ++i){
				auto* curr = buckets[i];
				while(curr != nullptr){
						auto old = curr;
						curr = curr->next;
						delete old;
				}
		}
}

unordered_map& operator=(const unordered_map& other)
{
		unordered_map {other}.swap(*this);
		return *this;
}

std::size_t size() const noexcept {

		return size_;
}

private:

class Iterator{

		Node* curr{};
		std::vector<Node*>* bucket_ptr{};
		std::size_t index{};

		void next_available_element(){
				while(curr == nullptr && index+1 < bucket_ptr->size())
				{
						index++;
						curr = (*bucket_ptr)[index];
				}
		}

public:

		Iterator() = default;
		// searches for the next element upon its creation
		Iterator(Node* curr, std::vector<Node*>* b, std::size_t index):curr(curr), bucket_ptr(b), index(index)
		{
				next_available_element();
		}
		
		Iterator& operator++(){
				curr = curr->next;
				next_available_element();
				return *this;
		}
		Iterator operator++(int){

				Iterator temp = *this;
				operator++();
				return temp;
		}

		bool operator == (const Iterator& other) const
		{
				return curr == other.curr;
		}

};

public:

Iterator begin(){
		Iterator it{buckets[0],&buckets,0};
		return it;
}

// end doesnt point to the last element but the last possible place an iterator could go to 
Iterator end(){
		return Iterator{nullptr,&buckets,buckets.size()};
}

const Iterator cbegin() const{
}

};

};
