#include "Dpapi.hpp"

#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dpapi.h>
#pragma comment(lib, "crypt32.lib")
#endif

namespace pv::platform {

namespace {
// Mixed into the encryption, so the blob is only good for this purpose.
const char kEntropy[] = "PokeVault account token v1";
} // namespace

void wipe(std::vector<uint8_t>& bytes) {
    volatile uint8_t* p = bytes.data();
    for (size_t i = 0; i < bytes.size(); i++) p[i] = 0;
    bytes.clear();
}

#ifdef _WIN32

bool protect_for_user(const std::vector<uint8_t>& plain, std::vector<uint8_t>* sealed) {
    DATA_BLOB in{(DWORD)plain.size(), const_cast<BYTE*>(plain.data())};
    DATA_BLOB entropy{(DWORD)(sizeof kEntropy - 1), (BYTE*)kEntropy};
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"Poke Vault", &entropy, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    sealed->assign(out.pbData, out.pbData + out.cbData);
    LocalFree(out.pbData);
    return true;
}

bool unprotect_for_user(const std::vector<uint8_t>& sealed, std::vector<uint8_t>* plain) {
    DATA_BLOB in{(DWORD)sealed.size(), const_cast<BYTE*>(sealed.data())};
    DATA_BLOB entropy{(DWORD)(sizeof kEntropy - 1), (BYTE*)kEntropy};
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, NULL, &entropy, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    plain->assign(out.pbData, out.pbData + out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return true;
}

#else

bool protect_for_user(const std::vector<uint8_t>&, std::vector<uint8_t>*) { return false; }
bool unprotect_for_user(const std::vector<uint8_t>&, std::vector<uint8_t>*) { return false; }

#endif

} // namespace pv::platform
