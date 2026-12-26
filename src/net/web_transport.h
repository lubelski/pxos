// The connection webFetch() runs over (web_fetch.h): Arduino's
// NetworkClient and NetworkClientSecure on the device
// (web_transport_esp32.cpp), with the root bundle (root_bundle.h); a model
// in the simulator (sim/web_model.cpp).
#pragma once

#include "web_fetch.h"

namespace net {

WebTransport& webTransport();

}  // namespace net
