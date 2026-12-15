#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <new>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>

namespace x64c {


class Arena {
public:
    static constexpr size_t kDefaultBlockBytes = 64 * 1024;
    static constexpr size_t kMinBlockAlign = 64;

    explicit Arena(size_t default_block_bytes = kDefaultBlockBytes)
        : default_block_bytes_(std::max(default_block_bytes, size_t{256})) {}

    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    Arena(Arena&& other) noexcept
        : head_(std::exchange(other.head_, nullptr)),
          default_block_bytes_(other.default_block_bytes_),
          total_bytes_allocated_(std::exchange(other.total_bytes_allocated_, 0)) {}

    Arena& operator=(Arena&& other) noexcept {
        if (this != &other) {
            release();
            head_ = std::exchange(other.head_, nullptr);
            default_block_bytes_ = other.default_block_bytes_;
            total_bytes_allocated_ = std::exchange(other.total_bytes_allocated_, 0);
        }
        return *this;
    }

    ~Arena() { release(); }

    [[nodiscard]] void* alloc_raw(size_t bytes, size_t align) {
        assert(align > 0 && (align & (align - 1)) == 0 && "alignment must be power of two");
        const size_t effective_bytes = std::max(bytes, size_t{1});

        if (head_ != nullptr && align <= head_->align) {
            const size_t aligned = align_up(head_->used, align);
            if (aligned <= head_->capacity && effective_bytes <= head_->capacity - aligned) {
                void* ptr = head_->data + aligned;
                head_->used = aligned + effective_bytes;
                return ptr;
            }
        }

        const size_t block_align = std::max(kMinBlockAlign, align);
        const size_t block_cap = std::max(default_block_bytes_, effective_bytes);
        allocate_block(block_cap, block_align);

        void* ptr = head_->data;
        head_->used = effective_bytes;
        return ptr;
    }

    template <typename T, typename... Args>
    [[nodiscard]] T* alloc(Args&&... args) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "Arena only supports trivially destructible types");
        void* mem = alloc_raw(sizeof(T), alignof(T));
        return ::new (mem) T(std::forward<Args>(args)...);
    }

    template <std::ranges::contiguous_range R>
    [[nodiscard]] auto alloc_span(const R& range)
        -> std::span<std::remove_const_t<std::ranges::range_value_t<R>>> {
        using T = std::remove_const_t<std::ranges::range_value_t<R>>;
        static_assert(std::is_trivially_destructible_v<T>,
                      "Arena only supports trivially destructible types");
        static_assert(std::is_trivially_copyable_v<T>,
                      "alloc_span requires trivially copyable elements");

        const size_t count = std::ranges::size(range);
        if (count == 0) {
            return {};
        }
        const size_t bytes = count * sizeof(T);
        void* mem = alloc_raw(bytes, alignof(T));
        std::memcpy(mem, std::ranges::data(range), bytes);
        return {static_cast<T*>(mem), count};
    }

    [[nodiscard]] size_t bytes_allocated() const noexcept { return total_bytes_allocated_; }

    void release() noexcept {
        Block* cur = head_;
        while (cur != nullptr) {
            Block* prev = cur->prev;
            ::operator delete(cur->data, std::align_val_t{cur->align});
            delete cur;
            cur = prev;
        }
        head_ = nullptr;
        total_bytes_allocated_ = 0;
    }

private:
    struct Block {
        std::byte* data;
        size_t capacity;
        size_t used;
        size_t align;
        Block* prev;
    };

    static constexpr size_t align_up(size_t offset, size_t align) noexcept {
        return (offset + (align - 1)) & ~(align - 1);
    }

    void allocate_block(size_t capacity, size_t align) {
        auto* raw = static_cast<std::byte*>(::operator new(capacity, std::align_val_t{align}));
        head_ = new Block{
            .data = raw,
            .capacity = capacity,
            .used = 0,
            .align = align,
            .prev = head_,
        };
        total_bytes_allocated_ += capacity;
    }

    Block* head_ = nullptr;
    size_t default_block_bytes_;
    size_t total_bytes_allocated_ = 0;
};

} // namespace x64c