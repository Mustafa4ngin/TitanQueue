#include "test_helpers.hpp"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    return titantest::TestRunner::instance().run_all();
}
