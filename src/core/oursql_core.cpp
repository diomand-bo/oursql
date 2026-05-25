#include "oursql_core.h"

#include "containers/our_vector.h"
#include "index/index.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;

namespace oursql {
namespace {

enum class DataType { Int, Double, String, Bool, Date };

struct Value {
    DataType type = DataType::String;
    int int_value = 0;
    double double_value = 0.0;
    bool bool_value = false;
    OurString string_value;

    static Value from_int(int value) {
        Value out;
        out.type = DataType::Int;
        out.int_value = value;
        return out;
    }

    static Value from_string(const OurString& value) {
        Value out;
        out.type = DataType::String;
        out.string_value = value;
        return out;
    }

    static Value from_double(double value) {
        Value out;
        out.type = DataType::Double;
        out.double_value = value;
        return out;
    }

    static Value from_bool(bool value) {
        Value out;
        out.type = DataType::Bool;
        out.bool_value = value;
        return out;
    }

    static Value from_date(const OurString& value) {
        Value out;
        out.type = DataType::Date;
        out.string_value = value;
        return out;
    }
};

struct Column {
    OurString name;
    DataType type = DataType::String;
    bool primary = false;
};

struct Row {
    OurVector<Value> values;
};

struct Table {
    OurString name;
    OurVector<Column> columns;
    OurVector<Row> rows;
    bool has_primary = false;
    OurVector<std::size_t> primary_columns;
    Index primary_index;
};

struct ResultSet {
    OurVector<OurString> columns;
    OurVector<OurVector<OurString>> rows;
    OurString message;
};

enum class TokenType { Word, Number, String, Symbol, End };

struct Token {
    TokenType type = TokenType::End;
    OurString text;
};

OurString int_to_string(int value) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "%d", value);
    return OurString(buffer);
}

OurString double_to_string(double value) {
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%.15g", value);
    OurString out(buffer);
    bool has_decimal_marker = false;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '.' || out[i] == 'e' || out[i] == 'E') {
            has_decimal_marker = true;
            break;
        }
    }
    if (!has_decimal_marker) {
        out += ".0";
    }
    return out;
}

OurString size_to_string(std::size_t value) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "%zu", value);
    return OurString(buffer);
}

OurString upper(const OurString& text) {
    OurString result;
    result.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        result.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(text[i]))));
    }
    return result;
}

bool iequals(const OurString& a, const OurString& b) {
    return upper(a) == upper(b);
}

bool iequals(const OurString& a, const char* b) {
    return upper(a) == upper(OurString(b));
}

bool is_lowercase_english_identifier(const OurString& name) {
    if (name.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (name[i] < 'a' || name[i] > 'z') {
            return false;
        }
    }
    return true;
}

OurString trim(const OurString& s) {
    std::size_t begin = 0;
    while (begin < s.size() && std::isspace(static_cast<unsigned char>(s[begin]))) {
        ++begin;
    }
    std::size_t end = s.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(begin, end - begin);
}

DataType parse_type(const OurString& text) {
    if (iequals(text, "INT")) {
        return DataType::Int;
    }
    if (iequals(text, "DOUBLE")) {
        return DataType::Double;
    }
    if (iequals(text, "STRING")) {
        return DataType::String;
    }
    if (iequals(text, "BOOL")) {
        return DataType::Bool;
    }
    if (iequals(text, "DATE")) {
        return DataType::Date;
    }
    throw std::runtime_error("unknown data type");
}

int parse_plain_int(const OurString& text) {
    char* end = nullptr;
    long value = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') {
        throw std::runtime_error("bad integer value");
    }
    return static_cast<int>(value);
}

double parse_plain_double(const OurString& text) {
    char* end = nullptr;
    double value = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0') {
        throw std::runtime_error("bad double value");
    }
    return value;
}

std::size_t parse_plain_size(const OurString& text) {
    char* end = nullptr;
    unsigned long value = std::strtoul(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') {
        throw std::runtime_error("bad size value");
    }
    return static_cast<std::size_t>(value);
}

OurString type_name(DataType type) {
    if (type == DataType::Int) return "INT";
    if (type == DataType::Double) return "DOUBLE";
    if (type == DataType::Bool) return "BOOL";
    if (type == DataType::Date) return "DATE";
    return "STRING";
}

OurString value_to_string(const Value& value) {
    if (value.type == DataType::Int) {
        return int_to_string(value.int_value);
    }
    if (value.type == DataType::Double) {
        return double_to_string(value.double_value);
    }
    if (value.type == DataType::Bool) {
        return value.bool_value ? OurString("true") : OurString("false");
    }
    return value.string_value;
}

bool is_leap_year(int year) {
    return (year % 400 == 0) || (year % 4 == 0 && year % 100 != 0);
}

bool is_valid_date(const OurString& text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (i == 4 || i == 7) {
            continue;
        }
        if (!std::isdigit(static_cast<unsigned char>(text[i]))) {
            return false;
        }
    }
    int year = parse_plain_int(text.substr(0, 4));
    int month = parse_plain_int(text.substr(5, 2));
    int day = parse_plain_int(text.substr(8, 2));
    if (year < 0 || month < 1 || month > 12 || day < 1) {
        return false;
    }
    int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && is_leap_year(year)) {
        return day <= 29;
    }
    return day <= days[month - 1];
}

OurString escape_field(const OurString& s) {
    OurString out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\') out += "\\\\";
        else if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

OurString unescape_field(const OurString& s) {
    OurString out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            if (n == 't') out += '\t';
            else if (n == 'n') out += '\n';
            else out += n;
        } else {
            out += s[i];
        }
    }
    return out;
}

OurVector<OurString> split_tab_escaped(const OurString& line) {
    OurVector<OurString> parts;
    OurString current;
    bool escaped = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (escaped) {
            current += '\\';
            current += c;
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else if (c == '\t') {
            parts.push_back(unescape_field(current));
            current.clear();
        } else {
            current += c;
        }
    }
    if (escaped) {
        current += '\\';
    }
    parts.push_back(unescape_field(current));
    return parts;
}

OurVector<OurString> split_pipe(const OurString& text) {
    OurVector<OurString> parts;
    OurString current;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '|') {
            parts.push_back(current);
            current.clear();
        } else {
            current += text[i];
        }
    }
    parts.push_back(current);
    return parts;
}

bool read_line(std::istream& in, OurString& line) {
    line.clear();
    char ch = 0;
    while (in.get(ch)) {
        if (ch == '\r') {
            continue;
        }
        if (ch == '\n') {
            return true;
        }
        line.push_back(ch);
    }
    return !line.empty();
}

class Lexer {
public:
    explicit Lexer(OurString input) : input_(std::move(input)) {}

