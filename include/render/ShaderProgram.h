#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace Render {

class ShaderProgram {
public:
    ShaderProgram(const std::string& vertexSource, const std::string& fragmentSource);
    ~ShaderProgram();

    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram& operator=(const ShaderProgram&) = delete;
    ShaderProgram(ShaderProgram&& other) noexcept;
    ShaderProgram& operator=(ShaderProgram&& other) noexcept;

    void use() const;
    static void stopUsing();

    int getUniformLocation(const std::string& name) const;
    void setUniform(const std::string& name, int value) const;
    void setUniform(const std::string& name, float value) const;
    void setUniform2(const std::string& name, float x, float y) const;
    void setUniform3(const std::string& name, float x, float y, float z) const;
    void setUniform4(const std::string& name, float x, float y, float z, float w) const;
    void setUniformMatrix4(const std::string& name, const float* values, bool transpose = false) const;

    std::uint32_t getId() const;

private:
    static std::uint32_t compileShader(unsigned int type, const std::string& source);
    int findUniformLocation(const std::string& name) const;
    void release() noexcept;

    std::uint32_t id_ = 0;
    mutable std::unordered_map<std::string, int> uniformLocations_;
};

}