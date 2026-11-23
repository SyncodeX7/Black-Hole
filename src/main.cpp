#include <algorithm>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "app.hpp"
#include "core/config.hpp"
#include "core/log.hpp"

int main(int argc, char** argv) {
    std::vector<std::string> args;
    args.reserve(static_cast<size_t>(std::max(argc - 1, 0)));
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    eh::Config config;
    std::string error;
    if (!eh::parseArgs(args, config, error)) {
        std::fprintf(stderr, "error: %s\n\n", error.c_str());
        std::fprintf(stderr, "Try 'event-horizon --help'.\n");
        return 2;
    }
    if (config.showHelp) {
        std::fputs(eh::usage().c_str(), stdout);
        return 0;
    }
    if (config.showVersion) {
        std::printf("%s\n", eh::versionString().c_str());
        return 0;
    }
    if (config.verbose) {
        eh::setLogLevel(eh::LogLevel::Debug);
    }

    try {
        return eh::runApplication(config);
    } catch (const std::exception& exception) {
        eh::finishProgress();
        std::fprintf(stderr, "fatal: %s\n", exception.what());
        return 1;
    }
}