    OurVector<Token> scan() {
        OurVector<Token> tokens;
        while (pos_ < input_.size()) {
            char c = input_[pos_];
            if (std::isspace(static_cast<unsigned char>(c))) {
                ++pos_;
            } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
                tokens.push_back(read_word());
            } else if (std::isdigit(static_cast<unsigned char>(c)) ||
                       (c == '-' && pos_ + 1 < input_.size() &&
                        std::isdigit(static_cast<unsigned char>(input_[pos_ + 1])))) {
                tokens.push_back(read_number());
            } else if (c == '\'' || c == '"') {
                tokens.push_back(read_string());
            } else {
                OurString text;
                text.push_back(c);
                tokens.push_back(Token{TokenType::Symbol, text});
                ++pos_;
            }
        }
        tokens.push_back(Token{TokenType::End, OurString("")});
        return tokens;
    }

private:
    Token read_word() {
        std::size_t start = pos_;
        while (pos_ < input_.size()) {
            char c = input_[pos_];
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') break;
            ++pos_;
        }
        return Token{TokenType::Word, input_.substr(start, pos_ - start)};
    }

    Token read_number() {
        std::size_t start = pos_++;
        bool seen_dot = false;
        while (pos_ < input_.size()) {
            if (std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            } else if (input_[pos_] == '.' && !seen_dot) {
                seen_dot = true;
                ++pos_;
            } else {
                break;
            }
        }
        return Token{TokenType::Number, input_.substr(start, pos_ - start)};
    }

    Token read_string() {
        char quote = input_[pos_++];
        OurString text;
        while (pos_ < input_.size() && input_[pos_] != quote) {
            if (input_[pos_] == '\\' && pos_ + 1 < input_.size()) {
                ++pos_;
            }
            text += input_[pos_++];
        }
        if (pos_ >= input_.size()) {
            throw std::runtime_error("unterminated string literal");
        }
        ++pos_;
        return Token{TokenType::String, text};
    }

    OurString input_;
    std::size_t pos_ = 0;
};

enum class StatementKind {
    Use,
    CreateDatabase,
    DropDatabase,
    CreateTable,
    AlterAdd,
    AlterAddPrimary,
    AlterDrop,
    DropTable,
    ShowDatabases,
    ShowTables,
    Insert,
    Select,
    Update,
    Delete
};

enum class CompareOp { Eq, Lt, Gt, Le, Ge, Ne };

struct Condition {
    OurString column;
    CompareOp op = CompareOp::Eq;
    Value value;
};

struct Statement {
    StatementKind kind = StatementKind::Select;
    OurString database;
    OurString table;
    OurVector<Column> columns;
    OurVector<OurString> primary_columns;
    OurVector<OurString> insert_columns;
    OurVector<OurString> selected_columns;
    OurVector<OurVector<Value>> rows;
    OurString set_column;
    Value set_value;
    bool has_where = false;
    bool explain = false;
    Condition where;
    OurVector<Condition> conditions;
};

class Parser {
public:
    explicit Parser(OurVector<Token> tokens) : tokens_(std::move(tokens)) {}

    Statement parse() {
        if (match("EXPLAIN")) {
            Statement stmt = parse();
            stmt.explain = true;
            return stmt;
        }
        if (match("USE")) return parse_use();
        if (match("CREATE")) return parse_create();
        if (match("ALTER")) return parse_alter();
        if (match("DROP")) return parse_drop();
        if (match("SHOW")) return parse_show();
        if (match("INSERT")) return parse_insert();
        if (match("SELECT")) return parse_select();
        if (match("UPDATE")) return parse_update();
        if (match("DELETE")) return parse_delete();
        throw std::runtime_error("unsupported statement");
    }

private:
    Statement parse_use() {
        Statement stmt;
        stmt.kind = StatementKind::Use;
        stmt.database = read_identifier();
        optional_semicolon();
        return stmt;
    }

    Statement parse_create() {
        Statement stmt;
        if (match("DATABASE")) {
            stmt.kind = StatementKind::CreateDatabase;
            stmt.database = read_identifier();
            optional_semicolon();
            return stmt;
        }
        expect("TABLE");
        stmt.kind = StatementKind::CreateTable;
        stmt.table = read_identifier();
        expect_symbol("(");
        do {
            if (match("PRIMARY")) {
                expect("KEY");
                stmt.primary_columns = read_identifier_list();
            } else {
                Column col;
                col.name = read_identifier();
                col.type = parse_type(read_identifier());
                if (match("PRIMARY")) {
                    if (check_word("KEY")) {
                        expect("KEY");
                    }
                    col.primary = true;
                }
                stmt.columns.push_back(col);
            }
        } while (consume_symbol(","));
        expect_symbol(")");
        optional_semicolon();
        return stmt;
    }

    Statement parse_alter() {
        expect("TABLE");
        Statement stmt;
        stmt.table = read_identifier();
        if (match("ADD")) {
            if (match("PRIMARY")) {
                expect("KEY");
                stmt.kind = StatementKind::AlterAddPrimary;
                stmt.primary_columns = read_identifier_list();
            } else {
                stmt.kind = StatementKind::AlterAdd;
                Column col;
                col.name = read_identifier();
                col.type = parse_type(read_identifier());
                if (match("PRIMARY")) {
                    if (check_word("KEY")) {
                        expect("KEY");
                    }
                    col.primary = true;
                }
                stmt.columns.push_back(col);
            }
        } else if (match("DROP")) {
            stmt.kind = StatementKind::AlterDrop;
            stmt.selected_columns.push_back(read_identifier());
        } else {
            throw std::runtime_error("expected ADD or DROP in ALTER TABLE");
        }
        optional_semicolon();
        return stmt;
    }

    Statement parse_drop() {
        Statement stmt;
        if (match("DATABASE")) {
            stmt.kind = StatementKind::DropDatabase;
            stmt.database = read_identifier();
        } else {
            expect("TABLE");
            stmt.kind = StatementKind::DropTable;
            stmt.table = read_identifier();
        }
        optional_semicolon();
        return stmt;
    }

    Statement parse_show() {
        Statement stmt;
        if (match("DATABASES")) {
            stmt.kind = StatementKind::ShowDatabases;
        } else if (match("TABLES")) {
            stmt.kind = StatementKind::ShowTables;
        } else {
            throw std::runtime_error("expected DATABASES or TABLES");
        }
        optional_semicolon();
        return stmt;
    }

    Statement parse_insert() {
        expect("INTO");
        Statement stmt;
        stmt.kind = StatementKind::Insert;
        stmt.table = read_identifier();
        if (check_symbol("(")) {
            stmt.insert_columns = read_identifier_list();
        }
        expect("VALUES");
        do {
            stmt.rows.push_back(read_value_list());
        } while (consume_symbol(","));
        optional_semicolon();
        return stmt;
    }

