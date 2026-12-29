#pragma once

// Cross-module flag: the web server asks for a theme reload, the main loop
// performs it once the request has been answered (so a reload never runs in the
// middle of the HTTP handler or a sprite update).
//
// A function-local static inside an inline function is a single instance across
// translation units, unlike a `static` variable in a header.

inline bool &cwReloadRequested()
{
  static bool requested = false;
  return requested;
}
