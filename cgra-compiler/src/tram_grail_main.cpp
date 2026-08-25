#include <cstdlib>
#include <iostream>
#include <string>

#include "fabric/tram_design.h"

namespace {

void usage(const char* program) {
    std::cerr
        << "Usage:\n"
        << "  " << program << " fabric <cgra_adg.json> <operations.json> <fabric.json>\n"
        << "  " << program << " lower <cgra_adg.json> <operations.json> <mapping.json> <config.bit>\n";
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc < 2) {
            usage(argv[0]);
            return EXIT_FAILURE;
        }
        const std::string command = argv[1];
        if (command == "fabric" && argc == 5) {
            TramDesign design(argv[2], argv[3]);
            design.writeFabric(argv[4]);
            std::cout << design.fingerprint() << "\n";
            return EXIT_SUCCESS;
        }
        if (command == "lower" && argc == 6) {
            TramDesign design(argv[2], argv[3]);
            design.writeConfiguration(std::string(argv[4]), std::string(argv[5]));
            return EXIT_SUCCESS;
        }
        usage(argv[0]);
        return EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::cerr << "tram-grail: " << error.what() << "\n";
        return EXIT_FAILURE;
    }
}
