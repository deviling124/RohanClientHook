#pragma once
// Reads and hashes the values behind the Unique ID (shared/DeviceIdProtocol.h). Works without admin rights.
#include "../../shared/DeviceIdProtocol.h"

namespace ClientGuard {

// Read once per process, then cached. A value that cannot be read, or is a factory placeholder, stays empty.
const DeviceIdWire::Device& LocalDevice();

} // namespace ClientGuard
