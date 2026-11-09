#pragma once

#include <cstddef>
#include <deque>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace util {

/**
 * Registry<T> mirrors Java's net.minecraft.util.registry.Registry:
 * a single append-only table mapping a namespaced identifier to a value,
 * with sequential raw ids. registerObject() plays the role of
 * Registry.register(Registries.X, id, value) and returns the registered
 * object so callers can keep a reference, like Java's return value.
 *
 * Entries live in a deque so references/pointers stay valid as the
 * registry grows (Java objects are heap-stable the same way).
 */
template <typename T>
class Registry {
public:
    struct Entry {
        int rawId = -1;
        std::string identifier;
        T value;
    };

    /**
     * Registers `value` under `identifier`. When `rawId` is negative the
     * next sequential id is assigned; pass an explicit id when the value
     * carries a stable protocol id (e.g. item ids). Returns a reference
     * to the stored value — the equivalent of Java's register() result.
     * Duplicate identifiers are rejected, like Java's registry.
     */
    T& registerObject(std::string identifier, T value, int rawId = -1) {
        std::unique_lock lock(mutex_);
        if (byName_.find(identifier) != byName_.end()) {
            throw std::runtime_error("Duplicate registry entry: " + identifier);
        }
        if (rawId < 0) rawId = static_cast<int>(entries_.size());
        if (byId_.find(rawId) != byId_.end()) {
            throw std::runtime_error("Duplicate registry raw id: " + std::to_string(rawId));
        }
        entries_.push_back({rawId, identifier, std::move(value)});
        Entry& entry = entries_.back();
        byName_.emplace(entry.identifier, entries_.size() - 1);
        byId_.emplace(entry.rawId, entries_.size() - 1);
        return entry.value;
    }

    /** Registers without duplicate-identifier checks; keeps the first
     *  entry for a name. Used for block state variants which share the
     *  base block's identifier but need distinct raw ids. */
    T& registerVariantObject(std::string identifier, T value, int rawId = -1) {
        std::unique_lock lock(mutex_);
        if (rawId < 0) rawId = static_cast<int>(entries_.size());
        if (byId_.find(rawId) != byId_.end()) {
            throw std::runtime_error("Duplicate registry raw id: " + std::to_string(rawId));
        }
        entries_.push_back({rawId, identifier, std::move(value)});
        Entry& entry = entries_.back();
        byName_.emplace(entry.identifier, entries_.size() - 1); // first wins
        byId_.emplace(entry.rawId, entries_.size() - 1);
        return entry.value;
    }

    const Entry* get(std::string_view identifier) const {
        std::shared_lock lock(mutex_);
        const auto it = byName_.find(std::string(identifier));
        return it == byName_.end() ? nullptr : &entries_[it->second];
    }

    const Entry* get(int rawId) const {
        std::shared_lock lock(mutex_);
        const auto it = byId_.find(rawId);
        return it == byId_.end() ? nullptr : &entries_[it->second];
    }

    const T* value(std::string_view identifier) const {
        const Entry* e = get(identifier);
        return e ? &e->value : nullptr;
    }

    const T* value(int rawId) const {
        const Entry* e = get(rawId);
        return e ? &e->value : nullptr;
    }

    int getId(std::string_view identifier) const {
        const Entry* e = get(identifier);
        return e ? e->rawId : -1;
    }

    bool contains(std::string_view identifier) const {
        std::shared_lock lock(mutex_);
        return byName_.find(std::string(identifier)) != byName_.end();
    }

    // Returns a snapshot copy: the live deque can't be handed out safely
    // because append-only registration may run on worker threads while a
    // caller iterates (chunk workers call this per generated chunk).
    std::deque<Entry> entries() const {
        std::shared_lock lock(mutex_);
        return entries_;
    }
    std::size_t size() const {
        std::shared_lock lock(mutex_);
        return entries_.size();
    }

private:
    mutable std::shared_mutex mutex_;
    std::deque<Entry> entries_;
    std::unordered_map<std::string, std::size_t> byName_;
    std::unordered_map<int, std::size_t> byId_;
};

} // namespace util
