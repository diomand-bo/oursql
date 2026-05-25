#pragma once

#include "containers/our_string.h"

#include <filesystem>
#include <memory>

namespace oursql {

class Database {
public:
    explicit Database(std::filesystem::path root);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    Database(Database&&) noexcept;
    Database& operator=(Database&&) noexcept;

    OurString execute_sql(const OurString& sql);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace oursql
