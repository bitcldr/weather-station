#pragma once

namespace net {

// Answers every name with the address of the device, so that a phone opens the setup page alone.
void dns_start();
void dns_stop();

}  // namespace net
