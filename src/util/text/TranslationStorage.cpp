#include "util/text/TranslationStorage.h"

#include "util/text/JsonValue.h"

#include <fstream>
#include <mutex>
#include <sstream>
#include <utility>

namespace Texts {
namespace {

std::shared_ptr<TranslationStorage>& activeStorage() {
    static std::shared_ptr<TranslationStorage> instance = std::make_shared<TranslationStorage>();
    return instance;
}

std::mutex& activeStorageMutex() {
    static std::mutex mutex;
    return mutex;
}

std::string formatTranslation(const std::string& pattern, const std::vector<std::string>& arguments) {
    std::string output;
    output.reserve(pattern.size());
    std::size_t sequentialIndex = 0;
    for (std::size_t index = 0; index < pattern.size();) {
        if (pattern[index] != '%') {
            output.push_back(pattern[index++]);
            continue;
        }

        if (index + 1 < pattern.size() && pattern[index + 1] == '%') {
            output.push_back('%');
            index += 2;
            continue;
        }

        const std::size_t specifierStart = index++;
        std::size_t argumentIndex = sequentialIndex;
        const std::size_t digitsStart = index;
        while (index < pattern.size() && pattern[index] >= '0' && pattern[index] <= '9') ++index;
        if (index > digitsStart && index < pattern.size() && pattern[index] == '$') {
            argumentIndex = static_cast<std::size_t>(std::stoul(pattern.substr(digitsStart, index - digitsStart)) - 1);
            ++index;
        } else {
            index = digitsStart;
        }

        while (index < pattern.size() && ((pattern[index] >= '0' && pattern[index] <= '9') || pattern[index] == '.')) ++index;
        if (index >= pattern.size() || pattern[index] != 's' || argumentIndex >= arguments.size()) {
            output.append(pattern, specifierStart, index - specifierStart + (index < pattern.size() ? 1 : 0));
            if (index < pattern.size()) ++index;
            continue;
        }
        output += arguments[argumentIndex];
        if (argumentIndex == sequentialIndex) ++sequentialIndex;
        ++index;
    }
    return output;
}

}

bool TranslationStorage::load(const std::filesystem::path& assetsRoot, const std::string& language) {
    std::ifstream file(assetsRoot / "minecraft" / "lang" / (language + ".json"), std::ios::binary);
    if (!file) {
        std::unique_lock lock(mutex_);
        translations_.clear();
        return false;
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    return loadJson(contents.str());
}

bool TranslationStorage::loadJson(const std::string& json) {
    const JsonValue root = JsonValue::parse(json);
    if (!root.isObject()) return false;

    std::unordered_map<std::string, std::string> loaded;
    loaded.reserve(root.asObject().size());
    for (const auto& entry : root.asObject()) {
        if (entry.second.isString()) {
            loaded.emplace(entry.first, normalizeFormatSpecifiers(entry.second.asString()));
        }
    }

    std::unique_lock lock(mutex_);
    translations_.swap(loaded);
    return true;
}

std::string TranslationStorage::get(const std::string& key) const {
    std::shared_lock lock(mutex_);
    const auto found = translations_.find(key);
    return found == translations_.end() ? key : found->second;
}

std::string TranslationStorage::translate(const std::string& key,
                                          const std::vector<std::string>& arguments) const {
    return formatTranslation(get(key), arguments);
}

bool TranslationStorage::containsKey(const std::string& key) const {
    std::shared_lock lock(mutex_);
    return translations_.find(key) != translations_.end();
}

std::size_t TranslationStorage::size() const {
    std::shared_lock lock(mutex_);
    return translations_.size();
}

std::string TranslationStorage::normalizeFormatSpecifiers(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size();) {
        if (value[index] != '%' || index + 1 >= value.size() || value[index + 1] == '%') {
            result.push_back(value[index++]);
            continue;
        }

        const std::size_t start = index++;
        const std::size_t positionalStart = index;
        while (index < value.size() && value[index] >= '0' && value[index] <= '9') ++index;
        if (index < value.size() && value[index] == '$') {
            ++index;
        } else {
            index = positionalStart;
        }
        while (index < value.size() && ((value[index] >= '0' && value[index] <= '9') || value[index] == '.')) ++index;
        if (index < value.size() && (value[index] == 'd' || value[index] == 'f')) {
            result.append(value, start, index - start);
            result.push_back('s');
            ++index;
        } else {
            result.append(value, start, index - start);
            if (index < value.size()) result.push_back(value[index++]);
        }
    }
    return result;
}

void I18n::setStorage(std::shared_ptr<TranslationStorage> value) {
    std::lock_guard lock(activeStorageMutex());
    activeStorage() = value ? std::move(value) : std::make_shared<TranslationStorage>();
}

std::shared_ptr<TranslationStorage> I18n::storage() {
    std::lock_guard lock(activeStorageMutex());
    return activeStorage();
}

std::string I18n::translate(const std::string& key) {
    return storage()->get(key);
}

std::string I18n::translate(const std::string& key, const std::vector<std::string>& arguments) {
    return storage()->translate(key, arguments);
}

bool I18n::hasTranslation(const std::string& key) {
    return storage()->containsKey(key);
}

}