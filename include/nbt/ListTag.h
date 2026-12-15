#pragma once

#include "nbt/Tag.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace nbt {

class CompoundTag;

/**
 * Java net.minecraft.nbt.ListTag (AbstractListTag<Tag>): homogeneous
 * element type tracked in elementType_; type 0 (EndTag) means empty.
 */
class ListTag : public Tag {
public:
    ListTag();

    std::uint8_t getType() const override { return 9; }
    void write(class DataOutput& output) const override;
    std::shared_ptr<Tag> copy() const override;
    const TagReader& getReader() const override;
    std::string toString() const override;
    bool equals(const Tag& other) const override;

    // Java AbstractListTag add/set semantics: type 0 elements and
    // mismatched types are rejected (add returns false; set/addAt throw).
    bool add(std::shared_ptr<Tag> tag);
    bool addAt(std::size_t index, std::shared_ptr<Tag> tag);
    bool set(std::size_t index, std::shared_ptr<Tag> tag);
    std::shared_ptr<Tag> remove(std::size_t index);
    void clear();

    std::shared_ptr<Tag> get(std::size_t index) const;
    std::size_t size() const { return tags_.size(); }
    bool isEmpty() const { return tags_.empty(); }
    int getElementType() const { return elementType_; }

    // Java ListTag index getters (return default on wrong type/index).
    std::shared_ptr<CompoundTag> getCompound(std::size_t index) const;
    std::shared_ptr<ListTag> getList(std::size_t index) const;
    std::int16_t getShort(std::size_t index) const;
    std::int32_t getInt(std::size_t index) const;
    std::vector<std::int32_t> getIntArray(std::size_t index) const;
    double getDouble(std::size_t index) const;
    float getFloat(std::size_t index) const;
    std::string getString(std::size_t index) const;
    bool contains(const Tag& tag) const;

    // Read-side constructor used by TagReaders (payload already parsed).
    static std::shared_ptr<ListTag> of(std::vector<std::shared_ptr<Tag>> tags,
                                       int elementType);

private:
    bool canAdd(const Tag* tag) const;
    void forgetTypeIfEmpty();

    std::vector<std::shared_ptr<Tag>> tags_;
    int elementType_ = 0;
};

} // namespace nbt
