#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>
namespace ricc{

template<typename Key ,typename T, typename Hash = std::hash<Key>, typename KeyEqual = std::equal_to<Key>>
class unordered_map{

public:

		using key_type = Key;
		using mapped_type = T;
		using value_type = std::pair<const Key, T>;
		using size_type = std::size_t;

private:

		static constexpr std::size_t INIT_SIZE{16};

		struct Node{
				Node* next{nullptr};
				std::pair<const Key, T > pair;

				// forwards whatever it is given straight to std::pair's constructor,
				// so one constructor covers (key, value), a whole pair, and
				// piecewise_construct (used by operator[])
				template <typename... Args>
				explicit Node(Args&&... args): pair(std::forward<Args>(args)...)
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

		// a moved-from map has no buckets; give it some before inserting
		void ensure_buckets(){
				if (buckets.empty()){
						buckets.assign(INIT_SIZE, nullptr);
				}
		}

		std::size_t bucket_index(const Key& key) const{
				return functor(key) % buckets.size();
		}

		// walks one chain; nullptr if the key isn't in it
		Node* find_node(const Key& key, std::size_t idx) const{
				for (Node* curr = buckets[idx]; curr != nullptr; curr = curr->next){
						if (key_equal(curr->pair.first, key)){
								return curr;
						}
				}
				return nullptr;
		}

// IsConst = false -> iterator, IsConst = true -> const_iterator.
// Both store a pointer to a const vector: the iterator never changes the
// buckets, only the element it points at, so the only difference between the
// two is what operator* / operator-> hand out.
template <bool IsConst>
class Iter{

		friend class Iter<!IsConst>;

		Node* curr{};
		const std::vector<Node*>* bucket_ptr{};
		std::size_t index{};

		void next_available_element(){
				while(curr == nullptr && index+1 < bucket_ptr->size())
				{
						index++;
						curr = (*bucket_ptr)[index];
				}
		}

public:

		using iterator_category = std::forward_iterator_tag;
		using difference_type = std::ptrdiff_t;
		using value_type = typename unordered_map::value_type;
		using reference = std::conditional_t<IsConst, const value_type&, value_type&>;
		using pointer = std::conditional_t<IsConst, const value_type*, value_type*>;

		Iter() = default;
		// searches for the next element upon its creation
		Iter(Node* curr, const std::vector<Node*>* b, std::size_t index):curr(curr), bucket_ptr(b), index(index)
		{
				next_available_element();
		}

		// iterator -> const_iterator (never the other way)
		template <bool OtherConst>
		requires (IsConst && !OtherConst)
		Iter(const Iter<OtherConst>& other):curr(other.curr), bucket_ptr(other.bucket_ptr), index(other.index)
		{
		}

		reference operator*() const{
				return curr->pair;
		}

		pointer operator->() const{
				return &curr->pair;
		}

		Iter& operator++(){
				curr = curr->next;
				next_available_element();
				return *this;
		}
		Iter operator++(int){

				Iter temp = *this;
				operator++();
				return temp;
		}

		// hidden friend, so iterator == const_iterator works too
		// (the iterator side converts to const_iterator)
		friend bool operator == (const Iter& a, const Iter& b)
		{
				return a.curr == b.curr;
		}

};

public:

using iterator = Iter<false>;
using const_iterator = Iter<true>;

private:

		// puts a new node at the front of bucket idx.
		// the caller has already checked that the key is not in the map.
		template <typename... Args>
		iterator insert_node(std::size_t idx, Args&&... args){
				Node* node = new Node(std::forward<Args>(args)...);
				node->next = buckets[idx];
				buckets[idx] = node;
				++size_;
				return iterator{node,&buckets,idx};
		}

public:

unordered_map() = default;

// delegates to the default constructor first: if an insert throws halfway,
// the object already counts as constructed, so the destructor cleans up
unordered_map(std::initializer_list<value_type> init):unordered_map()
{
		for (const auto& kv : init){
				insert(kv);
		}
}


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

bool empty() const noexcept {
		return size_ == 0;
}

iterator begin(){
		if (size_ == 0){
				return end();
		}
		return iterator{buckets[0],&buckets,0};
}

const_iterator begin() const{
		if (size_ == 0){
				return end();
		}
		return const_iterator{buckets[0],&buckets,0};
}

// end doesnt point to the last element but the last possible place an iterator could go to
iterator end(){
		return iterator{nullptr,&buckets,buckets.size()};
}

const_iterator end() const{
		return const_iterator{nullptr,&buckets,buckets.size()};
}

const_iterator cbegin() const{
		return begin();
}

const_iterator cend() const{
		return end();
}

iterator find(const Key& key){
		if (buckets.empty()){
				return end();
		}
		std::size_t idx = bucket_index(key);
		Node* node = find_node(key, idx);
		return node ? iterator{node,&buckets,idx} : end();
}

const_iterator find(const Key& key) const{
		if (buckets.empty()){
				return end();
		}
		std::size_t idx = bucket_index(key);
		Node* node = find_node(key, idx);
		return node ? const_iterator{node,&buckets,idx} : end();
}

std::pair<iterator, bool> insert(const value_type& kv)
{
		ensure_buckets();
		std::size_t idx = bucket_index(kv.first);
		if (Node* node = find_node(kv.first, idx)){
				return {iterator{node,&buckets,idx}, false};
		}
		return {insert_node(idx, kv), true};
}

std::pair<iterator, bool> insert(value_type&& kv)
{
		ensure_buckets();
		std::size_t idx = bucket_index(kv.first);
		if (Node* node = find_node(kv.first, idx)){
				return {iterator{node,&buckets,idx}, false};
		}
		return {insert_node(idx, std::move(kv)), true};
}

// returns the value for key, inserting a value-initialized T first if needed
T& operator[](const Key& key)
{
		ensure_buckets();
		std::size_t idx = bucket_index(key);
		if (Node* node = find_node(key, idx)){
				return node->pair.second;
		}
		return insert_node(idx, std::piecewise_construct,
						std::forward_as_tuple(key), std::forward_as_tuple())->second;
}

T& operator[](Key&& key)
{
		ensure_buckets();
		std::size_t idx = bucket_index(key);
		if (Node* node = find_node(key, idx)){
				return node->pair.second;
		}
		return insert_node(idx, std::piecewise_construct,
						std::forward_as_tuple(std::move(key)), std::forward_as_tuple())->second;
}
};

};
