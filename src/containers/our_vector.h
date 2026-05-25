#pragma once

#include <cstddef>
#include <new>
#include <stdexcept>
#include <utility>

namespace oursql {

template <typename T>
class OurVector {
public:
    OurVector() = default;

    explicit OurVector(std::size_t count) {
        reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            emplace_back();
        }
    }

    OurVector(const OurVector& other) {
        reserve(other.size_);
        for (std::size_t i = 0; i < other.size_; ++i) {
            emplace_back(other.data_[i]);
        }
    }

    OurVector(OurVector&& other) noexcept
        : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
        other.data_ = nullptr;
        other.size_ = 0;
        other.capacity_ = 0;
    }

    ~OurVector() {
        destroy_all();
        operator delete(data_);
    }

    OurVector& operator=(OurVector other) noexcept {
        swap(other);
        return *this;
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

    T* data() noexcept {
        return data_;
    }

    const T* data() const noexcept {
        return data_;
    }

    T* begin() noexcept {
        return data_;
    }

    T* end() noexcept {
        return data_ + size_;
    }

    const T* begin() const noexcept {
        return data_;
    }

    const T* end() const noexcept {
        return data_ + size_;
    }

    void reserve(std::size_t new_capacity) {
        if (new_capacity <= capacity_) {
            return;
        }
        T* next = static_cast<T*>(operator new(sizeof(T) * new_capacity));
        for (std::size_t i = 0; i < size_; ++i) {
            new (next + i) T(std::move(data_[i]));
            data_[i].~T();
        }
        operator delete(data_);
        data_ = next;
        capacity_ = new_capacity;
    }

    void clear() noexcept {
        destroy_all();
        size_ = 0;
    }

    void push_back(const T& value) {
        emplace_back(value);
    }

    void push_back(T&& value) {
        emplace_back(std::move(value));
    }

    template <typename... Args>
    T& emplace_back(Args&&... args) {
        ensure_capacity(size_ + 1);
        new (data_ + size_) T(std::forward<Args>(args)...);
        return data_[size_++];
    }

    void pop_back() {
        if (size_ == 0) {
            throw std::out_of_range("OurVector pop_back on empty vector");
        }
        data_[--size_].~T();
    }

    void erase(std::size_t index) {
        if (index >= size_) {
            throw std::out_of_range("OurVector erase index out of range");
        }
        data_[index].~T();
        for (std::size_t i = index; i + 1 < size_; ++i) {
            new (data_ + i) T(std::move(data_[i + 1]));
            data_[i + 1].~T();
        }
        --size_;
    }

    T& operator[](std::size_t index) {
        return data_[index];
    }

    const T& operator[](std::size_t index) const {
        return data_[index];
    }

    T& at(std::size_t index) {
        if (index >= size_) {
            throw std::out_of_range("OurVector index out of range");
        }
        return data_[index];
    }

    const T& at(std::size_t index) const {
        if (index >= size_) {
            throw std::out_of_range("OurVector index out of range");
        }
        return data_[index];
    }

    T& back() {
        if (size_ == 0) {
            throw std::out_of_range("OurVector back on empty vector");
        }
        return data_[size_ - 1];
    }

    const T& back() const {
        if (size_ == 0) {
            throw std::out_of_range("OurVector back on empty vector");
        }
        return data_[size_ - 1];
    }

    void swap(OurVector& other) noexcept {
        using std::swap;
        swap(data_, other.data_);
        swap(size_, other.size_);
        swap(capacity_, other.capacity_);
    }

private:
    void ensure_capacity(std::size_t needed) {
        if (needed <= capacity_) {
            return;
        }
        std::size_t next = capacity_ == 0 ? 4 : capacity_ * 2;
        while (next < needed) {
            next *= 2;
        }
        reserve(next);
    }

    void destroy_all() noexcept {
        for (std::size_t i = 0; i < size_; ++i) {
            data_[i].~T();
        }
    }

    T* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
};

} // namespace oursql
