#pragma once
#include "../pair.hpp"
#include "../screen.hpp"
#include <array>
#include <cerrno>
#include <filesystem>
#include <optional>
#include <sstream>

struct TokenVault {
    virtual ~TokenVault() = default;
    virtual std::string add(const std::string &token) = 0;
    virtual std::string read(const std::string &key) = 0;
    virtual void remove(const std::string &key) = 0;
};

struct MediaProfile {
    bool shareScreen = false;
    VideoConfig video;
};

// Values match the menu order. AD35-S3 and manual profiles retain the v2 slot.
enum class DeviceSlot { Core, Custom, Mosaico };

struct BridgeSettings {
    DeviceSlot device = DeviceSlot::Core;
    MediaProfile core{true, {}}, custom{false, {640, 360, 5}}, mosaico{false, {480, 416, 3}};
    std::optional<Pair> corePair, customPair, mosaicoPair;
    std::array<std::string,3> references{};

    bool isCore() const { return device == DeviceSlot::Core; }
    bool isMosaico() const { return device == DeviceSlot::Mosaico; }
    bool isAD35() const { return device == DeviceSlot::Custom && customPair && customPair->preset == "ad35-s3"; }
    const char *preset() const {
        return isCore() ? "cores3" : isMosaico() ? "esp-mosaico" : isAD35() ? "ad35-s3" : "custom";
    }
    MediaProfile &active() { return isCore() ? core : isMosaico() ? mosaico : custom; }
    const MediaProfile &active() const { return isCore() ? core : isMosaico() ? mosaico : custom; }
    std::optional<Pair> &selectedPair() { return isCore() ? corePair : isMosaico() ? mosaicoPair : customPair; }
    const std::optional<Pair> &selectedPair() const {
        return isCore() ? corePair : isMosaico() ? mosaicoPair : customPair;
    }
    void importPair(const char *path) {
        Pair p(path);
        if (p.preset.empty()) throw std::runtime_error("Import a generated mac.agorapair");
        device = p.preset == "cores3" ? DeviceSlot::Core :
                 p.preset == "esp-mosaico" ? DeviceSlot::Mosaico : DeviceSlot::Custom;
        active() = {p.share, p.video};
        selectedPair() = std::move(p);
    }
    void validate() const {
        if (!core.video.validForCoreS3() || !custom.video.valid() ||
            (!isCore() && !selectedPair()) || !Pair::fitsPreset("esp-mosaico", mosaico.video) ||
            (mosaicoPair && mosaicoPair->preset != "esp-mosaico") ||
            (corePair && corePair->preset != "cores3") ||
            (customPair && !customPair->preset.empty() && customPair->preset != "custom" &&
             (customPair->preset != "ad35-s3" || !Pair::fitsPreset("ad35-s3", custom.video))))
            throw std::invalid_argument("Invalid device settings");
    }
};

// The original room remains a separate, read-only preset. Never silently fall
// back to sharing the desktop if a previously saved configuration is invalid.
class BridgeStore {
    using Path = std::filesystem::path;
    Path legacy, folder, file;
    TokenVault *vault;

