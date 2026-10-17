#pragma once

#include <cstddef>
#include <cstdint>

namespace Render {

enum class BufferTarget {
    Array,
    ElementArray
};

enum class BufferUsage {
    StaticDraw,
    DynamicDraw,
    StreamDraw
};

class Buffer {
public:
    explicit Buffer(BufferTarget target = BufferTarget::Array);
    ~Buffer();

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    Buffer(Buffer&& other) noexcept;
    Buffer& operator=(Buffer&& other) noexcept;

    void bind() const;
    void unbind() const;
    void upload(const void* data, std::size_t byteCount,
                BufferUsage usage = BufferUsage::StaticDraw);
    void update(std::size_t byteOffset, const void* data, std::size_t byteCount);

    std::uint32_t getId() const;
    std::size_t getSize() const;
    BufferTarget getTarget() const;

private:
    void release() noexcept;

    std::uint32_t id_ = 0;
    std::size_t size_ = 0;
    BufferTarget target_;
};

}