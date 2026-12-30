#include "../cpp/wordpiece.hpp"
#include <cassert>
#include <iostream>
int main() {
    const auto model = wordpiece::Model::load(std::string("[UNK]\na\n##b"));
    const auto t = model.encode("ab abx");
    assert(model.size() == 3 && t.size() == 3);
    assert(t[0].id == 1 && t[1].id == 2 && t[2].id == 0);
    assert(t[2].start == 3 && t[2].end == 6);
    assert(model.encode("").empty());
    try { model.encode("ab\xff"); return 1; } catch (const std::invalid_argument &) {}
    try { model.encode(std::string(1048577, 'a')); return 1; } catch (const std::length_error &) {}
    try { wordpiece::Model::load("missing"); return 1; } catch (const std::invalid_argument &) {}
    std::cout << "C++ API passed\n";
}
