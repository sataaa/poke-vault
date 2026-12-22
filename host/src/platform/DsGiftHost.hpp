// The local Mystery Gift service's sockets and keys (app/DsGiftServer has the protocols). It listens on this
// PC's own address (127.0.0.1) only, while one DS game waits for its gift, and calls nobody.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "../app/DsGiftServer.hpp"

namespace pv::platform {

// The service's own certificate and key, made on this PC and signed once by the player's dump. The dump's
// private key is used for that and never kept.
struct DsGiftKeys {
    std::vector<uint8_t> key;                // a CNG RSA private key of the service's own
    std::vector<std::vector<uint8_t>> chain; // its certificate, then the one that signed it (DER)
    bool ok() const { return !key.empty() && chain.size() == 2; }
};
enum class DsKeysProblem { None, NoCertificate, WrongCertificate, NoKey, KeyLocked, KeyDoesNotFit, Failed };
// The certificate a DS trusts by.
constexpr const char* kDsCertificateName = "Wii NWC Prod 1";
// From the two files the player picked (either may hold both, as PEM).
DsKeysProblem make_ds_keys(const std::vector<uint8_t>& certificate, const std::vector<uint8_t>& private_key, DsGiftKeys* out, std::string* err);
DsGiftKeys load_ds_keys(const std::filesystem::path& file); // !ok() when there are none
bool store_ds_keys(const std::filesystem::path& file, const DsGiftKeys& keys, std::string* err);

class DsGiftHost {
public:
    DsGiftHost(DsGiftKeys keys, pv::app::wfc::Offer offer);
    ~DsGiftHost(); // stops and joins
    DsGiftHost(const DsGiftHost&) = delete;
    DsGiftHost& operator=(const DsGiftHost&) = delete;

    // Opens its ports and starts; false with the reason (a port another program has).
    bool start(std::string* err);
    void stop();

    enum class Stage { Waiting, Connected, SignedIn, Given };
    Stage stage() const { return m_stage.load(); }
    uint64_t bytes() const { return m_bytes.load(); } // that crossed, for the box's light
    bool running() const { return m_running.load(); }

private:
    struct Impl;
    void run();
    void reach(Stage s);

    const DsGiftKeys m_keys;
    const pv::app::wfc::Offer m_offer;
    std::atomic<Stage> m_stage{Stage::Waiting};
    std::atomic<uint64_t> m_bytes{0};
    std::atomic<bool> m_stop{false}, m_running{false};
    std::unique_ptr<Impl> m_impl;
    std::thread m_thread; // the last member: it uses the others
};

} // namespace pv::platform
