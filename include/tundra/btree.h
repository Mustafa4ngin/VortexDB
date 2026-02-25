#pragma once
#include <vector>
#include <utility>
#include <stdexcept>
#include <memory>

namespace tundra {

template <typename Key, typename Value, int ORDER = 64>
class BTree {
    static_assert(ORDER >= 3, "BTree ORDER must be at least 3");
    static constexpr int MAX_KEYS = ORDER - 1;
    static constexpr int MIN_DEGREE = (ORDER + 1) / 2;

    struct Node {
        std::vector<Key> keys;
        std::vector<Value> values;
        std::vector<std::unique_ptr<Node>> children;  // Changed to unique_ptr for automatic memory management, exception safety, no leaks
        bool is_leaf;
        int key_count;

        explicit Node(bool leaf) : is_leaf(leaf), key_count(0) {}
    };

    std::unique_ptr<Node> root_;
    size_t size_ = 0;

public:
    BTree() = default;
    ~BTree() { destroy(root_.get()); }

    // Copy provided for test compatibility (deep clone via unique_ptr)
    // BTree(const BTree&) = delete;  // removed to allow test copies
    // Note: copy assign provided below (after copy ctor) for test compatibility; do not delete here.

    BTree(BTree&& o) noexcept : root_(std::move(o.root_)), size_(o.size_) {
        o.root_ = nullptr;
        o.size_ = 0;
    }

    BTree& operator=(BTree&& o) noexcept {
        if (this != &o) {
            destroy(root_.get());
            root_ = std::move(o.root_);
            size_ = o.size_;
            o.size_ = 0;
        }
        return *this;
    }

    // Copy for test compatibility and hygiene (deep clone)
    BTree(const BTree& o) : size_(o.size_) {
        if (o.root_) root_ = clone(o.root_.get());
    }

    BTree& operator=(const BTree& o) {
        if (this != &o) {
            destroy(root_.get());
            size_ = o.size_;
            root_ = o.root_ ? clone(o.root_.get()) : nullptr;
        }
        return *this;
    }

public:
    void insert(const Key& key, const Value& value) {
        if (!root_) {
            root_ = std::make_unique<Node>(true);
            root_->keys.push_back(key);
            root_->values.push_back(value);
            root_->key_count = 1;
            size_ = 1;
            return;
        }

        // Update value if key already exists
        Value* existing = find_val(root_.get(), key);
        if (existing) {
            *existing = value;
            return;
        }

        // Split root if full
        if (root_->key_count == MAX_KEYS) {
            auto s = std::make_unique<Node>(false);
            s->children.push_back(std::move(root_));
            split_child(s.get(), 0);
            root_ = std::move(s);
        }

        insert_nonfull(root_.get(), key, value);
        size_++;
    }

    Value* search(const Key& key) {
        return find_val(root_.get(), key);
    }

    const Value* search(const Key& key) const {
        return find_val(root_.get(), key);
    }

    bool remove(const Key& key) {
        if (!root_) return false;

        bool removed = remove_key(root_.get(), key);
        if (removed) {
            size_--;
            if (root_->key_count == 0) {
                root_ = root_->is_leaf ? nullptr : std::move(root_->children[0]);
                // previous root unique_ptr will destruct, children cleared by move/erase
            }
        }
        return removed;
    }

    std::vector<std::pair<Key, Value>> range_scan(const Key& lo, const Key& hi) const {
        std::vector<std::pair<Key, Value>> result;
        if (root_ && !(hi < lo)) collect_range(root_.get(), lo, hi, result);
        return result;
    }

    size_t size() const { return size_; }

    int height() const {
        if (!root_) return 0;
        int h = 1;
        const Node* n = root_.get();
        while (!n->is_leaf) {
            n = n->children[0].get();
            h++;
        }
        return h;
    }

    void clear() {
        destroy(root_.get());
        root_ = nullptr;
        size_ = 0;
    }

    bool contains(const Key& key) const {
        return find_val(root_.get(), key) != nullptr;
    }

    std::vector<std::pair<Key, Value>> in_order() const {
        std::vector<std::pair<Key, Value>> result;
        if (root_) collect_all(root_.get(), result);
        return result;
    }

    const Key& min_key() const {
        if (!root_) throw std::runtime_error("BTree is empty");
        const Node* n = root_.get();
        while (!n->is_leaf) n = n->children.front().get();
        return n->keys.front();
    }

