#include "bus_diagnostics.h"

namespace nexus {
namespace ctrl {

BusFault FaultFor(BusState state, bool readFailed, bool writeFailed) noexcept {
  BusFault f;
  switch (state) {
    case BusState::Down:
    case BusState::Connecting:
      f.quality = Quality::Bad;
      f.reason = Reason::NotConnected;
      return f;
    case BusState::Reconnecting:
      f.quality = Quality::Bad;
      f.reason = Reason::CommError;
      return f;
    case BusState::Up:
      if (readFailed || writeFailed) {
        f.quality = Quality::Bad;
        f.reason = Reason::CommError;
      }
      return f;
  }
  f.quality = Quality::Bad;
  f.reason = Reason::CommError;
  return f;
}

void MarkFault(IoEntry* entries, std::size_t count, Reason reason) noexcept {
  if (entries == nullptr) return;
  for (std::size_t i = 0; i < count; ++i) {
    entries[i].quality = Quality::Bad;
    entries[i].reason = reason;
  }
}

}  // namespace ctrl
}  // namespace nexus
