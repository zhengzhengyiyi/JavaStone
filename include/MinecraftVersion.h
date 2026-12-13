#include <string>

namespace Version {
    class MinecraftVersion {
        public:
            static MinecraftVersion create();

            MinecraftVersion();
            ~MinecraftVersion();

            std::string id() const;
            std::string getName() const;

        private:
            std::string id_;
    };
}