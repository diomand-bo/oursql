#pragma once

#include "index/bplus_tree.h"

namespace oursql {

class Index {
public:
    using Entry = BPlusTree::Entry;

    bool insert(const IndexKey& key, std::size_t row_index) {
        return tree_.insert(key, row_index);
    }

    bool find(const IndexKey& key, std::size_t& row_index) const {
        return tree_.find(key, row_index);
    }

    bool remove(const IndexKey& key) {
        return tree_.remove(key);
    }

    void clear() {
        tree_.clear();
    }

    std::size_t size() const {
        return tree_.size();
    }

    const Entry& at(std::size_t index) const {
        return tree_.at(index);
    }

    void find_less_than(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        tree_.find_less_than(key, row_indexes);
    }

    void find_less_equal(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        tree_.find_less_equal(key, row_indexes);
    }

    void find_greater_than(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        tree_.find_greater_than(key, row_indexes);
    }

    void find_greater_equal(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        tree_.find_greater_equal(key, row_indexes);
    }

    void find_not_equal(const IndexKey& key, OurVector<std::size_t>& row_indexes) const {
        tree_.find_not_equal(key, row_indexes);
    }

private:
    BPlusTree tree_;
};

} // namespace oursql
