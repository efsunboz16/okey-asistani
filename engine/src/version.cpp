#include "okey/version.hpp"

namespace okey {

const char* engine_version() { return "0.0.1"; }

std::string hello(const std::string& who) {
  return "Merhaba " + who + ", ben Okey motoru v" + engine_version();
}

}  // namespace okey
