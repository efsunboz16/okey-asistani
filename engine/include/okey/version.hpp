#pragma once

#include <string>

namespace okey {

const char* engine_version();

// Bağlantı iskeleti için: Python ve JSI tarafından çağrılır.
std::string hello(const std::string& who);

}  // namespace okey
