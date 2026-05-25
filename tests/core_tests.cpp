#include "core/oursql_core.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {

void require_contains(const oursql::OurString& actual, const char* expected) {
    if (actual.find(expected) == oursql::OurString::npos) {
        std::cerr << "Actual output:\n" << actual;
        std::cerr << "Expected fragment: " << expected << "\n";
        throw std::runtime_error("expected output to contain text");
    }
}

void require_not_contains(const oursql::OurString& actual, const char* unexpected) {
    if (actual.find(unexpected) != oursql::OurString::npos) {
        std::cerr << "Actual output:\n" << actual;
        throw std::runtime_error("expected output not to contain text");
    }
}

void require_true(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

fs::path test_root() {
    fs::path root = fs::temp_directory_path() / "oursql_core_tests";
    fs::remove_all(root);
    fs::create_directories(root);
    return root;
}

void test_database_and_table_flow(const fs::path& root) {
    oursql::Database db(root);

    require_contains(db.execute_sql("create database school;"), "OK");
    require_contains(db.execute_sql("show databases;"), "school");
    require_contains(db.execute_sql("show databases;"), "No | Database");
    require_contains(db.execute_sql("show databases;"), "1 | school");
    require_contains(db.execute_sql("use school;"), "Database changed");
    require_contains(db.execute_sql("create table student (id int primary key, name string);"), "OK");
    require_contains(db.execute_sql("show tables;"), "student");
    require_contains(db.execute_sql("show tables;"), "No | Tables_in_school");
    require_contains(db.execute_sql("show tables;"), "1 | student");
    require_contains(db.execute_sql("insert into student values (1, \"Alice\");"), "1 row(s) inserted");
    require_contains(db.execute_sql("insert into student values (2, \"Bob\"), (3, \"Cindy\");"), "2 row(s) inserted");
    require_contains(db.execute_sql("insert into student values (2, \"Duplicate\");"), "ERROR: duplicate primary key");
    require_true(fs::exists(root / "school" / "student.PRIMARY.idx"), "PRIMARY index file was not created");

    oursql::OurString selected = db.execute_sql("select name from student where id > 1;");
    require_contains(selected, "Bob");
    require_contains(selected, "Cindy");
    require_not_contains(selected, "Alice");
    require_contains(db.execute_sql("explain select name from student where id > 1;"), "INDEX SCAN student.PRIMARY");
    require_contains(db.execute_sql("explain select id from student where name = 'Bob';"), "TABLE SCAN student");
    require_contains(db.execute_sql("select name from student where id >= 2;"), "2 row(s)");
    require_contains(db.execute_sql("select name from student where id <= 2;"), "2 row(s)");
    require_contains(db.execute_sql("select name from student where id <> 2;"), "2 row(s)");

    require_contains(db.execute_sql("update student set name = \"Bobby\" where id = 2;"), "1 row(s) updated");
    require_contains(db.execute_sql("select name from student where id = 2;"), "Bobby");
    require_contains(db.execute_sql("update student set id = 3 where id = 2;"), "ERROR: duplicate primary key");
    require_contains(db.execute_sql("update student set name = \"Upper\" where id > 2;"), "1 row(s) updated");
    require_contains(db.execute_sql("select name from student where id = 3;"), "Upper");
    require_contains(db.execute_sql("delete student where id < 2;"), "1 row(s) deleted");
    require_contains(db.execute_sql("alter table student add age int;"), "OK");
    require_contains(db.execute_sql("alter table student add remark string;"), "OK");
    require_contains(db.execute_sql("alter table student add score double;"), "OK");
    require_contains(db.execute_sql("select age from student where id = 3;"), "0");
    require_contains(db.execute_sql("select remark from student where id = 3;"), "null");
    require_contains(db.execute_sql("select score from student where id = 3;"), "0.0");
    require_contains(db.execute_sql("select * from student;"), "2 row(s)");
}

void test_primary_key_forms(const fs::path& root) {
    oursql::Database db(root);
    require_contains(db.execute_sql("use school;"), "Database changed");

    require_contains(db.execute_sql("create table score (studentid int, courseid int, grade int, primary key (studentid, courseid));"), "OK");
    require_contains(db.execute_sql("insert into score values (1001, 1, 90);"), "1 row(s) inserted");
    require_contains(db.execute_sql("insert into score (courseid, grade, studentid) values (2, 85, 1001);"), "1 row(s) inserted");
    require_contains(db.execute_sql("insert into score values (1001, 1, 95);"), "ERROR: duplicate primary key");
    require_contains(db.execute_sql("insert into score (studentid, courseid) values (1002, 1);"), "1 row(s) inserted");
    require_contains(db.execute_sql("insert into score (studentid, missing) values (1003, 1);"), "ERROR: unknown column");
    require_contains(db.execute_sql("insert into score (studentid, studentid) values (1003, 1);"), "ERROR: duplicate insert column");
    require_contains(db.execute_sql("insert into score (studentid, courseid) values (1004);"), "ERROR: value count does not match column count");
    require_contains(db.execute_sql("explain select grade from score where studentid = 1001 and courseid = 2;"), "INDEX SCAN score.PRIMARY");
    require_contains(db.execute_sql("explain select grade from score where studentid = 1001;"), "TABLE SCAN score");
    require_contains(db.execute_sql("select grade from score where studentid = 1001 and courseid = 2;"), "85");
    require_contains(db.execute_sql("select grade from score where courseid = 2 and studentid = 1001 and grade > 80;"), "85");
    require_contains(db.execute_sql("select grade from score where studentid = 1001 and courseid = 2 and grade > 90;"), "0 row(s)");
    require_contains(db.execute_sql("update score set grade = 88 where studentid = 1001 and courseid = 2;"), "1 row(s) updated");
    require_contains(db.execute_sql("select grade from score where studentid = 1001 and courseid = 2;"), "88");
    require_contains(db.execute_sql("delete score where studentid = 1002 and courseid = 1;"), "1 row(s) deleted");
    require_contains(db.execute_sql("select * from score where studentid = 1002 and courseid = 1;"), "0 row(s)");
    require_true(fs::exists(root / "school" / "score.PRIMARY.idx"), "composite PRIMARY index file was not created");

    require_contains(db.execute_sql("create table teacher (id int, name string);"), "OK");
    require_contains(db.execute_sql("insert into teacher values (10, \"Tom\");"), "1 row(s) inserted");
    require_contains(db.execute_sql("alter table teacher add primary key (id);"), "OK");
    require_contains(db.execute_sql("insert into teacher values (10, \"Duplicate\");"), "ERROR: duplicate primary key");
    require_true(fs::exists(root / "school" / "teacher.PRIMARY.idx"), "alter PRIMARY index file was not created");

    require_contains(db.execute_sql("create table food (id int primary key, name string);"), "OK");
    require_contains(db.execute_sql("insert into food(id,name) values(8, 'blueberry');"), "1 row(s) inserted");
    require_contains(db.execute_sql("insert into food(id,name) values(10, 'mango'), (2, 'pear');"), "2 row(s) inserted");
    require_contains(db.execute_sql("select name from food where id = 8;"), "blueberry");

    require_contains(db.execute_sql("create table account (name string primary key, age int);"), "OK");
    require_contains(db.execute_sql("insert into account values ('Tom', 20), ('Alice', 21), ('Bob', 22);"), "3 row(s) inserted");
    require_contains(db.execute_sql("insert into account values ('Bob', 23);"), "ERROR: duplicate primary key");
    require_contains(db.execute_sql("select age from account where name = 'Alice';"), "21");
    require_contains(db.execute_sql("select age from account where name > 'Bob';"), "20");
    require_contains(db.execute_sql("select age from account where name >= 'Bob';"), "2 row(s)");
    require_contains(db.execute_sql("select age from account where name <= 'Bob';"), "2 row(s)");
    require_contains(db.execute_sql("select age from account where name <> 'Bob';"), "2 row(s)");
    require_contains(db.execute_sql("delete account where name < 'Bob';"), "1 row(s) deleted");
    require_contains(db.execute_sql("select * from account where name = 'Alice';"), "0 row(s)");

    require_contains(db.execute_sql("create table product (price double primary key, name string, active bool, made date);"), "OK");
    require_contains(db.execute_sql("insert into product values (9.5, 'milk', true, '2026-05-22'), (10.25, 'bread', 0, '2026-05-23');"), "2 row(s) inserted");
    require_contains(db.execute_sql("select name from product where price >= 10.0;"), "bread");
    require_not_contains(db.execute_sql("select name from product where price >= 10.0;"), "milk");
    require_contains(db.execute_sql("select active from product where name = 'milk';"), "true");
    require_contains(db.execute_sql("select active from product where name = 'bread';"), "false");
    require_contains(db.execute_sql("select name from product where made > '2026-05-22';"), "bread");
    require_contains(db.execute_sql("insert into product values (9.5, 'duplicate', false, '2026-05-24');"), "ERROR: duplicate primary key");
    require_contains(db.execute_sql("create table badboolpk (flag bool primary key);"), "ERROR: BOOL and DATE primary key are not supported");
    require_contains(db.execute_sql("create table baddatepk (created date primary key);"), "ERROR: BOOL and DATE primary key are not supported");
    require_contains(db.execute_sql("insert into product values (11.5, 'bad', maybe, '2026-05-25');"), "ERROR: BOOL value must be true, false, 1, or 0");
    require_contains(db.execute_sql("insert into product values (11.5, 'bad', false, '2026-99-25');"), "ERROR: DATE value must be YYYY-MM-DD");
}

void test_persistence(const fs::path& root) {
    oursql::Database db(root);
    require_contains(db.execute_sql("use school;"), "Database changed");
    require_contains(db.execute_sql("select name from student where id = 3;"), "Upper");
    require_contains(db.execute_sql("delete student where id = 3;"), "1 row(s) deleted");
    require_contains(db.execute_sql("select * from student where id = 3;"), "0 row(s)");
}

void test_errors(const fs::path& root) {
    oursql::Database db(root);

    require_contains(db.execute_sql("use missing;"), "ERROR: unknown database");
    require_contains(db.execute_sql("create database school;"), "ERROR: database already exists");
    require_contains(db.execute_sql("use school;"), "Database changed");
    require_contains(db.execute_sql("insert student values (10);"), "ERROR:");
    require_contains(db.execute_sql("insert into student values (10);"), "ERROR: value count does not match column count");
    require_contains(db.execute_sql("select missing_column from student;"), "ERROR: unknown column");
    require_contains(db.execute_sql("delete student where id = \"abc\";"), "ERROR:");
    require_contains(db.execute_sql("create table bad_name (id int);"), "ERROR: identifier must use lowercase english letters only");
    require_contains(db.execute_sql("create table Badname (id int);"), "ERROR: identifier must use lowercase english letters only");
    require_contains(db.execute_sql("create table badname (bad_column int);"), "ERROR: identifier must use lowercase english letters only");
}

} // namespace

int main() {
    try {
        fs::path root = test_root();
        test_database_and_table_flow(root);
        test_primary_key_forms(root);
        test_persistence(root);
        test_errors(root);
        fs::remove_all(root);
        std::cout << "oursql core tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "test failed: " << e.what() << "\n";
        return 1;
    }
}
