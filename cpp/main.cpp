#include "wordpiece.hpp"
#include "../cli/driver.h"

static std::string_view view(buffer b) {
    return {reinterpret_cast<const char *>(b.data), b.n};
}
static int run(buffer vocab, buffer text, output_mode *mode) {
    try {
        const auto model = wordpiece::Model::load(view(vocab));
        for (const auto &t : model.encode(view(text)))
            if (output(mode, t.id, t.start, t.end)) return 1;
        return 0;
    } catch (const std::logic_error &) {
        return 2;
    } catch (const std::bad_alloc &) {
        return 1;
    }
}
int main(int argc, char **argv) { return drive(argc, argv, run); }
