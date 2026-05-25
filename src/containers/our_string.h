#pragma once

#include <cstddef>
#include <cstring>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace oursql {

class OurString {
public:
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    OurString() {
        allocate_and_copy("", 0);
    }

    OurString(const char* text) {
        if (text == nullptr) {
            allocate_and_copy("", 0);
            return;
        }
        allocate_and_copy(text, std::strlen(text));
    }

    OurString(const char* text, std::size_t length) {
        if (text == nullptr && length != 0) {
            throw std::invalid_argument("OurString cannot copy from null");
        }
        allocate_and_copy(text == nullptr ? "" : text, length);
    }

    OurString(const OurString& other) {
        allocate_and_copy(other.data_, other.size_);
    }

    OurString(OurString&& other) noexcept
        : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
        other.data_ = nullptr;
        other.size_ = 0;
        other.capacity_ = 0;
    }

    ~OurString() {
        delete[] data_;
    }

    OurString& operator=(OurString other) noexcept {
        swap(other);
        return *this;
    }

    const char* c_str() const noexcept {
        return data_ == nullptr ? "" : data_;
    }

    char* data() noexcept {
        return data_;
    }

    const char* data() const noexcept {
        return c_str();
    }

    std::size_t size() const noexcept {
        return size_;
    }

    std::size_t capacity() const noexcept {
        return capacity_;
    }

    bool empty() const noexcept {
        return size_ == 0;
    }

    void clear() noexcept {
        size_ = 0;
        if (data_ != nullptr) {
            data_[0] = '\0';
        }
    }

    void reserve(std::size_t new_capacity) {
        if (new_capacity <= capacity_) {
            return;
        }
        char* next = new char[new_capacity + 1];
        if (data_ != nullptr && size_ > 0) {
            std::memcpy(next, data_, size_);
        }
        next[size_] = '\0';
        delete[] data_;
        data_ = next;
        capacity_ = new_capacity;
    }

    void push_back(char ch) {
        ensure_capacity(size_ + 1);
        data_[size_++] = ch;
        data_[size_] = '\0';
    }

    void append(const char* text) {
        if (text == nullptr) {
            return;
        }
        append(text, std::strlen(text));
    }

    void append(const OurString& text) {
        append(text.c_str(), text.size());
    }

    void append(const char* text, std::size_t length) {
        if (text == nullptr && length != 0) {
            throw std::invalid_argument("OurString cannot append from null");
        }
        ensure_capacity(size_ + length);
        if (length > 0) {
            std::memcpy(data_ + size_, text, length);
            size_ += length;
            data_[size_] = '\0';
        }
    }

    char& operator[](std::size_t index) {
        return data_[index];
    }

    const char& operator[](std::size_t index) const {
        return data_[index];
    }

    char& at(std::size_t index) {
        if (index >= size_) {
            throw std::out_of_range("OurString index out of range");
        }
        return data_[index];
    }

    const char& at(std::size_t index) const {
        if (index >= size_) {
            throw std::out_of_range("OurString index out of range");
        }
        return data_[index];
    }

    bool operator==(const OurString& other) const noexcept {
        return size_ == other.size_ && std::memcmp(c_str(), other.c_str(), size_) == 0;
    }

    bool operator==(const char* other) const noexcept {
        if (other == nullptr) {
            return empty();
        }
        std::size_t other_size = std::strlen(other);
        return size_ == other_size && std::memcmp(c_str(), other, size_) == 0;
    }

    bool operator!=(const OurString& other) const noexcept {
        return !(*this == other);
    }

    bool operator!=(const char* other) const noexcept {
        return !(*this == other);
    }

    int compare(const OurString& other) const noexcept {
        std::size_t min_size = size_ < other.size_ ? size_ : other.size_;
        int cmp = std::memcmp(c_str(), other.c_str(), min_size);
        if (cmp != 0) {
            return cmp;
        }
        if (size_ == other.size_) {
            return 0;
        }
        return size_ < other.size_ ? -1 : 1;
    }

    int compare(const char* other) const noexcept {
        return compare(OurString(other));
    }

    bool less_than(const OurString& other) const noexcept {
        return compare(other) < 0;
    }

    OurString substr(std::size_t start, std::size_t length) const {
        if (start > size_) {
            throw std::out_of_range("OurString substr start out of range");
        }
        std::size_t available = size_ - start;
        if (length > available) {
            length = available;
        }
        return OurString(data_ + start, length);
    }

    std::size_t find(char ch, std::size_t start = 0) const noexcept {
        for (std::size_t i = start; i < size_; ++i) {
            if (data_[i] == ch) {
                return i;
            }
        }
        return npos;
    }

    std::size_t find(const OurString& needle, std::size_t start = 0) const noexcept {
        if (needle.size_ == 0) {
            return start <= size_ ? start : npos;
        }
        if (needle.size_ > size_ || start >= size_) {
            return npos;
        }
        for (std::size_t i = start; i < size_; ++i) {
            std::size_t j = 0;
            while (j < needle.size_ && i + j < size_ && data_[i + j] == needle.data_[j]) {
                ++j;
            }
            if (j == needle.size_) {
                return i;
            }
        }
        return npos;
    }

    std::size_t find(const char* needle, std::size_t start = 0) const noexcept {
        return find(OurString(needle), start);
    }

    OurString& operator+=(const OurString& other) {
        append(other);
        return *this;
    }

    OurString& operator+=(const char* other) {
        append(other);
        return *this;
    }

    OurString& operator+=(char ch) {
        push_back(ch);
        return *this;
    }

    void swap(OurString& other) noexcept {
        using std::swap;
        swap(data_, other.data_);
        swap(size_, other.size_);
        swap(capacity_, other.capacity_);
    }

private:
    void allocate_and_copy(const char* text, std::size_t length) {
        capacity_ = length;
        size_ = length;
        data_ = new char[capacity_ + 1];
        if (length > 0) {
            std::memcpy(data_, text, length);
        }
        data_[size_] = '\0';
    }

    void ensure_capacity(std::size_t needed) {
        if (needed <= capacity_) {
            return;
        }
        std::size_t next = capacity_ == 0 ? 8 : capacity_ * 2;
        while (next < needed) {
            next *= 2;
        }
        reserve(next);
    }

    char* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
};

inline bool operator==(const char* left, const OurString& right) noexcept {
    return right == left;
}

inline bool operator!=(const char* left, const OurString& right) noexcept {
    return !(right == left);
}

inline OurString operator+(const OurString& left, const OurString& right) {
    OurString result(left);
    result.append(right);
    return result;
}

inline OurString operator+(const OurString& left, const char* right) {
    OurString result(left);
    result.append(right);
    return result;
}

inline OurString operator+(const char* left, const OurString& right) {
    OurString result(left);
    result.append(right);
    return result;
}

inline OurString operator+(const OurString& left, char right) {
    OurString result(left);
    result.push_back(right);
    return result;
}

inline std::ostream& operator<<(std::ostream& out, const OurString& text) {
    out << text.c_str();
    return out;
}

} // namespace oursql
