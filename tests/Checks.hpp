#pragma once
#include <iostream>
#include <source_location>
#include <stdexcept>
#include <string_view>

inline void check(bool ok, std::string_view reason,
                  std::source_location where = std::source_location::current()) {
    if (!ok)
        throw std::runtime_error(std::string(where.file_name()) + ":" + std::to_string(where.line()) +
                                 " " + std::string(reason));
}

template <class Action>
void rejects(Action action, std::string_view keyword,
             std::source_location where = std::source_location::current()) {
    try {
        action();
    } catch (const std::exception& e) {
        check(std::string_view(e.what()).find(keyword) != std::string_view::npos, e.what(), where);
        return;
    }
    check(false, "Expected rejection for " + std::string(keyword), where);
}

template <class Body> int runTests(Body body) {
    try {
        body();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
