#pragma once

#include "containers/our_string.h"
#include "containers/our_vector.h"

#include <cstddef>

namespace oursql {

class BulkLoadBPlusTree {
public:
    struct Entry {
        OurString key;
        std::size_t row_index = 0;
    };

    BulkLoadBPlusTree() = default;

    BulkLoadBPlusTree(const BulkLoadBPlusTree& other) {
        for (std::size_t i = 0; i < other.entries_.size(); ++i) {
            entries_.push_back(other.entries_[i]);
        }
        rebuild_tree();
    }

    BulkLoadBPlusTree(BulkLoadBPlusTree&& other) noexcept
        : entries_(static_cast<OurVector<Entry>&&>(other.entries_)),
          root_(other.root_),
          first_leaf_(other.first_leaf_) {
        other.root_ = nullptr;
        other.first_leaf_ = nullptr;
    }

    ~BulkLoadBPlusTree() {
        destroy_tree(root_);
    }

    BulkLoadBPlusTree& operator=(BulkLoadBPlusTree other) noexcept {
        swap(other);
        return *this;
    }

    bool insert(const OurString& key, std::size_t row_index) {
        std::size_t pos = lower_bound(key);
        if (pos < entries_.size() && entries_[pos].key == key) {
            return false;
        }
        entries_.push_back(Entry{});
        for (std::size_t i = entries_.size() - 1; i > pos; --i) {
            entries_[i] = entries_[i - 1];
        }
        entries_[pos] = Entry{key, row_index};
        rebuild_tree();
        return true;
    }

    bool find(const OurString& key, std::size_t& row_index) const {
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

    bool remove(const OurString& key) {
        std::size_t pos = lower_bound(key);
        if (pos >= entries_.size() || entries_[pos].key != key) {
            return false;
        }
        entries_.erase(pos);
        rebuild_tree();
        return true;
    }

    void clear() {
        entries_.clear();
        rebuild_tree();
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
        OurVector<OurString> keys;
        OurVector<Entry> entries;
        OurVector<Node*> children;
        Node* next = nullptr;
    };

    void swap(BulkLoadBPlusTree& other) noexcept {
        entries_.swap(other.entries_);
        Node* tmp_root = root_;
        root_ = other.root_;
        other.root_ = tmp_root;
        Node* tmp_leaf = first_leaf_;
        first_leaf_ = other.first_leaf_;
        other.first_leaf_ = tmp_leaf;
    }

    std::size_t lower_bound(const OurString& key) const {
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

    void rebuild_tree() {
        destroy_tree(root_);
        root_ = nullptr;
        first_leaf_ = nullptr;

        if (entries_.empty()) {
            return;
        }

        OurVector<Node*> level;
        Node* previous_leaf = nullptr;
        for (std::size_t i = 0; i < entries_.size();) {
            Node* leaf = new Node();
            leaf->is_leaf = true;
            std::size_t end = i + leaf_order;
            if (end > entries_.size()) {
                end = entries_.size();
            }
            for (; i < end; ++i) {
                leaf->entries.push_back(entries_[i]);
            }
            leaf->keys.push_back(leaf->entries[0].key);
            if (previous_leaf != nullptr) {
                previous_leaf->next = leaf;
            } else {
                first_leaf_ = leaf;
            }
            previous_leaf = leaf;
            level.push_back(leaf);
        }

        while (level.size() > 1) {
            OurVector<Node*> next_level;
            for (std::size_t i = 0; i < level.size();) {
                Node* parent = new Node();
                parent->is_leaf = false;
                std::size_t end = i + internal_order;
                if (end > level.size()) {
                    end = level.size();
                }
                for (; i < end; ++i) {
                    parent->children.push_back(level[i]);
                    parent->keys.push_back(first_key(level[i]));
                }
                next_level.push_back(parent);
            }
            level = next_level;
        }

        root_ = level[0];
    }

    const Node* find_leaf(const OurString& key) const {
        const Node* node = root_;
        while (node != nullptr && !node->is_leaf) {
            std::size_t child_index = 0;
            for (std::size_t i = 0; i < node->keys.size(); ++i) {
                if (!node->keys[i].less_than(key) && node->keys[i] != key) {
                    break;
                }
                child_index = i;
            }
            node = node->children[child_index];
        }
        return node;
    }

    OurString first_key(const Node* node) const {
        const Node* current = node;
        while (current != nullptr && !current->is_leaf) {
            current = current->children[0];
        }
        if (current == nullptr || current->entries.empty()) {
            return "";
        }
        return current->entries[0].key;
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
