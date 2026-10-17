#include "render/Buffer.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <limits>
#include <stdexcept>
#include <utility>

namespace Render {
namespace {

GLenum toGlTarget(BufferTarget target) {
    switch (target) {
    case BufferTarget::Array: return GL_ARRAY_BUFFER;
    case BufferTarget::ElementArray: return GL_ELEMENT_ARRAY_BUFFER;
    }
    throw std::invalid_argument("Unknown OpenGL buffer target");
}

GLenum toGlUsage(BufferUsage usage) {
    switch (usage) {
    case BufferUsage::StaticDraw: return GL_STATIC_DRAW;
    case BufferUsage::DynamicDraw: return GL_DYNAMIC_DRAW;
    case BufferUsage::StreamDraw: return GL_STREAM_DRAW;
    }
    throw std::invalid_argument("Unknown OpenGL buffer usage");
}

}

Buffer::Buffer(BufferTarget target) : target_(target) {
    GLuint id = 0;
    glGenBuffers(1, &id);
    id_ = id;
    if (id_ == 0) throw std::runtime_error("OpenGL failed to create a buffer");
}

Buffer::~Buffer() { release(); }

Buffer::Buffer(Buffer&& other) noexcept
    : id_(std::exchange(other.id_, 0)), size_(std::exchange(other.size_, 0)), target_(other.target_) {}

Buffer& Buffer::operator=(Buffer&& other) noexcept {
    if (this != &other) {
        release();
        id_ = std::exchange(other.id_, 0);
        size_ = std::exchange(other.size_, 0);
        target_ = other.target_;
    }
    return *this;
}

void Buffer::bind() const {
    glBindBuffer(toGlTarget(target_), static_cast<GLuint>(id_));
}

void Buffer::unbind() const {
    glBindBuffer(toGlTarget(target_), 0);
}

void Buffer::upload(const void* data, std::size_t byteCount, BufferUsage usage) {
    if (byteCount > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max())) {
        throw std::length_error("OpenGL buffer upload exceeds GLsizeiptr capacity");
    }
    bind();
    glBufferData(toGlTarget(target_), static_cast<GLsizeiptr>(byteCount), data, toGlUsage(usage));
    size_ = byteCount;
}

void Buffer::update(std::size_t byteOffset, const void* data, std::size_t byteCount) {
    if (byteOffset > size_ || byteCount > size_ - byteOffset) {
        throw std::out_of_range("OpenGL buffer update exceeds the allocated data range");
    }
    if (byteOffset > static_cast<std::size_t>(std::numeric_limits<GLintptr>::max()) ||
        byteCount > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max())) {
        throw std::length_error("OpenGL buffer update exceeds pointer-sized limits");
    }
    bind();
    glBufferSubData(toGlTarget(target_), static_cast<GLintptr>(byteOffset),
                    static_cast<GLsizeiptr>(byteCount), data);
}

std::uint32_t Buffer::getId() const { return id_; }
std::size_t Buffer::getSize() const { return size_; }
BufferTarget Buffer::getTarget() const { return target_; }

void Buffer::release() noexcept {
    if (id_ != 0) {
        const GLuint id = static_cast<GLuint>(id_);
        glDeleteBuffers(1, &id);
        id_ = 0;
        size_ = 0;
    }
}

}