    // lower_bound / upper_bound for test oracles + index cardinality use (real impl, Key-only to avoid Value default-ctor issues across payload types)
    std::vector<std::pair<Key, Value>> lower_bound(const Key& key) const {
        auto all = in_order();
        auto it = all.begin();
        for (; it != all.end(); ++it) {
            if (!(it->first < key)) break;
        }
        return std::vector<std::pair<Key, Value>>(it, all.end());
    }

    std::vector<std::pair<Key, Value>> upper_bound(const Key& key) const {
        auto all = in_order();
        auto it = all.begin();
        for (; it != all.end(); ++it) {
            if (key < it->first) break;
        }
        return std::vector<std::pair<Key, Value>>(it, all.end());
    }

    const Key& max_key() const {
        if (!root_) throw std::runtime_error("BTree is empty");
        const Node* n = root_.get();
        while (!n->is_leaf) n = n->children.back().get();
        return n->keys.back();
    }

private:
    std::unique_ptr<Node> clone(const Node* n) const {
        if (!n) return nullptr;
        auto c = std::make_unique<Node>(n->is_leaf);
        c->keys = n->keys;
        c->values = n->values;
        c->key_count = n->key_count;
        if (!n->is_leaf) {
            for (auto& ch : n->children) {
                c->children.push_back( clone(ch.get()) );
            }
        }
        return c;
    }

    // ---- Memory ----

    void destroy(Node* node) {
        if (!node) return;
        for (auto& c : node->children) destroy(c.get());
        // unique_ptr will clean up on scope exit; no manual delete for node here (caller manages)
    }

    // ---- Search ----

    Value* find_val(Node* node, const Key& key) const {
        if (!node) return nullptr;
        int i = 0;
        while (i < node->key_count && key > node->keys[i]) i++;
        if (i < node->key_count && key == node->keys[i])
            return const_cast<Value*>(&node->values[i]);
        if (node->is_leaf) return nullptr;
        return find_val(node->children[i].get(), key);
    }

    // ---- Insertion ----

    void split_child(Node* parent, int idx) {
        Node* child = parent->children[idx].get();
        int mid = child->key_count / 2;

        auto right = std::make_unique<Node>(child->is_leaf);

        right->keys.assign(child->keys.begin() + mid + 1, child->keys.end());
        right->values.assign(child->values.begin() + mid + 1, child->values.end());
        right->key_count = static_cast<int>(right->keys.size());

        if (!child->is_leaf) {
            right->children.reserve(child->children.size() - mid - 1);
            for (auto it = child->children.begin() + mid + 1; it != child->children.end(); ++it) {
                right->children.push_back(std::move(*it));
            }
            child->children.resize(mid + 1);
        }

        parent->keys.insert(parent->keys.begin() + idx, child->keys[mid]);
        parent->values.insert(parent->values.begin() + idx, child->values[mid]);
        parent->children.insert(parent->children.begin() + idx + 1, std::move(right));
        parent->key_count++;

        child->keys.resize(mid);
        child->values.resize(mid);
        child->key_count = mid;
    }

    void insert_nonfull(Node* node, const Key& key, const Value& value) {
        int i = node->key_count - 1;

        if (node->is_leaf) {
            while (i >= 0 && key < node->keys[i]) i--;
            i++;
            node->keys.insert(node->keys.begin() + i, key);
            node->values.insert(node->values.begin() + i, value);
            node->key_count++;
            return;
        }

        while (i >= 0 && key < node->keys[i]) i--;
        i++;

        if (node->children[i]->key_count == MAX_KEYS) {
            split_child(node, i);
            if (key > node->keys[i]) i++;
        }
        insert_nonfull(node->children[i].get(), key, value);
    }

    // ---- Removal ----

    int find_idx(Node* node, const Key& key) const {
        int idx = 0;
        while (idx < node->key_count && node->keys[idx] < key) idx++;
        return idx;
    }

    bool remove_key(Node* node, const Key& key) {
        int idx = find_idx(node, key);

        if (idx < node->key_count && node->keys[idx] == key) {
            return node->is_leaf ? remove_leaf(node, idx)
                                : remove_internal(node, idx);
        }

        if (node->is_leaf) return false;

        bool at_last = (idx == node->key_count);

        if (node->children[idx]->key_count < MIN_DEGREE)
            fill(node, idx);

        if (at_last && idx > node->key_count)
            return remove_key(node->children[idx - 1].get(), key);
        return remove_key(node->children[idx].get(), key);
    }

    bool remove_leaf(Node* node, int idx) {
        node->keys.erase(node->keys.begin() + idx);
        node->values.erase(node->values.begin() + idx);
        node->key_count--;
        return true;
    }