    std::optional<Pair> readPair(std::istream &in, std::string &reference) const {
        std::string auth, preset, project, channel, remote, local, key;
        if (!(in >> auth)) throw std::runtime_error("Missing pair record");
        if (auth == "-") return std::nullopt;
        if (!(in >> preset >> project >> channel >> remote >> local >> key) ||
            (preset != "cores3" && preset != "ad35-s3" && preset != "esp-mosaico" && preset != "custom"))
            throw std::runtime_error("Incomplete pairing");
        if (auth == "token") {
            if (!vault || key == "-") throw std::runtime_error("Missing Keychain reference");
            reference = key;
            key = vault->read(reference);
        }
        Pair p(project, channel, positiveNumber(remote), positiveNumber(local), Pair::credential(auth,key));
        p.preset = preset;
        return p;
    }
    static bool privatePath(const Path &path, bool directory) {
        struct stat st {};
        if (lstat(path.c_str(), &st)) {
            if (errno == ENOENT) return false;
            throw std::runtime_error("Cannot access settings");
        }
        if (st.st_uid != getuid() || (st.st_mode & 0077) ||
            (directory ? !S_ISDIR(st.st_mode) : !S_ISREG(st.st_mode) || st.st_size > 2048))
            throw std::runtime_error("Unsafe settings path");
        return true;
    }
    static MediaProfile readProfile(std::istream &in) {
        std::string mode, width, height, fps;
        if (!(in >> mode >> width >> height >> fps) || (mode != "screen" && mode != "voice"))
            throw std::runtime_error("Invalid media settings");
        return {mode == "screen", {videoNumber(width), videoNumber(height), videoNumber(fps)}};
    }
  public:
    explicit BridgeStore(const Path &support, TokenVault *secrets = nullptr)
        : legacy(support / "CoreS3 Bridge" / "room"), folder(support / "Agora Bridge"),
          file(folder / "settings.conf"), vault(secrets) {}
    Pair resolve(const BridgeSettings &settings) const {
        settings.validate();
        const auto &pair = settings.selectedPair();
        return pair ? *pair : Pair(legacy.c_str());
    }
    BridgeSettings load() const {
        BridgeSettings result;
        if (!privatePath(folder, true) || !privatePath(file, false)) {
            result.device = std::filesystem::exists(legacy) ? DeviceSlot::Core : DeviceSlot::Custom;
            return result;
        }
        std::ifstream in(file);
        std::string version, device, app, channel, remote, local, extra;
        if (!(in >> version >> device)) throw std::runtime_error("Incomplete settings");
        bool v3 = version == "agora-bridge-v3";
        if (!v3 && version != "agora-bridge-v1" && version != "agora-bridge-v2")
            throw std::runtime_error("Unknown bridge settings");
        if (device == "cores3") result.device = DeviceSlot::Core;
        else if (device == "custom") result.device = DeviceSlot::Custom;
        else if (v3 && device == "esp-mosaico") result.device = DeviceSlot::Mosaico;
        else throw std::runtime_error("Unknown device");
        result.core = readProfile(in);
        result.custom = readProfile(in);
        if (v3) result.mosaico = readProfile(in);
        if (v3 || version == "agora-bridge-v2") {
            result.corePair = readPair(in, result.references[0]);
            result.customPair = readPair(in, result.references[1]);
            if (v3) result.mosaicoPair = readPair(in, result.references[2]);
        } else {
            if (!(in >> app)) throw std::runtime_error("Incomplete settings");
            if (app != "-") {
                if (!(in >> channel >> remote >> local)) throw std::runtime_error("Incomplete pairing");
                result.customPair.emplace(app, channel, positiveNumber(remote), positiveNumber(local));
            }
        }
        if (in >> extra || !in.eof()) throw std::runtime_error("Unexpected settings data");
        result.validate();
        return result;
    }
    void save(BridgeSettings &settings) const {
        (void)resolve(settings);
        if (!privatePath(folder, true) && mkdir(folder.c_str(), 0700))
            throw std::runtime_error("Cannot create settings folder");
        // Refuse to replace another profile if startup could not read its Keychain item.
        const BridgeSettings previous = load();
        if (previous.references != settings.references)
            throw std::runtime_error("Pairing settings changed; reopen Bridge");
        std::ostringstream out;
        // Keep writing v2 until a Mosaico profile is actually saved.
        const bool v3 = settings.mosaicoPair.has_value();
        out << (v3 ? "agora-bridge-v3 " : "agora-bridge-v2 ")
            << (settings.isCore() ? "cores3" : settings.isMosaico() ? "esp-mosaico" : "custom") << '\n';
        auto writeProfile = [&](const MediaProfile &profile) {
            auto v = profile.video;
            out << (profile.shareScreen ? "screen " : "voice ") << v.width << ' ' << v.height << ' ' << v.fps << '\n';
        };
        writeProfile(settings.core);
        writeProfile(settings.custom);
        if (v3) writeProfile(settings.mosaico);
        // Commit the new Keychain records first. Until the atomic rename
        // succeeds the old settings and their secrets are still usable.
        std::array<std::string,3> refs{};
        try {
            const std::optional<Pair> *slots[] = {&settings.corePair, &settings.customPair, &settings.mosaicoPair};
            const std::optional<Pair> *old[] = {&previous.corePair, &previous.customPair, &previous.mosaicoPair};
            for (size_t i = 0; i < (v3 ? 3u : 2u); ++i) {
                auto &key = refs[i];
                if (!*slots[i]) { out << "-\n"; continue; }
                const auto &p = **slots[i];
                if (p.rtcToken()) {
                    if (!vault) throw std::runtime_error("Keychain unavailable");
                    // Adding Mosaico must not rotate the other boards' existing references.
                    key = (*old[i] && (*old[i])->token == p.token)
                        ? previous.references[i] : vault->add(p.token);
                    if (key.empty()) throw std::runtime_error("Missing Keychain item");
                }
                out << (p.rtcToken() ? "token " : "app_id_only ")
                    << (p.preset.empty() ? "custom" : p.preset) << ' ' << p.app << ' ' << p.room << ' '
                    << p.board << ' ' << p.mac << ' ' << (key.empty() ? "-" : key) << '\n';
            }
            const auto bytes = out.str();
            auto temp = (folder / ".settings.XXXXXX").string();
            const int fd = mkstemp(temp.data());
            if (fd < 0) throw std::runtime_error("Cannot stage settings");
            bool ok = fchmod(fd, 0600) == 0 && write(fd, bytes.data(), bytes.size()) == ssize_t(bytes.size()) &&
                      fsync(fd) == 0;
            if (close(fd) || !ok || rename(temp.c_str(), file.c_str())) {
                unlink(temp.c_str());
                throw std::runtime_error("Cannot save settings");
            }
        } catch (...) {
            for (size_t i = 0; i < refs.size(); ++i)
                if (!refs[i].empty() && refs[i] != previous.references[i]) vault->remove(refs[i]);
            throw;
        }
        settings.references.swap(refs);
        if (vault) for (size_t i = 0; i < refs.size(); ++i)
            if (!refs[i].empty() && refs[i] != settings.references[i]) vault->remove(refs[i]);
    }
};
