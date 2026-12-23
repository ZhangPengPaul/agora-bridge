#include "../macos/menu/config.hpp"
#include <cassert>
#include <map>
#include <iostream>

struct Memory : TokenVault {
    std::map<std::string,std::string> values;
    int next = 0;
    std::string add(const std::string &token) override {
        auto key = "stub-key-" + std::to_string(++next);
        values[key]=token;
        return key;
    }
    std::string read(const std::string &key) override { return values.at(key); }
    void remove(const std::string &key) override { values.erase(key); }
};

template<class F> static void rejects(F f) {
    try { f(); } catch (const std::exception &) { return; }
    assert(false);
}

int main(int argc,char **argv) {
    assert(argc==2);
    Memory vault;
    auto root=std::filesystem::path(argv[1]);
    BridgeStore store(root,&vault);
    auto state=store.load();
    std::string app(32,'a'), secret="007"+std::string(509,'T');
    auto profile=root/"mac.agorapair";
    auto stage=[&](const std::string &auth, const std::string &token) {
        std::ofstream(profile)<<"agora-pair-v2\nad35-s3\n"<<auth<<"\nscreen\n480 288 3\n"
                              <<app<<"\nmy-channel\n1002\n1001\n"<<token<<"\n";
        chmod(profile.c_str(),0600);
    };
    stage("token",secret);
    state.importPair(profile.c_str());
    assert(!state.isCore() && state.custom.video.width==480 && state.custom.shareScreen);
    store.save(state);
    assert(store.load().isAD35());
    auto tooLarge = store.load();
    tooLarge.custom.video.width = 640;
    rejects([&]{store.save(tooLarge);});
    std::ifstream file(root/"Agora Bridge"/"settings.conf");
    std::string settings((std::istreambuf_iterator<char>(file)),{});
    assert(settings.find(secret)==std::string::npos);
    auto pair=store.resolve(store.load());
    assert(pair.mac==1001 && pair.board==1002 && pair.rtcToken() && secret==pair.rtcToken());
    assert(Pair(profile.c_str()).token==secret);
    chmod(profile.c_str(),0644);
    rejects([&]{state.importPair(profile.c_str());});
    stage("token","-");
    rejects([&]{state.importPair(profile.c_str());});
    stage("app_id_only",secret);
    rejects([&]{state.importPair(profile.c_str());});
    stage("token",std::string(32,'a'));
    rejects([&]{state.importPair(profile.c_str());});
    stage("token",secret+"x");
    rejects([&]{state.importPair(profile.c_str());});
    stage("app_id_only","-");
    auto debug=Pair(profile.c_str());
    assert(!debug.rtcToken());
    state.device=DeviceSlot::Core;
    debug.preset="cores3";
    state.corePair=debug;
    store.save(state);
    assert(!store.resolve(store.load()).rtcToken());
    assert(vault.values.size()==1 && store.load().customPair->token==secret);
    // A third import must preserve both v2 profiles, with isolated Keychain references.
    auto square = [&](int h) {
        std::ofstream(profile)<<"agora-pair-v2\nesp-mosaico\ntoken\nscreen\n480 "<<h<<" 3\n"
                              <<app<<"\nmosaico-test\n99\n101\n007"<<std::string(60,'M')<<"\n";
        chmod(profile.c_str(),0600);
    };
    const auto ad35Ref = state.references[1];
    square(418);
    rejects([&]{state.importPair(profile.c_str());});
    square(416);
    state.importPair(profile.c_str());
    assert(state.active().video.height==416 && store.resolve(state).board==99);
    store.save(state);
    auto three=store.load();
    assert(!ad35Ref.empty() && three.references[1] == ad35Ref);
    assert(three.active().video.height==416 && store.resolve(three).preset=="esp-mosaico");
    assert(three.customPair->token==secret && three.corePair && !three.corePair->rtcToken());
    assert(vault.values.size()==2);
    three.active().video.height=480;
    rejects([&]{store.save(three);});
    stage("token",secret);
    state.importPair(profile.c_str());
    store.save(state);
    auto roundTrip=store.load();
    assert(store.resolve(roundTrip).preset=="ad35-s3" && roundTrip.active().video.height==288);
    assert(roundTrip.mosaicoPair->board==99 && roundTrip.mosaico.video.height==416);
    assert(vault.values.size()==2);
    vault.values.clear();
    rejects([&]{store.load();});
    rejects([&]{store.save(state);});
    std::cout<<"PASS token import, legacy isolation, explicit debug only, missing secrets fail closed\n";
}