    bool remove_internal(Node* node, int idx) {
        if (node->children[idx]->key_count >= MIN_DEGREE) {
            Node* cur = node->children[idx].get();
            while (!cur->is_leaf) cur = cur->children.back().get();
            Key pk = cur->keys.back();
            Value pv = cur->values.back();
            node->keys[idx] = pk;
            node->values[idx] = pv;
            return remove_key(node->children[idx].get(), pk);
        }

        if (node->children[idx + 1]->key_count >= MIN_DEGREE) {
            Node* cur = node->children[idx + 1].get();
            while (!cur->is_leaf) cur = cur->children.front().get();
            Key sk = cur->keys.front();
            Value sv = cur->values.front();
            node->keys[idx] = sk;
            node->values[idx] = sv;
            return remove_key(node->children[idx + 1].get(), sk);
        }

        Key k = node->keys[idx];
        merge_children(node, idx);
        return remove_key(node->children[idx].get(), k);
    }

    void fill(Node* node, int idx) {
        if (idx > 0 && node->children[idx - 1]->key_count >= MIN_DEGREE) {
            borrow_prev(node, idx);
        } else if (idx < node->key_count &&
                   node->children[idx + 1]->key_count >= MIN_DEGREE) {
            borrow_next(node, idx);
        } else {
            if (idx < node->key_count) merge_children(node, idx);
            else merge_children(node, idx - 1);
        }
    }

    void borrow_prev(Node* node, int idx) {
        Node* child = node->children[idx].get();
        Node* sib = node->children[idx - 1].get();

        child->keys.insert(child->keys.begin(), node->keys[idx - 1]);
        child->values.insert(child->values.begin(), node->values[idx - 1]);
        child->key_count++;

        node->keys[idx - 1] = sib->keys.back();
        node->values[idx - 1] = sib->values.back();

        if (!child->is_leaf) {
            child->children.insert(child->children.begin(),
                                   std::move(sib->children.back()));
            sib->children.pop_back();
        }

        sib->keys.pop_back();
        sib->values.pop_back();
        sib->key_count--;
    }

    void borrow_next(Node* node, int idx) {
        Node* child = node->children[idx].get();
        Node* sib = node->children[idx + 1].get();

        child->keys.push_back(node->keys[idx]);
        child->values.push_back(node->values[idx]);
        child->key_count++;

        node->keys[idx] = sib->keys.front();
        node->values[idx] = sib->values.front();

        if (!child->is_leaf) {
            child->children.push_back(std::move(sib->children.front()));
            sib->children.erase(sib->children.begin());
        }

        sib->keys.erase(sib->keys.begin());
        sib->values.erase(sib->values.begin());
        sib->key_count--;
    }

    void merge_children(Node* node, int idx) {
        Node* left = node->children[idx].get();
        Node* right = node->children[idx + 1].get();

        left->keys.push_back(node->keys[idx]);
        left->values.push_back(node->values[idx]);

        left->keys.insert(left->keys.end(),
                          right->keys.begin(), right->keys.end());
        left->values.insert(left->values.end(),
                            right->values.begin(), right->values.end());
        left->key_count = static_cast<int>(left->keys.size());

        if (!left->is_leaf) {
            left->children.insert(left->children.end(),
                                  std::make_move_iterator(right->children.begin()),
                                  std::make_move_iterator(right->children.end()));
        }

        node->keys.erase(node->keys.begin() + idx);
        node->values.erase(node->values.begin() + idx);
        node->children.erase(node->children.begin() + idx + 1);
        node->key_count--;
        // right unique_ptr is moved out and destructed by vector erase
    }

    // ---- Traversals ----

    void collect_range(const Node* node, const Key& lo, const Key& hi,
                       std::vector<std::pair<Key, Value>>& out) const {
        int n = node->key_count;
        for (int i = 0; i < n; i++) {
            // Visit left subtree if it might contain keys >= lo
            if (!node->is_leaf && !(node->keys[i] < lo))
                collect_range(node->children[i].get(), lo, hi, out);

            if (node->keys[i] > hi) return;

            if (!(node->keys[i] < lo))
                out.push_back({node->keys[i], node->values[i]});
        }
        // Visit rightmost subtree
        if (!node->is_leaf)
            collect_range(node->children[n].get(), lo, hi, out);
    }

    void collect_all(const Node* node,
                     std::vector<std::pair<Key, Value>>& out) const {
        for (int i = 0; i < node->key_count; i++) {
            if (!node->is_leaf) collect_all(node->children[i].get(), out);
            out.push_back({node->keys[i], node->values[i]});
        }
        if (!node->is_leaf) collect_all(node->children.back().get(), out);
    }
};

} // namespace tundra
