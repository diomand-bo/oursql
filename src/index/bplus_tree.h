#pragma once

#include "containers/our_string.h"
#include "containers/our_vector.h"

#include <cstddef>

namespace oursql {

enum class IndexKeyType { Int, Double, String };

struct IndexKeyPart {
    IndexKeyType type = IndexKeyType::String;
    int int_value = 0;
    double double_value = 0.0;
    OurString string_value;
};

class IndexKey {
public:
    static IndexKey from_int(int value) {
        IndexKey key;
        key.push_int(value);
        return key;
    }

    static IndexKey from_string(const OurString& value) {
        IndexKey key;
        key.push_string(value);
        return key;
    }

    static IndexKey from_double(double value) {
        IndexKey key;
        key.push_double(value);
        return key;
    }

    void push_int(int value) {
        IndexKeyPart part;
        part.type = IndexKeyType::Int;
        part.int_value = value;
        parts_.push_back(part);
    }

    void push_string(const OurString& value) {
        IndexKeyPart part;
        part.type = IndexKeyType::String;
        part.string_value = value;
        parts_.push_back(part);
    }

    void push_double(double value) {
        IndexKeyPart part;
        part.type = IndexKeyType::Double;
        part.double_value = value;
        parts_.push_back(part);
    }

    std::size_t size() const {
        return parts_.size();
    }

    const IndexKeyPart& part(std::size_t index) const {
        return parts_.at(index);
    }

    bool less_than(const IndexKey& other) const {
        std::size_t count = parts_.size() < other.parts_.size() ? parts_.size() : other.parts_.size();
        for (std::size_t i = 0; i < count; ++i) {
            const IndexKeyPart& left = parts_[i];
            const IndexKeyPart& right = other.parts_[i];
            if (left.type != right.type) {
                return static_cast<int>(left.type) < static_cast<int>(right.type);
            }
            if (left.type == IndexKeyType::Int) {
                if (left.int_value != right.int_value) {
                    return left.int_value < right.int_value;
                }
            } else if (left.type == IndexKeyType::Double) {
                if (left.double_value != right.double_value) {
                    return left.double_value < right.double_value;
                }
            } else {
                int cmp = left.string_value.compare(right.string_value);
                if (cmp != 0) {
                    return cmp < 0;
                }
            }
        }
        return parts_.size() < other.parts_.size();
    }

    bool operator==(const IndexKey& other) const {
        if (parts_.size() != other.parts_.size()) {
            return false;
        }
        for (std::size_t i = 0; i < parts_.size(); ++i) {
            const IndexKeyPart& left = parts_[i];
            const IndexKeyPart& right = other.parts_[i];
            if (left.type != right.type) {
                return false;
            }
            if (left.type == IndexKeyType::Int) {
                if (left.int_value != right.int_value) {
                    return false;
                }
            } else if (left.type == IndexKeyType::Double) {
                if (left.double_value != right.double_value) {
                    return false;
                }
            } else if (left.string_value != right.string_value) {
                return false;
            }
        }
        return true;
    }

    bool operator!=(const IndexKey& other) const {
        return !(*this == other);
    }

private:
    OurVector<IndexKeyPart> parts_;
};

class BPlusTree {
public:
    struct Entry {
        IndexKey key;
        std::size_t row_index = 0;
    };

    BPlusTree() = default;

    BPlusTree(const BPlusTree& other) {
        copy_from(other);
    }

    BPlusTree(BPlusTree&& other) noexcept
        : entries_(static_cast<OurVector<Entry>&&>(other.entries_)),
          root_(other.root_),
          first_leaf_(other.first_leaf_) {
        other.root_ = nullptr;
        other.first_leaf_ = nullptr;
    }

    ~BPlusTree() {
        destroy_tree(root_);
    }

    BPlusTree& operator=(BPlusTree other) noexcept {
        swap(other);
        return *this;
    }

    bool insert(const IndexKey& key, std::size_t row_index) {
        std::size_t pos = lower_bound(key);
        if (pos < entries_.size() && entries_[pos].key == key) {
            return false;
        }
        Entry entry{key, row_index};
        insert_entry_at(entries_, pos, entry);
        insert_into_tree(entry);
        return true;
    }

    bool find(const IndexKey& key, std::size_t& row_index) const {
        if (root_ == nullptr) {
            return false;
        }
        const Node* leaf = find_leaf(key);
        if (leaf == nullptr) {
            return false;
        }
        for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
            if (leaf->entries[i].key == key) {
                row_index = leaf->entries[i].row_index;
                return true;
            }
        }
        return false;
    }

