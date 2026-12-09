#pragma once
// Shared policy used by the production UI and host tests. Network and ownership
// gate remote capabilities only; they never lock local installed applications.
namespace terminal {
enum class Access { Offline, Checking, Unregistered, Registered, Unavailable };
constexpr bool market(Access a, bool connected) {
  return connected && a == Access::Registered;
}
constexpr bool local_apps(Access) { return true; }
}