    Statement parse_select() {
        Statement stmt;
        stmt.kind = StatementKind::Select;
        if (consume_symbol("*")) {
            stmt.selected_columns.push_back(OurString("*"));
        } else {
            stmt.selected_columns.push_back(read_identifier());
            while (consume_symbol(",")) {
                stmt.selected_columns.push_back(read_identifier());
            }
        }
        expect("FROM");
        stmt.table = read_identifier();
        parse_optional_where(stmt);
        optional_semicolon();
        return stmt;
    }

    Statement parse_update() {
        Statement stmt;
        stmt.kind = StatementKind::Update;
        stmt.table = read_identifier();
        expect("SET");
        stmt.set_column = read_identifier();
        expect_symbol("=");
        stmt.set_value = read_value();
        parse_optional_where(stmt);
        optional_semicolon();
        return stmt;
    }

    Statement parse_delete() {
        if (check_word("FROM")) {
            expect("FROM");
        }
        Statement stmt;
        stmt.kind = StatementKind::Delete;
        stmt.table = read_identifier();
        parse_optional_where(stmt);
        optional_semicolon();
        return stmt;
    }

    void parse_optional_where(Statement& stmt) {
        if (!match("WHERE")) return;
        stmt.has_where = true;
        do {
            Condition condition;
            condition.column = read_identifier();
            if (consume_symbol("=")) {
                condition.op = CompareOp::Eq;
            } else if (consume_symbol("<")) {
                if (consume_symbol("=")) {
                    condition.op = CompareOp::Le;
                } else if (consume_symbol(">")) {
                    condition.op = CompareOp::Ne;
                } else {
                    condition.op = CompareOp::Lt;
                }
            } else if (consume_symbol(">")) {
                if (consume_symbol("=")) {
                    condition.op = CompareOp::Ge;
                } else {
                    condition.op = CompareOp::Gt;
                }
            } else {
                throw std::runtime_error("expected comparison operator");
            }
            condition.value = read_value();
            if (stmt.conditions.empty()) {
                stmt.where = condition;
            }
            stmt.conditions.push_back(condition);
        } while (match("AND"));
    }

    void parse_old_unused_where(Statement& stmt) {
        stmt.has_where = true;
        stmt.where.column = read_identifier();
        if (consume_symbol("=")) {
            stmt.where.op = CompareOp::Eq;
        } else if (consume_symbol("<")) {
            if (consume_symbol("=")) {
                stmt.where.op = CompareOp::Le;
            } else if (consume_symbol(">")) {
                stmt.where.op = CompareOp::Ne;
            } else {
                stmt.where.op = CompareOp::Lt;
            }
        } else if (consume_symbol(">")) {
            if (consume_symbol("=")) {
                stmt.where.op = CompareOp::Ge;
            } else {
                stmt.where.op = CompareOp::Gt;
            }
        } else {
            throw std::runtime_error("expected comparison operator");
        }
        stmt.where.value = read_value();
    }

    bool match(const char* word) {
        if (check_word(word)) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool check_word(const char* word) const {
        return current().type == TokenType::Word && iequals(current().text, word);
    }

    void expect(const char* word) {
        if (!match(word)) {
            throw std::runtime_error("expected keyword");
        }
    }

    bool consume_symbol(const char* symbol) {
        if (check_symbol(symbol)) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool check_symbol(const char* symbol) const {
        return current().type == TokenType::Symbol && current().text == symbol;
    }

    void expect_symbol(const char* symbol) {
        if (!consume_symbol(symbol)) {
            throw std::runtime_error("expected symbol");
        }
    }

    OurString read_identifier() {
        if (current().type != TokenType::Word) {
            throw std::runtime_error("expected identifier");
        }
        return tokens_[pos_++].text;
    }

    Value read_value() {
        if (current().type == TokenType::Number) {
            OurString text = tokens_[pos_++].text;
            if (text.find('.') != OurString::npos) {
                return Value::from_double(parse_plain_double(text));
            }
            return Value::from_int(parse_int(text));
        }
        if (current().type == TokenType::String || current().type == TokenType::Word) {
            return Value::from_string(tokens_[pos_++].text);
        }
        throw std::runtime_error("expected value");
    }

    OurVector<Value> read_value_list() {
        OurVector<Value> values;
        expect_symbol("(");
        if (!check_symbol(")")) {
            do {
                values.push_back(read_value());
            } while (consume_symbol(","));
        }
        expect_symbol(")");
        return values;
    }

    OurVector<OurString> read_identifier_list() {
        OurVector<OurString> names;
        expect_symbol("(");
        do {
            names.push_back(read_identifier());
        } while (consume_symbol(","));
        expect_symbol(")");
        return names;
    }

    int parse_int(const OurString& text) const {
        char* end = nullptr;
        long value = std::strtol(text.c_str(), &end, 10);
        if (end == text.c_str() || *end != '\0') {
            throw std::runtime_error("bad integer literal");
        }
        return static_cast<int>(value);
    }

    void optional_semicolon() {
        consume_symbol(";");
        if (current().type != TokenType::End) {
            throw std::runtime_error("unexpected token");
        }
    }

    const Token& current() const {
        return tokens_[pos_];
    }

    OurVector<Token> tokens_;
    std::size_t pos_ = 0;
};

void sort_strings(OurVector<OurString>& values) {
    for (std::size_t i = 0; i < values.size(); ++i) {
        for (std::size_t j = i + 1; j < values.size(); ++j) {
            if (values[j].less_than(values[i])) {
                OurString tmp = values[i];
                values[i] = values[j];
                values[j] = tmp;
            }
        }
    }
}

void sort_size_desc(OurVector<std::size_t>& values) {
    for (std::size_t i = 0; i < values.size(); ++i) {
        for (std::size_t j = i + 1; j < values.size(); ++j) {
            if (values[i] < values[j]) {
                std::size_t tmp = values[i];
                values[i] = values[j];
                values[j] = tmp;
            }
        }
    }
}

} // namespace

struct Database::Impl {
    explicit Impl(fs::path root) : root_(std::move(root)) {
        fs::create_directories(root_);
    }

    OurString execute_sql(const OurString& sql) {
        try {
            Lexer lexer(sql);
            Parser parser(lexer.scan());
            return execute(parser.parse());
        } catch (const std::exception& e) {
            return OurString("ERROR: ") + e.what() + "\n";
        }
    }

