#pragma once

#include <cstdint>
#include <string_view>

namespace network::java {

struct JavaBlockState {
    std::uint32_t stateId;
    std::string_view name;
    std::string_view properties;
};

// Resolves a Java Edition 1.14.4 (protocol 498) global block-state id to a
// namespaced block name plus canonical "k=v;k=v" properties. Returns nullptr
// for unknown ids.
const JavaBlockState* findJavaBlockState(std::uint32_t stateId);

} // namespace network::java
