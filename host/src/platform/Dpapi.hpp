// Secrets kept on disk only encrypted for the signed-in Windows user (DPAPI). Another user, or
// another PC, cannot read them back. Other platforms have no store: protect() fails, so nothing
// is ever written in plain text.
#pragma once

#include <cstdint>
#include <vector>

namespace pv::platform {

bool protect_for_user(const std::vector<uint8_t>& plain, std::vector<uint8_t>* sealed);
bool unprotect_for_user(const std::vector<uint8_t>& sealed, std::vector<uint8_t>* plain);
// Overwrites the bytes before they are freed.
void wipe(std::vector<uint8_t>& bytes);

} // namespace pv::platform