    OurString execute(const Statement& stmt) {
        if (stmt.explain) {
            return explain_plan(stmt);
        }
        switch (stmt.kind) {
            case StatementKind::Use: return use(stmt.database);
            case StatementKind::CreateDatabase: return create_database(stmt.database);
            case StatementKind::DropDatabase: return drop_database(stmt.database);
            case StatementKind::CreateTable: return create_table(stmt);
            case StatementKind::AlterAdd: return alter_add(stmt);
            case StatementKind::AlterAddPrimary: return alter_add_primary(stmt);
            case StatementKind::AlterDrop: return alter_drop(stmt);
            case StatementKind::DropTable: return drop_table(stmt);
            case StatementKind::ShowDatabases: return show_databases();
            case StatementKind::ShowTables: return show_tables();
            case StatementKind::Insert: return insert_rows(stmt);
            case StatementKind::Select: return select_rows(stmt);
            case StatementKind::Update: return update_rows(stmt);
            case StatementKind::Delete: return delete_rows(stmt);
        }
        return "ERROR: unknown statement\n";
    }

    OurString explain_plan(const Statement& stmt) {
        if (stmt.kind != StatementKind::Select && stmt.kind != StatementKind::Update && stmt.kind != StatementKind::Delete) {
            return "plan\nUNSUPPORTED\n";
        }
        const Table& table = get_table(stmt.table);
        OurString out("plan\n");
        if (uses_primary_index(table, stmt)) {
            out += "INDEX SCAN ";
            out += table.name;
            out += ".PRIMARY\n";
        } else {
            out += "TABLE SCAN ";
            out += table.name;
            out += '\n';
        }
        return out;
    }

    OurString use(const OurString& name) {
        if (!fs::exists(root_ / name.c_str()) || !fs::is_directory(root_ / name.c_str())) {
            throw std::runtime_error("unknown database");
        }
        current_db_ = name;
        tables_.clear();
        load_all_tables();
        return OurString("Database changed to ") + current_db_ + "\n";
    }

    OurString create_database(const OurString& name) {
        fs::path path = root_ / name.c_str();
        if (fs::exists(path)) {
            throw std::runtime_error("database already exists");
        }
        fs::create_directories(path);
        return "OK\n";
    }

    OurString drop_database(const OurString& name) {
        fs::path path = root_ / name.c_str();
        if (!fs::exists(path) || !fs::is_directory(path)) {
            throw std::runtime_error("unknown database");
        }
        fs::remove_all(path);
        if (current_db_ == name) {
            current_db_.clear();
            tables_.clear();
        }
        return "OK\n";
    }

    OurString create_table(const Statement& stmt) {
        require_db();
        if (stmt.columns.empty()) {
            throw std::runtime_error("table must have at least one column");
        }
        if (table_index(stmt.table) != npos) {
            throw std::runtime_error("table already exists");
        }
        Table table;
        table.name = stmt.table;
        table.columns = stmt.columns;
        validate_table_identifiers(table);
        apply_table_primary_columns(table, stmt.primary_columns);
        ensure_unique_columns(table);
        initialize_primary(table);
        tables_.push_back(table);
        save_table(tables_.back());
        return "OK\n";
    }

    OurString alter_add(const Statement& stmt) {
        Table& table = get_table(stmt.table);
        Column col = stmt.columns[0];
        if (column_index(table, col.name) != npos) {
            throw std::runtime_error("column already exists");
        }
        validate_identifier(col.name);
        table.columns.push_back(col);
        Value default_value = default_value_for_type(col.type);
        for (std::size_t i = 0; i < table.rows.size(); ++i) {
            table.rows[i].values.push_back(default_value);
        }
        save_table(table);
        return "OK\n";
    }

    OurString alter_add_primary(const Statement& stmt) {
        Table& table = get_table(stmt.table);
        if (table.has_primary) {
            throw std::runtime_error("primary key already exists");
        }
        apply_table_primary_columns(table, stmt.primary_columns);
        initialize_primary(table);
        rebuild_primary_index(table);
        save_table(table);
        return "OK\n";
    }

    OurString alter_drop(const Statement& stmt) {
        Table& table = get_table(stmt.table);
        std::size_t index = column_index_or_throw(table, stmt.selected_columns[0]);
        if (table.has_primary) {
            for (std::size_t i = 0; i < table.primary_columns.size(); ++i) {
                if (table.primary_columns[i] == index) {
                    throw std::runtime_error("cannot drop primary key column");
                }
            }
        }
        table.columns.erase(index);
        for (std::size_t i = 0; i < table.rows.size(); ++i) {
            table.rows[i].values.erase(index);
        }
        save_table(table);
        return "OK\n";
    }

    OurString drop_table(const Statement& stmt) {
        require_db();
        std::size_t index = table_index(stmt.table);
        if (index == npos) {
            throw std::runtime_error("unknown table");
        }
        tables_.erase(index);
        fs::remove(schema_path(stmt.table));
        fs::remove(rows_path(stmt.table));
        fs::remove(index_path(stmt.table));
        fs::remove(legacy_index_path(stmt.table));
        return "OK\n";
    }

    OurString show_databases() {
        OurVector<OurString> names;
        for (const auto& entry : fs::directory_iterator(root_)) {
            if (entry.is_directory()) {
                auto filename = entry.path().filename();
                names.push_back(OurString(filename.c_str()));
            }
        }
        sort_strings(names);

        OurString out("No | Database\n");
        for (std::size_t i = 0; i < names.size(); ++i) {
            out += size_to_string(i + 1);
            out += " | ";
            out += names[i];
            out += '\n';
        }
        out += size_to_string(names.size());
        out += " row(s)\n";
        return out;
    }

    OurString show_tables() {
        require_db();
        OurVector<OurString> names;
        for (std::size_t i = 0; i < tables_.size(); ++i) {
            names.push_back(tables_[i].name);
        }
        sort_strings(names);

        OurString out("No | Tables_in_");
        out += current_db_;
        out += '\n';
        for (std::size_t i = 0; i < names.size(); ++i) {
            out += size_to_string(i + 1);
            out += " | ";
            out += names[i];
            out += '\n';
        }
        out += size_to_string(names.size());
        out += " row(s)\n";
        return out;
    }

