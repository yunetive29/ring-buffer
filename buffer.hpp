#pragma once

#include <cstddef>
#include <cstdint>
#include <errno.h>
#include <fcntl.h>
#include <span>
#include <sys/mman.h>
#include <unistd.h>
#include <variant>

#ifndef MREMAP_DONTUNMAP
#define MREMAP_DONTUNMAP 4
#endif

struct RingBuffer {
    using ElementType = int64_t;

    static constexpr size_t kPageSize = 1 << 12;

    static std::variant<RingBuffer, int> Create(size_t capacity) {
        int sz = (capacity * sizeof(ElementType) + kPageSize - 1) / kPageSize;
        int size = sz * kPageSize;

        void* space = mmap(nullptr, 2 * size, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (space == MAP_FAILED) {
            return errno;
        }

        void* ptr = static_cast<char*>(space) + size;
        ptr = mmap(ptr, size, PROT_READ | PROT_WRITE,
                   MAP_SHARED | MAP_FIXED | MAP_ANONYMOUS, -1, 0);

        if (ptr == MAP_FAILED) {
            munmap(space, 2 * size);
            return errno;
        }

        void* clone_buf = mremap(
            ptr, size, size, MREMAP_MAYMOVE | MREMAP_FIXED | MREMAP_DONTUNMAP,
            static_cast<char*>(space));

        if (clone_buf == MAP_FAILED) {
            munmap(space, 2 * size);
            return errno;
        }
        return RingBuffer(size, static_cast<ElementType*>(space));
    }

    size_t Capacity() const {
        return capacity_ / sizeof(ElementType);
    }

    void PushBack(ElementType value) {
        *end_ = value;
        ++end_;
        if (end_ >= data_ + Capacity() * 2) {
            begin_ -= Capacity();
            end_ -= Capacity();
        }
    }

    void PopBack() {
        --end_;
    }

    void PushFront(ElementType value) {
        --begin_;
        if (begin_ < data_) {
            begin_ += Capacity();
            end_ += Capacity();
        }
        *begin_ = value;
    }

    void PopFront() {
        ++begin_;
    }

    std::span<ElementType> Data() {
        return std::span(begin_, end_ - begin_);
    }

    RingBuffer(size_t capacity, ElementType* data)
        : data_(data), begin_(data), end_(data), capacity_(capacity) {
    }

    RingBuffer(const RingBuffer&) = delete;

    RingBuffer(RingBuffer&& other)
        : data_(other.data_), begin_(other.begin_), end_(other.end_),
          capacity_(other.capacity_) {
        other.data_ = nullptr;
        other.begin_ = nullptr;
        other.end_ = nullptr;
        other.capacity_ = 0;
    }

    ~RingBuffer() {
        if (data_ != nullptr) {
            munmap(data_, 2 * capacity_);
        }
    }

  private:
    ElementType* data_;
    ElementType* begin_;
    ElementType* end_;
    size_t capacity_;
};
