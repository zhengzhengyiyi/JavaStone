#pragma once

#include <filesystem>
#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace Texts {

class TranslationStorage {
public:
    bool load(const std::filesystem::path& assetsRoot, const std::string& language = "en_us");
    bool loadJson(const std::string& json);
    std::string get(const std::string& key) const;
    std::string translate(const std::string& key, const std::vector<std::string>& arguments = {}) const;
    bool containsKey(const std::string& key) const;
    std::size_t size() const;

private:
    static std::string normalizeFormatSpecifiers(const std::string& value);

    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, std::string> translations_;
};

class I18n {
public:
    static void setStorage(std::shared_ptr<TranslationStorage> storage);
    static std::string translate(const std::string& key);
    static std::string translate(const std::string& key, const std::vector<std::string>& arguments);
    static bool hasTranslation(const std::string& key);

private:
    static std::shared_ptr<TranslationStorage> storage();
};

}