    OurString insert_rows(const Statement& stmt) {
        Table& table = get_table(stmt.table);
        if (stmt.rows.empty()) {
            throw std::runtime_error("INSERT must contain at least one row");
        }
        OurVector<Row> new_rows;
        OurVector<std::size_t> insert_indexes = resolve_insert_columns(table, stmt);
        for (std::size_t i = 0; i < stmt.rows.size(); ++i) {
            if (stmt.rows[i].size() != insert_indexes.size()) {
                throw std::runtime_error("value count does not match column count");
            }
            Row row = make_default_row(table);
            for (std::size_t j = 0; j < stmt.rows[i].size(); ++j) {
                std::size_t column = insert_indexes[j];
                row.values[column] = coerce(stmt.rows[i][j], table.columns[column].type);
            }
            new_rows.push_back(row);
        }
        if (table.has_primary) {
            for (std::size_t i = 0; i < new_rows.size(); ++i) {
                IndexKey key = primary_key(table, new_rows[i]);
                std::size_t ignored = 0;
                if (table.primary_index.find(key, ignored)) {
                    throw std::runtime_error("duplicate primary key");
                }
                for (std::size_t j = i + 1; j < new_rows.size(); ++j) {
                    if (primary_key(table, new_rows[j]) == key) {
                        throw std::runtime_error("duplicate primary key");
                    }
                }
            }
        }
        for (std::size_t i = 0; i < new_rows.size(); ++i) {
            std::size_t row_index = table.rows.size();
            table.rows.push_back(new_rows[i]);
            if (table.has_primary) {
                table.primary_index.insert(primary_key(table, table.rows[row_index]), row_index);
            }
        }
        save_rows(table);
        save_index(table);
        return size_to_string(stmt.rows.size()) + " row(s) inserted\n";
    }

    OurString select_rows(const Statement& stmt) {
        Table& table = get_table(stmt.table);
        OurVector<std::size_t> selected;
        if (stmt.selected_columns.size() == 1 && stmt.selected_columns[0] == "*") {
            for (std::size_t i = 0; i < table.columns.size(); ++i) selected.push_back(i);
        } else {
            for (std::size_t i = 0; i < stmt.selected_columns.size(); ++i) {
                selected.push_back(column_index_or_throw(table, stmt.selected_columns[i]));
            }
        }

        ResultSet result;
        for (std::size_t i = 0; i < selected.size(); ++i) {
            result.columns.push_back(table.columns[selected[i]].name);
        }
        OurVector<std::size_t> indexed_rows;
        if (find_primary_rows(table, stmt, indexed_rows)) {
            for (std::size_t i = 0; i < indexed_rows.size(); ++i) {
                if (matches(table, table.rows[indexed_rows[i]], stmt)) {
                    result.rows.push_back(result_row(table.rows[indexed_rows[i]], selected));
                }
            }
        } else {
            for (std::size_t i = 0; i < table.rows.size(); ++i) {
                if (!matches(table, table.rows[i], stmt)) continue;
                result.rows.push_back(result_row(table.rows[i], selected));
            }
        }
        result.message = size_to_string(result.rows.size()) + " row(s)";
        return render_result_set(result);
    }

    OurString update_rows(const Statement& stmt) {
        Table& table = get_table(stmt.table);
        std::size_t index = column_index_or_throw(table, stmt.set_column);
        Value value = coerce(stmt.set_value, table.columns[index].type);
        std::size_t count = 0;
        if (is_primary_column(table, index)) {
            if (!is_primary_eq_condition(table, stmt)) {
                throw std::runtime_error("updating primary key requires primary equality condition");
            }
            if (table.primary_columns.size() == 1) {
                ensure_new_primary_value_available(table, value, stmt);
            } else {
                throw std::runtime_error("updating composite primary key is not supported");
            }
        }

        OurVector<std::size_t> indexed_rows;
        if (find_primary_rows(table, stmt, indexed_rows)) {
            for (std::size_t i = 0; i < indexed_rows.size(); ++i) {
                if (matches(table, table.rows[indexed_rows[i]], stmt)) {
                    table.rows[indexed_rows[i]].values[index] = value;
                    ++count;
                }
            }
        } else {
            for (std::size_t i = 0; i < table.rows.size(); ++i) {
                if (!matches(table, table.rows[i], stmt)) continue;
                table.rows[i].values[index] = value;
                ++count;
            }
        }
        rebuild_primary_index(table);
        save_rows(table);
        save_index(table);
        return size_to_string(count) + " row(s) updated\n";
    }

    OurString delete_rows(const Statement& stmt) {
        Table& table = get_table(stmt.table);
        std::size_t old_size = table.rows.size();
        OurVector<std::size_t> indexed_rows;
        if (find_primary_rows(table, stmt, indexed_rows)) {
            sort_size_desc(indexed_rows);
            for (std::size_t i = 0; i < indexed_rows.size(); ++i) {
                if (matches(table, table.rows[indexed_rows[i]], stmt)) {
                    table.rows.erase(indexed_rows[i]);
                }
            }
        } else {
            for (std::size_t i = 0; i < table.rows.size();) {
                if (matches(table, table.rows[i], stmt)) {
                    table.rows.erase(i);
                } else {
                    ++i;
                }
            }
        }
        rebuild_primary_index(table);
        save_rows(table);
        save_index(table);
        return size_to_string(old_size - table.rows.size()) + " row(s) deleted\n";
    }

    void require_db() const {
        if (current_db_.empty()) {
            throw std::runtime_error("no database selected; run USE first");
        }
    }

    std::size_t table_index(const OurString& name) const {
        for (std::size_t i = 0; i < tables_.size(); ++i) {
            if (iequals(tables_[i].name, name)) {
                return i;
            }
        }
        return npos;
    }

    Table& get_table(const OurString& name) {
        require_db();
        std::size_t index = table_index(name);
        if (index == npos) {
            throw std::runtime_error("unknown table");
        }
        return tables_[index];
    }

    std::size_t column_index(const Table& table, const OurString& name) const {
        for (std::size_t i = 0; i < table.columns.size(); ++i) {
            if (iequals(table.columns[i].name, name)) return i;
        }
        return npos;
    }

    std::size_t column_index_or_throw(const Table& table, const OurString& name) const {
        std::size_t index = column_index(table, name);
        if (index == npos) {
            throw std::runtime_error("unknown column");
        }
        return index;
    }

    void ensure_unique_columns(const Table& table) const {
        for (std::size_t i = 0; i < table.columns.size(); ++i) {
            for (std::size_t j = i + 1; j < table.columns.size(); ++j) {
                if (iequals(table.columns[i].name, table.columns[j].name)) {
                    throw std::runtime_error("duplicate column");
                }
            }
        }
    }

    void validate_identifier(const OurString& name) const {
        if (!is_lowercase_english_identifier(name)) {
            throw std::runtime_error("identifier must use lowercase english letters only");
        }
    }

    void validate_table_identifiers(const Table& table) const {
        validate_identifier(table.name);
        for (std::size_t i = 0; i < table.columns.size(); ++i) {
            validate_identifier(table.columns[i].name);
        }
    }

