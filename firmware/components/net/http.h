#pragma once
#include <string>

namespace net {

// The reply of a secure web address, or an empty text after any failure. Checks the certificate.
std::string http_get(const std::string& url);

}  // namespace net
