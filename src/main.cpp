#include "client/MainArguments.h"
#include "client/MinecraftClient.h"

#include <exception>
#include <iostream>

int main(int argc, char* argv[]) {
    try {
        const Client::MainArguments arguments = Client::MainArguments::parse(argc, argv);
        for (const auto& ignored : arguments.ignoredArguments) {
            std::cerr << "Ignoring unrecognized argument: " << ignored << '\n';
        }
        Client::MinecraftClient client(arguments);
        client.run();
    } catch (const std::exception& error) {
        std::cerr << "JavaStone: " << error.what() << '\n'
                  << "Usage: JavaStone [client options]\n";
        return 2;
    }

    return 0;
}