    OurVector<std::size_t> resolve_insert_columns(const Table& table, const Statement& stmt) const {
        OurVector<std::size_t> indexes;
        if (stmt.insert_columns.empty()) {
            for (std::size_t i = 0; i < table.columns.size(); ++i) {
                indexes.push_back(i);
            }
            return indexes;
        }

        for (std::size_t i = 0; i < stmt.insert_columns.size(); ++i) {
            std::size_t index = column_index_or_throw(table, stmt.insert_columns[i]);
            for (std::size_t j = 0; j < indexes.size(); ++j) {
                if (indexes[j] == index) {
                    throw std::runtime_error("duplicate insert column");
                }
            }
            indexes.push_back(index);
        }
        return indexes;
    }

    Row make_default_row(const Table& table) const {
        Row row;
        for (std::size_t i = 0; i < table.columns.size(); ++i) {
            row.values.push_back(default_value_for_type(table.columns[i].type));
        }
        return row;
    }

    Value default_value_for_type(DataType type) const {
        if (type == DataType::Int) return Value::from_int(0);
        if (type == DataType::Double) return Value::from_double(0.0);
        if (type == DataType::Bool) return Value::from_bool(false);
        if (type == DataType::Date) return Value::from_date("1970-01-01");
        return Value::from_string("null");
    }

    void apply_table_primary_columns(Table& table, const OurVector<OurString>& names) const {
        if (names.empty()) {
            return;
        }
        for (std::size_t i = 0; i < table.columns.size(); ++i) {
            table.columns[i].primary = false;
        }
        for (std::size_t i = 0; i < names.size(); ++i) {
            std::size_t index = column_index_or_throw(table, names[i]);
            table.columns[index].primary = true;
        }
    }

    void initialize_primary(Table& table) const {
        table.has_primary = false;
        table.primary_columns.clear();
        for (std::size_t i = 0; i < table.columns.size(); ++i) {
            if (!table.columns[i].primary) {
                continue;
            }
            if (table.columns[i].type == DataType::Bool || table.columns[i].type == DataType::Date) {
                throw std::runtime_error("BOOL and DATE primary key are not supported");
            }
            table.has_primary = true;
            table.primary_columns.push_back(i);
        }
    }

    IndexKey primary_key(const Table& table, const Row& row) const {
        if (!table.has_primary) {
            throw std::runtime_error("table has no primary key");
        }
        IndexKey key;
        for (std::size_t i = 0; i < table.primary_columns.size(); ++i) {
            const Value& value = row.values[table.primary_columns[i]];
            if (value.type == DataType::Int) {
                key.push_int(value.int_value);
            } else if (value.type == DataType::Double) {
                key.push_double(value.double_value);
            } else {
                key.push_string(value.string_value);
            }
        }
        return key;
    }

    IndexKey primary_key_from_value(const Table& table, const Value& value) const {
        if (!table.has_primary || table.primary_columns.size() != 1) {
            throw std::runtime_error("table does not have a single-column primary key");
        }
        DataType type = table.columns[table.primary_columns[0]].type;
        Value coerced = coerce(value, type);
        if (type == DataType::Int) {
            return IndexKey::from_int(coerced.int_value);
        }
        if (type == DataType::Double) {
            return IndexKey::from_double(coerced.double_value);
        }
        return IndexKey::from_string(coerced.string_value);
    }

    OurString serialize_index_key(const Table& table, const IndexKey& key) const {
        if (key.size() != table.primary_columns.size()) {
            throw std::runtime_error("bad primary key width");
        }
        OurString out;
        for (std::size_t i = 0; i < key.size(); ++i) {
            if (i) {
                out += "|";
            }
            const IndexKeyPart& part = key.part(i);
            DataType type = table.columns[table.primary_columns[i]].type;
            if (type == DataType::Int) {
                if (part.type != IndexKeyType::Int) {
                    throw std::runtime_error("bad INT primary key");
                }
                out += int_to_string(part.int_value);
            } else if (type == DataType::Double) {
                if (part.type != IndexKeyType::Double) {
                    throw std::runtime_error("bad DOUBLE primary key");
                }
                out += double_to_string(part.double_value);
            } else {
                if (part.type != IndexKeyType::String) {
                    throw std::runtime_error("bad STRING primary key");
                }
                out += part.string_value;
            }
        }
        return out;
    }

    IndexKey parse_index_key(const Table& table, const OurString& text) const {
        IndexKey key;
        if (table.primary_columns.size() == 1) {
            DataType type = table.columns[table.primary_columns[0]].type;
            if (type == DataType::Int) {
                key.push_int(parse_plain_int(text));
            } else if (type == DataType::Double) {
                key.push_double(parse_plain_double(text));
            } else {
                key.push_string(text);
            }
            return key;
        }

        OurVector<OurString> parts = split_pipe(text);
        if (parts.size() != table.primary_columns.size()) {
            throw std::runtime_error("bad composite primary key width");
        }
        for (std::size_t i = 0; i < parts.size(); ++i) {
            DataType type = table.columns[table.primary_columns[i]].type;
            if (type == DataType::Int) {
                key.push_int(parse_plain_int(parts[i]));
            } else if (type == DataType::Double) {
                key.push_double(parse_plain_double(parts[i]));
            } else {
                key.push_string(parts[i]);
            }
        }
        return key;
    }

    void rebuild_primary_index(Table& table) {
        table.primary_index.clear();
        if (!table.has_primary) {
            return;
        }
        for (std::size_t i = 0; i < table.rows.size(); ++i) {
            IndexKey key = primary_key(table, table.rows[i]);
            if (!table.primary_index.insert(key, i)) {
                throw std::runtime_error("duplicate primary key");
            }
        }
    }

    bool find_primary_eq_row(const Table& table, const Statement& stmt, std::size_t& row_index) const {
        if (!is_primary_eq_condition(table, stmt)) {
            return false;
        }
        IndexKey key;
        if (!primary_equality_key(table, stmt, key)) {
            return false;
        }
        return table.primary_index.find(key, row_index);
    }

    bool find_primary_rows(const Table& table, const Statement& stmt, OurVector<std::size_t>& row_indexes) const {
        IndexKey key;
        if (primary_equality_key(table, stmt, key)) {
            std::size_t row_index = 0;
            if (table.primary_index.find(key, row_index)) {
                row_indexes.push_back(row_index);
            }
            return true;
        }

        const Condition* condition = single_primary_condition(table, stmt);
        if (condition == nullptr) {
            return false;
        }
        key = primary_key_from_value(table, condition->value);
        if (condition->op == CompareOp::Lt) {
            table.primary_index.find_less_than(key, row_indexes);
        } else if (condition->op == CompareOp::Gt) {
            table.primary_index.find_greater_than(key, row_indexes);
        } else if (condition->op == CompareOp::Le) {
            table.primary_index.find_less_equal(key, row_indexes);
        } else if (condition->op == CompareOp::Ge) {
            table.primary_index.find_greater_equal(key, row_indexes);
        } else {
            table.primary_index.find_not_equal(key, row_indexes);
        }
        return true;
    }

