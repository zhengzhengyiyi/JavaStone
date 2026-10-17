#include "render/ShaderProgram.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <array>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Render {
namespace {

std::string shaderLog(GLuint shader) {
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    if (length <= 1) return {};
    std::vector<GLchar> log(static_cast<std::size_t>(length));
    GLsizei written = 0;
    glGetShaderInfoLog(shader, length, &written, log.data());
    return std::string(log.data(), static_cast<std::size_t>(written));
}

std::string programLog(GLuint program) {
    GLint length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    if (length <= 1) return {};
    std::vector<GLchar> log(static_cast<std::size_t>(length));
    GLsizei written = 0;
    glGetProgramInfoLog(program, length, &written, log.data());
    return std::string(log.data(), static_cast<std::size_t>(written));
}

}

ShaderProgram::ShaderProgram(const std::string& vertexSource, const std::string& fragmentSource) {
    const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexSource);
    GLuint fragment = 0;
    GLuint program = 0;
    try {
        fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
        program = glCreateProgram();
        if (program == 0) throw std::runtime_error("OpenGL failed to create a shader program");
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);

        GLint linked = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (linked != GL_TRUE) {
            throw std::runtime_error("Shader program link failed:\n" + programLog(program));
        }
        id_ = program;
    } catch (...) {
        if (program != 0) glDeleteProgram(program);
        if (fragment != 0) glDeleteShader(fragment);
        glDeleteShader(vertex);
        throw;
    }

    glDetachShader(id_, vertex);
    glDetachShader(id_, fragment);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
}

ShaderProgram::~ShaderProgram() { release(); }

ShaderProgram::ShaderProgram(ShaderProgram&& other) noexcept
    : id_(std::exchange(other.id_, 0)), uniformLocations_(std::move(other.uniformLocations_)) {}

ShaderProgram& ShaderProgram::operator=(ShaderProgram&& other) noexcept {
    if (this != &other) {
        release();
        id_ = std::exchange(other.id_, 0);
        uniformLocations_ = std::move(other.uniformLocations_);
    }
    return *this;
}

void ShaderProgram::use() const { glUseProgram(static_cast<GLuint>(id_)); }
void ShaderProgram::stopUsing() { glUseProgram(0); }

int ShaderProgram::getUniformLocation(const std::string& name) const {
    const int location = findUniformLocation(name);
    if (location < 0) throw std::invalid_argument("Shader uniform not found: " + name);
    return location;
}

void ShaderProgram::setUniform(const std::string& name, int value) const {
    const int location = findUniformLocation(name);
    if (location >= 0) glUniform1i(location, value);
}

void ShaderProgram::setUniform(const std::string& name, float value) const {
    const int location = findUniformLocation(name);
    if (location >= 0) glUniform1f(location, value);
}

void ShaderProgram::setUniform2(const std::string& name, float x, float y) const {
    const int location = findUniformLocation(name);
    if (location >= 0) glUniform2f(location, x, y);
}

void ShaderProgram::setUniform3(const std::string& name, float x, float y, float z) const {
    const int location = findUniformLocation(name);
    if (location >= 0) glUniform3f(location, x, y, z);
}

void ShaderProgram::setUniform4(const std::string& name, float x, float y, float z, float w) const {
    const int location = findUniformLocation(name);
    if (location >= 0) glUniform4f(location, x, y, z, w);
}

void ShaderProgram::setUniformMatrix4(const std::string& name, const float* values, bool transpose) const {
    const int location = findUniformLocation(name);
    if (location >= 0) glUniformMatrix4fv(location, 1, transpose ? GL_TRUE : GL_FALSE, values);
}

std::uint32_t ShaderProgram::getId() const { return id_; }

std::uint32_t ShaderProgram::compileShader(unsigned int type, const std::string& source) {
    const GLuint shader = glCreateShader(static_cast<GLenum>(type));
    if (shader == 0) throw std::runtime_error("OpenGL failed to create a shader object");

    const GLchar* sourcePointer = source.c_str();
    const GLint sourceLength = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &sourcePointer, &sourceLength);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        const std::string log = shaderLog(shader);
        glDeleteShader(shader);
        throw std::runtime_error("Shader compilation failed:\n" + log);
    }
    return shader;
}

int ShaderProgram::findUniformLocation(const std::string& name) const {
    const auto cached = uniformLocations_.find(name);
    if (cached != uniformLocations_.end()) return cached->second;
    const int location = glGetUniformLocation(static_cast<GLuint>(id_), name.c_str());
    uniformLocations_.emplace(name, location);
    return location;
}

void ShaderProgram::release() noexcept {
    if (id_ != 0) {
        glDeleteProgram(static_cast<GLuint>(id_));
        id_ = 0;
        uniformLocations_.clear();
    }
}

}