    void find_less_than(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        const Node* leaf = first_leaf_;
        while (leaf != nullptr) {
            for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
                if (!leaf->entries[i].key.less_than(key)) {
                    return;
                }
                row_indexes.push_back(leaf->entries[i].row_index);
            }
            leaf = leaf->next;
        }
    }

    void find_less_equal(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        const Node* leaf = first_leaf_;
        while (leaf != nullptr) {
            for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
                if (key.less_than(leaf->entries[i].key)) {
                    return;
                }
                row_indexes.push_back(leaf->entries[i].row_index);
            }
            leaf = leaf->next;
        }
    }

    void find_greater_than(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        const Node* leaf = find_leaf(key);
        while (leaf != nullptr) {
            for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
                if (key.less_than(leaf->entries[i].key)) {
                    row_indexes.push_back(leaf->entries[i].row_index);
                }
            }
            leaf = leaf->next;
        }
    }

    void find_greater_equal(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        const Node* leaf = find_leaf(key);
        while (leaf != nullptr) {
            for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
                if (!leaf->entries[i].key.less_than(key)) {
                    row_indexes.push_back(leaf->entries[i].row_index);
                }
            }
            leaf = leaf->next;
        }
    }

    void find_not_equal(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        const Node* leaf = first_leaf_;
        while (leaf != nullptr) {
            for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
                if (leaf->entries[i].key != key) {
                    row_indexes.push_back(leaf->entries[i].row_index);
                }
            }
            leaf = leaf->next;
        }
    }

    bool remove(const IndexKey& key) {
        std::size_t pos = lower_bound(key);
        if (pos >= entries_.size() || entries_[pos].key != key) {
            return false;
        }
        entries_.erase(pos);
        if (entries_.empty()) {
            clear();
            return true;
        }
        remove_from_tree(key);
        return true;
    }

    void clear() {
        entries_.clear();
        destroy_tree(root_);
        root_ = nullptr;
        first_leaf_ = nullptr;
    }

    std::size_t size() const {
        return entries_.size();
    }

    const Entry& at(std::size_t index) const {
        return entries_.at(index);
    }

    std::size_t height() const {
        std::size_t h = 0;
        const Node* node = root_;
        while (node != nullptr) {
            ++h;
            if (node->is_leaf || node->children.empty()) {
                break;
            }
            node = node->children[0];
        }
        return h;
    }

    std::size_t leaf_count() const {
        std::size_t count = 0;
        const Node* leaf = first_leaf_;
        while (leaf != nullptr) {
            ++count;
            leaf = leaf->next;
        }
        return count;
    }

