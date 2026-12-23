#include "../macos/menu/config.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>

template<class F> static void rejects(F run) {
    try { run(); } catch (const std::exception &) { return; }
    assert(false);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const auto root = std::filesystem::path(argv[1]) / "config-fixture";
    if (!std::filesystem::create_directory(root)) return 2;
    const std::string id(32, 'a');
    BridgeStore store(root);
    auto fresh = store.load();
    assert(!fresh.isCore() && !fresh.active().shareScreen);
    rejects([&] { store.resolve(fresh); });
    rejects([&] { store.save(fresh); });
    auto original = root / "CoreS3 Bridge" / "room";
    std::filesystem::create_directory(original.parent_path());
    const std::string bytes = id + "\nmic_" + std::string(32,'f') + "\n100000\n1000001\n";
    std::ofstream(original) << bytes;
    chmod(original.c_str(), 0600);
    auto saved = store.load();
    auto defaults = saved.active().video;
    assert(saved.isCore() && saved.active().shareScreen && defaults.width == 320 &&
           defaults.height == 208 && defaults.fps == 3);
    assert(store.resolve(saved).board == 100000);
    saved.core = {false, {256, 160, 2}};
    saved.device = DeviceSlot::Custom;
    saved.customPair = Pair(id, "desk-2_abc", 19, 27);
    saved.custom = {true, {640, 480, 6}};
    store.save(saved);
    auto restored = store.load();
    assert(!restored.isCore() && restored.active().shareScreen && restored.active().video.fps == 6);
    auto other = store.resolve(restored);
    assert(other.room == "desk-2_abc" && other.mac == 27 && other.board == 19);
    restored.device = DeviceSlot::Core;
    store.save(restored);
    restored = store.load();
    assert(!restored.active().shareScreen && restored.active().video.width == 256);
    assert(store.resolve(restored).board == 100000 && restored.customPair->mac == 27);
    std::ifstream in(original);
    assert(std::string(std::istreambuf_iterator<char>(in), {}) == bytes);
    restored.core.video = {640, 480, 3};
    rejects([&] { store.save(restored); });
    assert(store.load().core.video.width == 256);
    rejects([&] { Pair bad(id, "bad\nname", 2, 3); });
    rejects([&] { Pair bad(id, std::string(64, 'x'), 2, 3); });
    rejects([&] { Pair bad(id, "ok", 8, 8); });
    rejects([&] { Pair bad(id, "ok", 0, 8); });
    rejects([&] { Pair bad("invalid", "ok", 1, 2); });
    for (auto s : {"0", "17px", "12.5", "-1", "", "4294967296"})
        rejects([&] { positiveNumber(s); });
    assert(positiveNumber("12") == 12);
    auto file = root / "Agora Bridge" / "settings.conf";
    struct stat st {};
    assert(stat(file.c_str(), &st)==0 && (st.st_mode & 0777)==0600);
    assert(stat(file.parent_path().c_str(), &st)==0 && (st.st_mode & 0777)==0700);
    chmod(file.c_str(), 0644);
    rejects([&] { store.load(); });
    chmod(file.c_str(), 0600);
    std::ofstream(file) << "truncated";
    rejects([&] { store.load(); });
    std::filesystem::remove(file);
    std::filesystem::create_symlink(original, file);
    rejects([&] { store.load(); });
    rejects([&] { store.save(saved); });
    puts("PASS legacy migration, new install, private settings, switching, validation and unsafe files");
}