    bool is_primary_eq_condition(const Table& table, const Statement& stmt) const {
        IndexKey ignored;
        return primary_equality_key(table, stmt, ignored);
    }

    const Condition* single_primary_condition(const Table& table, const Statement& stmt) const {
        if (!table.has_primary || !stmt.has_where) {
            return nullptr;
        }
        if (table.primary_columns.size() != 1) {
            return nullptr;
        }
        const OurString& primary_name = table.columns[table.primary_columns[0]].name;
        for (std::size_t i = 0; i < stmt.conditions.size(); ++i) {
            if (iequals(stmt.conditions[i].column, primary_name)) {
                return &stmt.conditions[i];
            }
        }
        return nullptr;
    }

    bool is_single_primary_condition(const Table& table, const Statement& stmt) const {
        return single_primary_condition(table, stmt) != nullptr;
    }

    bool primary_equality_key(const Table& table, const Statement& stmt, IndexKey& key) const {
        if (!table.has_primary || !stmt.has_where) {
            return false;
        }
        for (std::size_t i = 0; i < table.primary_columns.size(); ++i) {
            const Column& column = table.columns[table.primary_columns[i]];
            const Condition* condition = equality_condition_for_column(stmt, column.name);
            if (condition == nullptr) {
                return false;
            }
            Value value = coerce(condition->value, column.type);
            if (column.type == DataType::Int) {
                key.push_int(value.int_value);
            } else if (column.type == DataType::Double) {
                key.push_double(value.double_value);
            } else {
                key.push_string(value.string_value);
            }
        }
        return true;
    }

    const Condition* equality_condition_for_column(const Statement& stmt, const OurString& column) const {
        for (std::size_t i = 0; i < stmt.conditions.size(); ++i) {
            if (stmt.conditions[i].op == CompareOp::Eq && iequals(stmt.conditions[i].column, column)) {
                return &stmt.conditions[i];
            }
        }
        return nullptr;
    }

    bool uses_primary_index(const Table& table, const Statement& stmt) const {
        if (stmt.kind != StatementKind::Select && stmt.kind != StatementKind::Update && stmt.kind != StatementKind::Delete) {
            return false;
        }
        IndexKey ignored;
        return primary_equality_key(table, stmt, ignored) || is_single_primary_condition(table, stmt);
    }

    bool is_primary_column(const Table& table, std::size_t column) const {
        if (!table.has_primary) {
            return false;
        }
        for (std::size_t i = 0; i < table.primary_columns.size(); ++i) {
            if (table.primary_columns[i] == column) {
                return true;
            }
        }
        return false;
    }

    void ensure_new_primary_value_available(const Table& table, const Value& new_value, const Statement& stmt) const {
        IndexKey key = primary_key_from_value(table, new_value);
        std::size_t existing = 0;
        if (!table.primary_index.find(key, existing)) {
            return;
        }
        std::size_t current = 0;
        if (find_primary_eq_row(table, stmt, current) && current == existing) {
            return;
        }
        throw std::runtime_error("duplicate primary key");
    }

    Value coerce(const Value& value, DataType type) const {
        if (type == DataType::String) {
            OurString text = value_to_string(value);
            if (text.size() > 256) {
                throw std::runtime_error("STRING value is longer than 256 bytes");
            }
            return Value::from_string(text);
        }
        if (type == DataType::Bool) {
            if (value.type == DataType::Bool) {
                return value;
            }
            if (value.type == DataType::Int) {
                if (value.int_value == 0) return Value::from_bool(false);
                if (value.int_value == 1) return Value::from_bool(true);
                throw std::runtime_error("BOOL value must be true, false, 1, or 0");
            }
            OurString text = value_to_string(value);
            if (iequals(text, "TRUE") || text == "1") return Value::from_bool(true);
            if (iequals(text, "FALSE") || text == "0") return Value::from_bool(false);
            throw std::runtime_error("BOOL value must be true, false, 1, or 0");
        }
        if (type == DataType::Date) {
            OurString text = value_to_string(value);
            if (!is_valid_date(text)) {
                throw std::runtime_error("DATE value must be YYYY-MM-DD");
            }
            return Value::from_date(text);
        }
        if (type == DataType::Double) {
            if (value.type == DataType::Double) {
                return value;
            }
            if (value.type == DataType::Int) {
                return Value::from_double(static_cast<double>(value.int_value));
            }
            return Value::from_double(parse_plain_double(value_to_string(value)));
        }
        if (value.type == DataType::Int) {
            return value;
        }
        char* end = nullptr;
        long number = std::strtol(value.string_value.c_str(), &end, 10);
        if (end == value.string_value.c_str() || *end != '\0') {
            throw std::runtime_error("cannot convert value to INT");
        }
        return Value::from_int(static_cast<int>(number));
    }

    int compare_values(const Value& a, const Value& b, DataType type) const {
        Value left = coerce(a, type);
        Value right = coerce(b, type);
        if (type == DataType::Int) {
            if (left.int_value == right.int_value) return 0;
            return left.int_value < right.int_value ? -1 : 1;
        }
        if (type == DataType::Double) {
            if (left.double_value == right.double_value) return 0;
            return left.double_value < right.double_value ? -1 : 1;
        }
        if (type == DataType::Bool) {
            if (left.bool_value == right.bool_value) return 0;
            return !left.bool_value && right.bool_value ? -1 : 1;
        }
        return left.string_value.compare(right.string_value);
    }

    bool matches(const Table& table, const Row& row, const Statement& stmt) const {
        if (!stmt.has_where) return true;
        for (std::size_t i = 0; i < stmt.conditions.size(); ++i) {
            if (!matches_condition(table, row, stmt.conditions[i])) {
                return false;
            }
        }
        return true;
    }

    bool matches_condition(const Table& table, const Row& row, const Condition& condition) const {
        std::size_t index = column_index_or_throw(table, condition.column);
        int cmp = compare_values(row.values[index], condition.value, table.columns[index].type);
        if (condition.op == CompareOp::Eq) return cmp == 0;
        if (condition.op == CompareOp::Lt) return cmp < 0;
        if (condition.op == CompareOp::Gt) return cmp > 0;
        if (condition.op == CompareOp::Le) return cmp <= 0;
        if (condition.op == CompareOp::Ge) return cmp >= 0;
        return cmp != 0;
    }

    OurVector<OurString> result_row(const Row& row, const OurVector<std::size_t>& selected) const {
        OurVector<OurString> out;
        for (std::size_t i = 0; i < selected.size(); ++i) {
            out.push_back(value_to_string(row.values[selected[i]]));
        }
        return out;
    }