private:
    static constexpr std::size_t leaf_order = 4;
    static constexpr std::size_t internal_order = 4;

    struct Node {
        bool is_leaf = true;
        OurVector<IndexKey> keys;
        OurVector<Entry> entries;
        OurVector<Node*> children;
        Node* parent = nullptr;
        Node* next = nullptr;
    };

    void swap(BPlusTree& other) noexcept {
        entries_.swap(other.entries_);
        Node* tmp_root = root_;
        root_ = other.root_;
        other.root_ = tmp_root;
        Node* tmp_leaf = first_leaf_;
        first_leaf_ = other.first_leaf_;
        other.first_leaf_ = tmp_leaf;
    }

    std::size_t lower_bound(const IndexKey& key) const {
        std::size_t left = 0;
        std::size_t right = entries_.size();
        while (left < right) {
            std::size_t mid = left + (right - left) / 2;
            if (entries_[mid].key.less_than(key)) {
                left = mid + 1;
            } else {
                right = mid;
            }
        }
        return left;
    }

    const Node* find_leaf(const IndexKey& key) const {
        const Node* node = root_;
        while (node != nullptr && !node->is_leaf) {
            std::size_t child_index = child_index_for_key(node, key);
            node = node->children[child_index];
        }
        return node;
    }

    Node* find_leaf(const IndexKey& key) {
        Node* node = root_;
        while (node != nullptr && !node->is_leaf) {
            std::size_t child_index = child_index_for_key(node, key);
            node = node->children[child_index];
        }
        return node;
    }

    std::size_t child_index_for_key(const Node* node, const IndexKey& key) const {
        std::size_t index = 0;
        while (index < node->keys.size() && !key.less_than(node->keys[index])) {
            ++index;
        }
        return index;
    }

    void insert_into_tree(const Entry& entry) {
        if (root_ == nullptr) {
            root_ = new Node();
            root_->is_leaf = true;
            root_->entries.push_back(entry);
            first_leaf_ = root_;
            return;
        }

        Node* leaf = find_leaf(entry.key);
        insert_entry_at(leaf->entries, leaf_entry_pos(leaf, entry.key), entry);
        if (leaf->entries.size() > leaf_order) {
            split_leaf(leaf);
        }
        refresh_keys_upward(leaf);
    }

    void split_leaf(Node* leaf) {
        Node* right = new Node();
        right->is_leaf = true;
        right->parent = leaf->parent;

        std::size_t split = leaf->entries.size() / 2;
        while (split < leaf->entries.size()) {
            right->entries.push_back(leaf->entries[split]);
            leaf->entries.erase(split);
        }

        right->next = leaf->next;
        leaf->next = right;

        insert_into_parent(leaf, right->entries[0].key, right);
    }

    void insert_into_parent(Node* left, const IndexKey& key, Node* right) {
        if (left->parent == nullptr) {
            Node* new_root = new Node();
            new_root->is_leaf = false;
            new_root->children.push_back(left);
            new_root->children.push_back(right);
            new_root->keys.push_back(key);
            left->parent = new_root;
            right->parent = new_root;
            root_ = new_root;
            return;
        }

        Node* parent = left->parent;
        std::size_t left_index = child_index(parent, left);
        insert_child_at(parent->children, left_index + 1, right);
        right->parent = parent;
        rebuild_internal_keys(parent);

        if (parent->children.size() > internal_order) {
            split_internal(parent);
        } else {
            refresh_keys_upward(parent);
        }
    }

    void split_internal(Node* node) {
        Node* right = new Node();
        right->is_leaf = false;
        right->parent = node->parent;

        std::size_t split = node->children.size() / 2;
        while (split < node->children.size()) {
            Node* child = node->children[split];
            child->parent = right;
            right->children.push_back(child);
            node->children.erase(split);
        }

        rebuild_internal_keys(node);
        rebuild_internal_keys(right);
        insert_into_parent(node, first_key(right), right);
    }

    void remove_from_tree(const IndexKey& key) {
        Node* leaf = find_leaf(key);
        if (leaf == nullptr) {
            return;
        }
        for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
            if (leaf->entries[i].key == key) {
                leaf->entries.erase(i);
                break;
            }
        }

        if (leaf == root_ && leaf->entries.empty()) {
            delete root_;
            root_ = nullptr;
            first_leaf_ = nullptr;
            return;
        }

        if (leaf->entries.size() < min_leaf_entries()) {
            rebalance_leaf(leaf);
            return;
        }

        refresh_keys_upward(leaf);
    }

    void rebalance_leaf(Node* leaf) {
        Node* parent = leaf->parent;
        if (parent == nullptr) {
            return;
        }

        std::size_t index = child_index(parent, leaf);
        Node* left = index > 0 ? parent->children[index - 1] : nullptr;
        Node* right = index + 1 < parent->children.size() ? parent->children[index + 1] : nullptr;

        if (left != nullptr && left->entries.size() > min_leaf_entries()) {
            insert_entry_at(leaf->entries, 0, left->entries.back());
            left->entries.pop_back();
            refresh_keys_upward(parent);
            return;
        }

        if (right != nullptr && right->entries.size() > min_leaf_entries()) {
            leaf->entries.push_back(right->entries[0]);
            right->entries.erase(0);
            refresh_keys_upward(parent);
            return;
        }

        if (left != nullptr) {
            for (std::size_t i = 0; i < leaf->entries.size(); ++i) {
                left->entries.push_back(leaf->entries[i]);
            }
            left->next = leaf->next;
            parent->children.erase(index);
            delete leaf;
            rebalance_internal_after_child_removed(parent);
            return;
        }

        if (right != nullptr) {
            for (std::size_t i = 0; i < right->entries.size(); ++i) {
                leaf->entries.push_back(right->entries[i]);
            }
            leaf->next = right->next;
            parent->children.erase(index + 1);
            delete right;
            rebalance_internal_after_child_removed(parent);
            return;
        }
    }

    void rebalance_internal_after_child_removed(Node* node) {
        if (node == nullptr) {
            return;
        }

        if (node == root_) {
            if (node->children.size() == 1) {
                Node* child = node->children[0];
                child->parent = nullptr;
                root_ = child;
                node->children.clear();
                delete node;
                return;
            }
            if (node->children.empty()) {
                delete node;
                root_ = nullptr;
                first_leaf_ = nullptr;
                return;
            }
            rebuild_internal_keys(node);
            return;
        }

        if (node->children.size() >= min_internal_children()) {
            rebuild_internal_keys(node);
            refresh_keys_upward(node->parent);
            return;
        }

        rebalance_internal(node);
    }

    void rebalance_internal(Node* node) {
        Node* parent = node->parent;
        if (parent == nullptr) {
            return;
        }

        std::size_t index = child_index(parent, node);
        Node* left = index > 0 ? parent->children[index - 1] : nullptr;
        Node* right = index + 1 < parent->children.size() ? parent->children[index + 1] : nullptr;

        if (left != nullptr && left->children.size() > min_internal_children()) {
            Node* borrowed = left->children.back();
            left->children.pop_back();
            borrowed->parent = node;
            insert_child_at(node->children, 0, borrowed);
            rebuild_internal_keys(left);
            rebuild_internal_keys(node);
            refresh_keys_upward(parent);
            return;
        }

        if (right != nullptr && right->children.size() > min_internal_children()) {
            Node* borrowed = right->children[0];
            right->children.erase(0);
            borrowed->parent = node;
            node->children.push_back(borrowed);
            rebuild_internal_keys(right);
            rebuild_internal_keys(node);
            refresh_keys_upward(parent);
            return;
        }

        if (left != nullptr) {
            for (std::size_t i = 0; i < node->children.size(); ++i) {
                node->children[i]->parent = left;
                left->children.push_back(node->children[i]);
            }
            node->children.clear();
            parent->children.erase(index);
            delete node;
            rebuild_internal_keys(left);
            rebalance_internal_after_child_removed(parent);
            return;
        }

        if (right != nullptr) {
            for (std::size_t i = 0; i < right->children.size(); ++i) {
                right->children[i]->parent = node;
                node->children.push_back(right->children[i]);
            }
            right->children.clear();
            parent->children.erase(index + 1);
            delete right;
            rebuild_internal_keys(node);
            rebalance_internal_after_child_removed(parent);
            return;
        }
    }

    IndexKey first_key(const Node* node) const {
        const Node* current = node;
        while (current != nullptr && !current->is_leaf) {
            current = current->children[0];
        }
        if (current == nullptr || current->entries.empty()) {
            return IndexKey();
        }
        return current->entries[0].key;
    }

    void rebuild_internal_keys(Node* node) {
        node->keys.clear();
        if (node->is_leaf) {
            return;
        }
        for (std::size_t i = 1; i < node->children.size(); ++i) {
            node->keys.push_back(first_key(node->children[i]));
        }
    }

    void refresh_keys_upward(Node* node) {
        while (node != nullptr) {
            if (!node->is_leaf) {
                rebuild_internal_keys(node);
            }
            node = node->parent;
        }
    }

    std::size_t leaf_entry_pos(const Node* leaf, const IndexKey& key) const {
        std::size_t pos = 0;
        while (pos < leaf->entries.size() && leaf->entries[pos].key.less_than(key)) {
            ++pos;
        }
        return pos;
    }

    std::size_t child_index(const Node* parent, const Node* child) const {
        for (std::size_t i = 0; i < parent->children.size(); ++i) {
            if (parent->children[i] == child) {
                return i;
            }
        }
        return parent->children.size();
    }

    static constexpr std::size_t min_leaf_entries() {
        return (leaf_order + 1) / 2;
    }

    static constexpr std::size_t min_internal_children() {
        return (internal_order + 1) / 2;
    }

    static void insert_entry_at(OurVector<Entry>& values, std::size_t pos, const Entry& entry) {
        values.push_back(Entry{});
        for (std::size_t i = values.size() - 1; i > pos; --i) {
            values[i] = values[i - 1];
        }
        values[pos] = entry;
    }

    static void insert_child_at(OurVector<Node*>& values, std::size_t pos, Node* child) {
        values.push_back(nullptr);
        for (std::size_t i = values.size() - 1; i > pos; --i) {
            values[i] = values[i - 1];
        }
        values[pos] = child;
    }

    void copy_from(const BPlusTree& other) {
        for (std::size_t i = 0; i < other.entries_.size(); ++i) {
            entries_.push_back(other.entries_[i]);
            insert_into_tree(other.entries_[i]);
        }
    }

    void destroy_tree(Node* node) {
        if (node == nullptr) {
            return;
        }
        if (!node->is_leaf) {
            for (std::size_t i = 0; i < node->children.size(); ++i) {
                destroy_tree(node->children[i]);
            }
        }
        delete node;
    }

    OurVector<Entry> entries_;
    Node* root_ = nullptr;
    Node* first_leaf_ = nullptr;
};

} // namespace oursql
