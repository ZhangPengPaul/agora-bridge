#include "../macos/duration.hpp"
#include <cassert>
int main() {
    assert(parseDuration("15") == 15);
    assert(parseDuration("3600") == 3600);
    assert(parseDuration("forever") == 0);
    for (auto bad : {"", "-1", "0", "000", "1m", "1.5", "99999999999"}) {
        try { parseDuration(bad); assert(false); }
        catch (const std::invalid_argument &) {}
    }
}
