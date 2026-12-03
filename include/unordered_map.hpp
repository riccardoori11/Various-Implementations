#pragma once
#include <functional>
#include <memory>
#include <ranges>
#include <utility>
#include <algorithm>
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

		void clean(){
				for (std::size_t i{}; i < buckets.size(); ++i){
						auto* curr = buckets[i];
						while(curr != nullptr){
								auto old = curr;
								curr = curr->next;
								delete old;
						}
				}
		}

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
						try{
						Node* new_curr = new Node(curr->pair.first, curr->pair.second);
						buckets[i] = new_curr;
						while(curr -> next != nullptr)
						{
								new_curr->next = new Node(curr->next->pair.first,curr->next->pair.second);
								curr = curr->next;
								new_curr = new_curr->next;
						}
						}
						catch(...)
						{
								clean();
								throw;
						}
				}
		}
}

unordered_map(unordered_map&& other)noexcept:
buckets(std::exchange(other.buckets,std::vector<Node*>{})),size_(std::exchange(other.size_,0)),
		functor(std::move(other.functor)), key_equal(std::move(other.key_equal))
{
}

~unordered_map()
{
		clean();
}

unordered_map& operator=(const unordered_map& other)
{
		unordered_map {other}.swap(*this);
		return *this;
}

unordered_map& operator= (unordered_map&& other) noexcept
{
		unordered_map{std::move(other)}.swap(*this);
		return *this;
}

void clear() noexcept{
		clean();
		std::fill(buckets.begin(),buckets.end(),nullptr);
		size_ = 0;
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
		if (size_ == 0){
				return end();
		}
		Iterator it{buckets[0],&buckets,0};
		return it;
}

// end doesnt point to the last element but the last possible place an iterator could go to 
Iterator end(){
		return Iterator{nullptr,&buckets,buckets.size()};
}

const Iterator cbegin() const{
}

std::pair<Iterator, bool> insert(const std::pair<const Key,T>& kv)
{
		// hash the key
		// see what bucket it goes in to
		// and if a node already existss there, create a new node and link it
		std::size_t hash = functor(kv.first);
		std::size_t bucket_idx = hash % buckets.size();

		if (buckets[bucket_idx] != nullptr){
				Node* curr = buckets[bucket_idx];
				if (curr->pair.first == kv.first){
						Iterator it{curr,&buckets,bucket_idx};
						return std::pair{it,false};
				}
				else{
						// wrong needs to walk the chain
						curr ->next = new Node(kv.first,kv.second);
						Iterator it{curr,&buckets,bucket_idx};
						return std::pair{it,true};
				}
		}
		else
		{
				buckets[bucket_idx] = new Node(kv.first,kv.second);
				auto* curr = buckets[bucket_idx];
				Iterator it{curr,&buckets,bucket_idx};
				return std::pair{it,true};
		}
}
};

};
