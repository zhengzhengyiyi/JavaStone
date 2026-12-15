#pragma once

#include <stdexcept>
#include <string>

namespace server::command {

/**
 * Minimal stand-in for com.mojang.brigadier.exceptions.CommandSyntaxException.
 * Carries the translation key and offending input like Java's exception.
 */
class CommandSyntaxException : public std::runtime_error {
public:
    CommandSyntaxException(std::string key, std::string input = {},
                           std::string arg = {}, std::string arg2 = {})
        : std::runtime_error(key), key_(std::move(key)),
          input_(std::move(input)), arg_(std::move(arg)),
          arg2_(std::move(arg2)) {}

    const std::string& key() const { return key_; }
    const std::string& input() const { return input_; }
    const std::string& arg() const { return arg_; }
    const std::string& arg2() const { return arg2_; }

private:
    std::string key_;
    std::string input_;
    std::string arg_;
    std::string arg2_;
};

} // namespace server::command
