#include <iostream>

using namespace std;

namespace Verison {
    class MinecraftVersion {
        public:
            MinecraftVersion static create();

            MinecraftVersion();
            ~MinecraftVersion();

            string id();
            string getName();
    };
}