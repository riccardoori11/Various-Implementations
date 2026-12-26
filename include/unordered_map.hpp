#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <ranges>
#include <stdexcept>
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
		// average nodes per bucket allowed before the map grows
		static constexpr float MAX_LOAD_FACTOR{1.0f};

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
		friend class unordered_map;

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

		// links a node at the front of bucket idx, growing first if the map is full.
		// the caller has already checked that the key is not in the map.
		// unique_ptr: growing can throw, and until then nobody else owns the node
		iterator link_node(std::size_t idx, std::unique_ptr<Node> new_node){
				if (static_cast<double>(size_ + 1) > MAX_LOAD_FACTOR * static_cast<double>(buckets.size())){
						rehash(buckets.size() * 2);
						// the bucket count changed, so the key belongs somewhere else now
						idx = bucket_index(new_node->pair.first);
				}
				Node* node = new_node.release();
				node->next = buckets[idx];
				buckets[idx] = node;
				++size_;
				return iterator{node,&buckets,idx};
		}

		template <typename... Args>
		iterator insert_node(std::size_t idx, Args&&... args){
				return link_node(idx, std::make_unique<Node>(std::forward<Args>(args)...));
		}

		// K is const Key& or Key. The key and args are only used (moved from)
		// if the key is not in the map yet.
		template <typename K, typename... Args>
		std::pair<iterator, bool> try_emplace_key(K&& key, Args&&... args){
				ensure_buckets();
				std::size_t idx = bucket_index(key);
				if (Node* node = find_node(key, idx)){
						return {iterator{node,&buckets,idx}, false};
				}
				return {insert_node(idx, std::piecewise_construct,
								std::forward_as_tuple(std::forward<K>(key)),
								std::forward_as_tuple(std::forward<Args>(args)...)), true};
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

size_type bucket_count() const noexcept {
		return buckets.size();
}

float max_load_factor() const noexcept {
		return MAX_LOAD_FACTOR;
}

float load_factor() const noexcept {
		if (buckets.empty()){
				return 0.0f;
		}
		return static_cast<float>(size_) / static_cast<float>(buckets.size());
}

// changes the bucket count to at least count, and never below what
// max_load_factor needs. Invalidates iterators, but only relinks the nodes,
// so pointers and references to elements stay valid.
void rehash(size_type count)
{
		const auto needed = static_cast<size_type>(std::ceil(static_cast<double>(size_) / MAX_LOAD_FACTOR));
		count = std::max({count, needed, INIT_SIZE});
		if (count == buckets.size()){
				return;
		}

		// everything that can throw (allocating, hashing) happens before the
		// first node is touched, so a throw leaves the map as it was
		std::vector<Node*> new_buckets(count, nullptr);
		std::vector<std::size_t> new_index;
		new_index.reserve(size_);
		for (Node* head : buckets){
				for (Node* curr = head; curr != nullptr; curr = curr->next){
						new_index.push_back(functor(curr->pair.first) % count);
				}
		}

		// same walk again, moving each node to the front of its new bucket
		std::size_t i{};
		for (Node* head : buckets){
				Node* curr = head;
				while (curr != nullptr){
						Node* next = curr->next;
						Node*& new_head = new_buckets[new_index[i++]];
						curr->next = new_head;
						new_head = curr;
						curr = next;
				}
		}
		buckets.swap(new_buckets);
}

// makes room for count elements, so inserting up to that many never rehashes
void reserve(size_type count)
{
		const auto needed = static_cast<size_type>(std::ceil(static_cast<double>(count) / MAX_LOAD_FACTOR));
		if (needed > buckets.size()){
				rehash(needed);
		}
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

// builds the element from args first (that's the only way to know its key),
// and throws it away if the key is already there
template <typename... Args>
std::pair<iterator, bool> emplace(Args&&... args)
{
		auto node = std::make_unique<Node>(std::forward<Args>(args)...);
		ensure_buckets();
		std::size_t idx = bucket_index(node->pair.first);
		if (Node* existing = find_node(node->pair.first, idx)){
				return {iterator{existing,&buckets,idx}, false};
		}
		return {link_node(idx, std::move(node)), true};
}

// like emplace, but args are left alone if the key is already there
template <typename... Args>
std::pair<iterator, bool> try_emplace(const Key& key, Args&&... args)
{
		return try_emplace_key(key, std::forward<Args>(args)...);
}

template <typename... Args>
std::pair<iterator, bool> try_emplace(Key&& key, Args&&... args)
{
		return try_emplace_key(std::move(key), std::forward<Args>(args)...);
}

// forwarding value twice is fine: try_emplace only uses it when it inserts
template <typename M>
std::pair<iterator, bool> insert_or_assign(const Key& key, M&& value)
{
		auto result = try_emplace_key(key, std::forward<M>(value));
		if (!result.second){
				result.first->second = std::forward<M>(value);
		}
		return result;
}

template <typename M>
std::pair<iterator, bool> insert_or_assign(Key&& key, M&& value)
{
		auto result = try_emplace_key(std::move(key), std::forward<M>(value));
		if (!result.second){
				result.first->second = std::forward<M>(value);
		}
		return result;
}

// returns the value for key, inserting a value-initialized T first if needed
T& operator[](const Key& key)
{
		return try_emplace_key(key).first->second;
}

T& operator[](Key&& key)
{
		return try_emplace_key(std::move(key)).first->second;
}

bool contains(const Key& key) const
{
		return find(key) != end();
}

// keys are unique, so this is 0 or 1
size_type count(const Key& key) const
{
		return contains(key) ? 1 : 0;
}

T& at(const Key& key)
{
		auto it = find(key);
		if (it == end()){
				throw std::out_of_range("ricc::unordered_map::at: key not found");
		}
		return it->second;
}

const T& at(const Key& key) const
{
		auto it = find(key);
		if (it == end()){
				throw std::out_of_range("ricc::unordered_map::at: key not found");
		}
		return it->second;
}

// removes the element pos points at and returns the one after it
iterator erase(const_iterator pos)
{
		Node* node = pos.curr;
		iterator next{node->next,&buckets,pos.index};

		// walk to the pointer that points at node (bucket head or a ->next)
		Node** link = &buckets[pos.index];
		while (*link != node){
				link = &(*link)->next;
		}
		*link = node->next;
		delete node;
		--size_;
		return next;
}

iterator erase(iterator pos)
{
		return erase(const_iterator{pos});
}

// returns how many elements were removed (0 or 1)
size_type erase(const Key& key)
{
		auto it = find(key);
		if (it == end()){
				return 0;
		}
		erase(it);
		return 1;
}

// same keys with the same values; the order doesn't matter
friend bool operator==(const unordered_map& a, const unordered_map& b)
{
		if (a.size_ != b.size_){
				return false;
		}
		for (const auto& kv : a){
				auto it = b.find(kv.first);
				if (it == b.end() || !(it->second == kv.second)){
						return false;
				}
		}
		return true;
}
};

}
