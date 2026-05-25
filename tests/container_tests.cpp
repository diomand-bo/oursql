#include "containers/our_string.h"
#include "containers/our_vector.h"
#include "common/protocol.h"
#include "index/bulk_load_bplus_tree.h"
#include "index/bplus_tree.h"

#include <cstdio>
#include <iostream>
#include <stdexcept>

namespace {

void require_true(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_our_string() {
    oursql::OurString text("Our");
    text.append("SQL");
    text.push_back('!');

    require_true(text.size() == 7, "OurString size failed");
    require_true(text == oursql::OurString("OurSQL!"), "OurString append failed");
    require_true(text.at(3) == 'S', "OurString at failed");

    oursql::OurString copied = text;
    require_true(copied == text, "OurString copy failed");

    oursql::OurString moved = static_cast<oursql::OurString&&>(copied);
    require_true(moved == oursql::OurString("OurSQL!"), "OurString move failed");
    require_true(oursql::OurString("age") != oursql::OurString("remark"), "OurString equality length check failed");
    require_true(oursql::OurString("age").find("0") == oursql::OurString::npos, "OurString find false positive failed");
    require_true(oursql::OurString("age\n0\n").find("0") != oursql::OurString::npos, "OurString find single char failed");
}

void test_our_vector_int() {
    oursql::OurVector<int> values;
    for (int i = 0; i < 10; ++i) {
        values.push_back(i * 2);
    }

    require_true(values.size() == 10, "OurVector push_back size failed");
    require_true(values[3] == 6, "OurVector operator[] failed");
    require_true(values.back() == 18, "OurVector back failed");

    values.pop_back();
    require_true(values.size() == 9, "OurVector pop_back failed");

    oursql::OurVector<int> copied = values;
    require_true(copied.size() == values.size(), "OurVector copy size failed");
    require_true(copied[8] == 16, "OurVector copy value failed");
}

void test_our_vector_string() {
    oursql::OurVector<oursql::OurString> names;
    names.emplace_back("Alice");
    names.emplace_back("Bob");

    require_true(names.size() == 2, "OurVector<OurString> size failed");
    require_true(names[1] == oursql::OurString("Bob"), "OurVector<OurString> value failed");
}

void test_bplus_tree_bulk_load() {
    oursql::BulkLoadBPlusTree tree;
    for (int i = 20; i >= 1; --i) {
        char key[16]{};
        std::snprintf(key, sizeof(key), "%02d", i);
        require_true(tree.insert(oursql::OurString(key), static_cast<std::size_t>(i * 10)), "BulkLoadBPlusTree insert failed");
    }

    require_true(tree.size() == 20, "BulkLoadBPlusTree size failed");
    require_true(tree.height() > 1, "BulkLoadBPlusTree height failed");
    require_true(tree.leaf_count() == 5, "BulkLoadBPlusTree leaf count failed");

    std::size_t row = 0;
    require_true(tree.find("01", row) && row == 10, "BulkLoadBPlusTree find first key failed");
    require_true(tree.find("13", row) && row == 130, "BulkLoadBPlusTree find middle key failed");
    require_true(tree.find("20", row) && row == 200, "BulkLoadBPlusTree find last key failed");
    require_true(!tree.find("99", row), "BulkLoadBPlusTree missing key failed");
    require_true(!tree.insert("13", 999), "BulkLoadBPlusTree duplicate insert failed");
    require_true(tree.remove("13"), "BulkLoadBPlusTree remove failed");
    require_true(!tree.find("13", row), "BulkLoadBPlusTree remove lookup failed");
}

void test_bplus_tree_dynamic_insert() {
    oursql::BPlusTree tree;
    for (int i = 20; i >= 1; --i) {
        require_true(tree.insert(oursql::IndexKey::from_int(i), static_cast<std::size_t>(i * 10)), "BPlusTree dynamic insert failed");
    }

    require_true(tree.size() == 20, "BPlusTree dynamic size failed");
    require_true(tree.height() > 1, "BPlusTree dynamic height failed");
    require_true(tree.leaf_count() > 1, "BPlusTree dynamic leaf count failed");

    for (int i = 1; i <= 20; ++i) {
        std::size_t row = 0;
        require_true(tree.find(oursql::IndexKey::from_int(i), row) && row == static_cast<std::size_t>(i * 10), "BPlusTree dynamic find failed");
    }

    std::size_t row = 0;
    require_true(!tree.find(oursql::IndexKey::from_int(99), row), "BPlusTree dynamic missing key failed");
    require_true(!tree.insert(oursql::IndexKey::from_int(13), 999), "BPlusTree dynamic duplicate insert failed");
    require_true(tree.remove(oursql::IndexKey::from_int(13)), "BPlusTree dynamic remove failed");
    require_true(!tree.find(oursql::IndexKey::from_int(13), row), "BPlusTree dynamic remove lookup failed");
    require_true(tree.at(0).key == oursql::IndexKey::from_int(1), "BPlusTree int key order first failed");
    require_true(tree.at(9).key == oursql::IndexKey::from_int(10), "BPlusTree int key numeric order failed");

    oursql::BPlusTree names;
    require_true(names.insert(oursql::IndexKey::from_string("Tom"), 1), "BPlusTree string insert Tom failed");
    require_true(names.insert(oursql::IndexKey::from_string("Alice"), 2), "BPlusTree string insert Alice failed");
    require_true(names.insert(oursql::IndexKey::from_string("Bob"), 3), "BPlusTree string insert Bob failed");
    require_true(names.at(0).key == oursql::IndexKey::from_string("Alice"), "BPlusTree string order first failed");
    require_true(names.at(2).key == oursql::IndexKey::from_string("Tom"), "BPlusTree string order last failed");
}

void test_bplus_tree_range_scan() {
    oursql::BPlusTree tree;
    for (int i = 1; i <= 10; ++i) {
        require_true(tree.insert(oursql::IndexKey::from_int(i), static_cast<std::size_t>(i * 100)), "BPlusTree range insert failed");
    }

    oursql::OurVector<std::size_t> less;
    tree.find_less_than(oursql::IndexKey::from_int(4), less);
    require_true(less.size() == 3, "BPlusTree less-than range size failed");
    require_true(less[0] == 100 && less[2] == 300, "BPlusTree less-than range order failed");

    oursql::OurVector<std::size_t> greater;
    tree.find_greater_than(oursql::IndexKey::from_int(8), greater);
    require_true(greater.size() == 2, "BPlusTree greater-than range size failed");
    require_true(greater[0] == 900 && greater[1] == 1000, "BPlusTree greater-than range order failed");

    oursql::OurVector<std::size_t> less_equal;
    tree.find_less_equal(oursql::IndexKey::from_int(4), less_equal);
    require_true(less_equal.size() == 4, "BPlusTree less-equal range size failed");
    require_true(less_equal[3] == 400, "BPlusTree less-equal range order failed");

    oursql::OurVector<std::size_t> greater_equal;
    tree.find_greater_equal(oursql::IndexKey::from_int(8), greater_equal);
    require_true(greater_equal.size() == 3, "BPlusTree greater-equal range size failed");
    require_true(greater_equal[0] == 800 && greater_equal[2] == 1000, "BPlusTree greater-equal range order failed");

    oursql::OurVector<std::size_t> not_equal;
    tree.find_not_equal(oursql::IndexKey::from_int(8), not_equal);
    require_true(not_equal.size() == 9, "BPlusTree not-equal range size failed");
}

void test_bplus_tree_dynamic_delete_rebalance() {
    oursql::BPlusTree tree;
    for (int i = 1; i <= 40; ++i) {
        require_true(tree.insert(oursql::IndexKey::from_int(i), static_cast<std::size_t>(i + 1000)), "BPlusTree delete setup insert failed");
    }
    require_true(tree.height() > 1, "BPlusTree delete setup height failed");

    const int removals[] = {1, 2, 3, 4, 5, 6, 20, 21, 22, 23, 24, 25, 40, 39, 38, 37, 36, 35};
    for (int key : removals) {
        require_true(tree.remove(oursql::IndexKey::from_int(key)), "BPlusTree rebalance remove failed");
        std::size_t row = 0;
        require_true(!tree.find(oursql::IndexKey::from_int(key), row), "BPlusTree removed key still found");
    }

    for (int i = 1; i <= 40; ++i) {
        bool removed = false;
        for (int key : removals) {
            if (key == i) {
                removed = true;
                break;
            }
        }
        std::size_t row = 0;
        if (removed) {
            require_true(!tree.find(oursql::IndexKey::from_int(i), row), "BPlusTree removed key reappeared");
        } else {
            require_true(tree.find(oursql::IndexKey::from_int(i), row) && row == static_cast<std::size_t>(i + 1000), "BPlusTree remaining key lost after rebalance");
        }
    }

    for (int i = 1; i <= 40; ++i) {
        tree.remove(oursql::IndexKey::from_int(i));
    }
    require_true(tree.size() == 0, "BPlusTree remove all size failed");
    require_true(tree.height() == 0, "BPlusTree remove all height failed");
    require_true(tree.leaf_count() == 0, "BPlusTree remove all leaves failed");
}

void test_json_protocol() {
    oursql::OurString sql("select * from student where name = 'Alice';\n");
    oursql::OurString request = oursql::protocol::make_request_json(sql);
    oursql::OurString parsed;
    require_true(oursql::protocol::parse_request_json(request, parsed), "JSON request parse failed");
    require_true(parsed == sql, "JSON request roundtrip failed");

    oursql::OurString result("id | name\n1 | Alice\n1 row(s)\n");
    oursql::OurString response = oursql::protocol::make_response_json(result);
    require_true(oursql::protocol::response_text_from_json(response) == result, "JSON response text roundtrip failed");
    require_true(response.find("\"columns\":[\"id\",\"name\"]") != oursql::OurString::npos, "JSON response columns failed");
    require_true(response.find("\"rows\":[[\"1\",\"Alice\"]]") != oursql::OurString::npos, "JSON response rows failed");

    oursql::OurString error = oursql::protocol::make_response_json("ERROR: duplicate primary key\n");
    require_true(oursql::protocol::response_text_from_json(error) == "ERROR: duplicate primary key\n", "JSON error response failed");
}

} // namespace

int main() {
    try {
        test_our_string();
        test_our_vector_int();
        test_our_vector_string();
        test_bplus_tree_bulk_load();
        test_bplus_tree_dynamic_insert();
        test_bplus_tree_range_scan();
        test_bplus_tree_dynamic_delete_rebalance();
        test_json_protocol();
        std::cout << "container tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "container test failed: " << e.what() << "\n";
        return 1;
    }
}