    OurString render_result_set(const ResultSet& result) const {
        OurString out;
        for (std::size_t i = 0; i < result.columns.size(); ++i) {
            if (i) out += " | ";
            out += result.columns[i];
        }
        out += '\n';
        for (std::size_t i = 0; i < result.rows.size(); ++i) {
            for (std::size_t j = 0; j < result.rows[i].size(); ++j) {
                if (j) out += " | ";
                out += result.rows[i][j];
            }
            out += '\n';
        }
        out += result.message;
        out += '\n';
        return out;
    }

    fs::path db_path() const {
        return root_ / current_db_.c_str();
    }

    fs::path schema_path(const OurString& table) const {
        OurString filename = table + ".schema";
        return db_path() / filename.c_str();
    }

    fs::path rows_path(const OurString& table) const {
        OurString filename = table + ".rows";
        return db_path() / filename.c_str();
    }

    fs::path index_path(const OurString& table) const {
        OurString filename = table + ".PRIMARY.idx";
        return db_path() / filename.c_str();
    }

    fs::path legacy_index_path(const OurString& table) const {
        OurString filename = table + ".idx";
        return db_path() / filename.c_str();
    }

    void load_all_tables() {
        for (const auto& entry : fs::directory_iterator(db_path())) {
            if (entry.path().extension() != ".schema") continue;
            Table table;
            auto stem = entry.path().stem();
            table.name = OurString(stem.c_str());
            load_schema(table);
            load_rows(table);
            load_or_rebuild_index(table);
            tables_.push_back(table);
        }
    }

    void load_schema(Table& table) {
        std::ifstream in(schema_path(table.name));
        if (!in) throw std::runtime_error("cannot read schema for table");
        OurString line;
        while (read_line(in, line)) {
            line = trim(line);
            if (line.empty()) continue;
            std::size_t first = line.find('\t');
            if (first == OurString::npos) throw std::runtime_error("bad schema line");
            std::size_t second = line.find('\t', first + 1);
            Column col;
            col.name = line.substr(0, first);
            col.type = parse_type(second == OurString::npos
                                      ? line.substr(first + 1, line.size() - first - 1)
                                      : line.substr(first + 1, second - first - 1));
            if (second != OurString::npos) {
                col.primary = iequals(line.substr(second + 1, line.size() - second - 1), "PRIMARY");
            }
            table.columns.push_back(col);
        }
        initialize_primary(table);
    }

    void load_rows(Table& table) {
        std::ifstream in(rows_path(table.name));
        if (!in) return;
        OurString line;
        while (read_line(in, line)) {
            OurVector<OurString> parts = split_tab_escaped(line);
            if (parts.size() != table.columns.size()) {
                throw std::runtime_error("bad row width in table");
            }
            Row row;
            for (std::size_t i = 0; i < parts.size(); ++i) {
                row.values.push_back(coerce(Value::from_string(parts[i]), table.columns[i].type));
            }
            table.rows.push_back(row);
        }
    }

    void load_or_rebuild_index(Table& table) {
        if (!table.has_primary) {
            return;
        }
        bool used_legacy_index = false;
        std::ifstream in(index_path(table.name));
        if (!in) {
            in.open(legacy_index_path(table.name));
            used_legacy_index = static_cast<bool>(in);
        }
        if (in) {
            OurString line;
            while (read_line(in, line)) {
                line = trim(line);
                if (line.empty()) {
                    continue;
                }
                OurVector<OurString> parts = split_tab_escaped(line);
                if (parts.size() != 2) {
                    throw std::runtime_error("bad index line");
                }
                IndexKey key = parse_index_key(table, parts[0]);
                std::size_t row_index = parse_plain_size(parts[1]);
                if (row_index >= table.rows.size()) {
                    throw std::runtime_error("bad index row position");
                }
                if (!table.primary_index.insert(key, row_index)) {
                    throw std::runtime_error("duplicate primary key in index");
                }
            }
            if (table.primary_index.size() == table.rows.size()) {
                save_index(table);
                if (used_legacy_index) {
                    fs::remove(legacy_index_path(table.name));
                }
                return;
            }
            table.primary_index.clear();
        }
        rebuild_primary_index(table);
        save_index(table);
        fs::remove(legacy_index_path(table.name));
    }

    void save_table(const Table& table) {
        fs::create_directories(db_path());
        std::ofstream schema(schema_path(table.name), std::ios::trunc);
        if (!schema) throw std::runtime_error("cannot write schema for table");
        for (std::size_t i = 0; i < table.columns.size(); ++i) {
            schema << table.columns[i].name << '\t' << type_name(table.columns[i].type);
            if (table.columns[i].primary) {
                schema << "\tPRIMARY";
            }
            schema << '\n';
        }
        save_rows(table);
        save_index(table);
    }

    void save_rows(const Table& table) {
        fs::create_directories(db_path());
        std::ofstream rows(rows_path(table.name), std::ios::trunc);
        if (!rows) throw std::runtime_error("cannot write rows for table");
        for (std::size_t i = 0; i < table.rows.size(); ++i) {
            for (std::size_t j = 0; j < table.rows[i].values.size(); ++j) {
                if (j) rows << '\t';
                rows << escape_field(value_to_string(table.rows[i].values[j]));
            }
            rows << '\n';
        }
    }

    void save_index(const Table& table) {
        if (!table.has_primary) {
            fs::remove(index_path(table.name));
            return;
        }
        std::ofstream idx(index_path(table.name), std::ios::trunc);
        if (!idx) throw std::runtime_error("cannot write index for table");
        for (std::size_t i = 0; i < table.primary_index.size(); ++i) {
            auto entry = table.primary_index.at(i);
            idx << escape_field(serialize_index_key(table, entry.key)) << '\t' << entry.row_index << '\n';
        }
    }

    void append_line(OurString& out, const Table& table, const OurVector<std::size_t>& selected) const {
        for (std::size_t i = 0; i < selected.size(); ++i) {
            if (i) out += " | ";
            out += table.columns[selected[i]].name;
        }
        out += '\n';
    }

    void append_row(OurString& out, const Row& row, const OurVector<std::size_t>& selected) const {
        for (std::size_t i = 0; i < selected.size(); ++i) {
            if (i) out += " | ";
            out += value_to_string(row.values[selected[i]]);
        }
        out += '\n';
    }

    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    fs::path root_;
    OurString current_db_;
    OurVector<Table> tables_;
};

Database::Database(std::filesystem::path root) : impl_(std::make_unique<Impl>(std::move(root))) {}
Database::~Database() = default;
Database::Database(Database&&) noexcept = default;
Database& Database::operator=(Database&&) noexcept = default;

OurString Database::execute_sql(const OurString& sql) {
    return impl_->execute_sql(sql);
}

} // namespace oursql
