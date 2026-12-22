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

struct BridgeSettings {
    bool coreS3 = true;
    MediaProfile core{true, {}}, custom{false, {640, 360, 5}};
    std::optional<Pair> corePair, customPair;
    std::array<std::string,2> references{};
    void importPair(const char *path) {
        Pair p(path);
        if (p.preset.empty()) throw std::runtime_error("Import a generated mac.agorapair");
        coreS3 = p.preset == "cores3";
        (coreS3 ? core : custom) = {p.share, p.video};
        (coreS3 ? corePair : customPair) = std::move(p);
    }
    const MediaProfile &active() const { return coreS3 ? core : custom; }
    bool isAD35() const { return customPair && customPair->preset == "ad35-s3"; }
    void validate() const {
        if (!core.video.validForCoreS3() || !custom.video.valid() || (!coreS3 && !customPair) ||
            (isAD35() && (custom.video.width>480 || custom.video.height>288)))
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
            (preset != "cores3" && preset != "ad35-s3" && preset != "custom"))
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
        if (!settings.coreS3) return *settings.customPair;
        return settings.corePair ? *settings.corePair : Pair(legacy.c_str());
    }
    BridgeSettings load() const {
        BridgeSettings result;
        if (!privatePath(folder, true) || !privatePath(file, false)) {
            result.coreS3 = std::filesystem::exists(legacy);
            return result;
        }
        std::ifstream in(file);
        std::string version, device, app, channel, remote, local, extra;
        if (!(in >> version >> device) || (version != "agora-bridge-v1" && version != "agora-bridge-v2") ||
            (device != "cores3" && device != "custom"))
            throw std::runtime_error("Unknown bridge settings");
        result.coreS3 = device == "cores3";
        result.core = readProfile(in);
        result.custom = readProfile(in);
        if (version == "agora-bridge-v2") {
            result.corePair = readPair(in, result.references[0]);
            result.customPair = readPair(in, result.references[1]);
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
        privatePath(file, false);
        std::ostringstream out;
        out << "agora-bridge-v2 " << (settings.coreS3 ? "cores3" : "custom") << '\n';
        for (auto profile : {settings.core, settings.custom}) {
            auto v = profile.video;
            out << (profile.shareScreen ? "screen " : "voice ") << v.width << ' ' << v.height << ' ' << v.fps << '\n';
        }
        // Commit the new Keychain records first. Until the atomic rename
        // succeeds the old settings and their secrets are still usable.
        std::array<std::string,2> refs{};
        try {
            size_t i = 0;
            for (const auto *slot : {&settings.corePair, &settings.customPair}) {
                auto &key = refs[i++];
                if (!*slot) { out << "-\n"; continue; }
                const auto &p = **slot;
                if (p.rtcToken()) {
                    if (!vault) throw std::runtime_error("Keychain unavailable");
                    key = vault->add(p.token);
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
            for (const auto &key : refs) if (!key.empty()) vault->remove(key);
            throw;
        }
        settings.references.swap(refs);
        if (vault) for (const auto &key : refs) if (!key.empty()) vault->remove(key);
    }
};
