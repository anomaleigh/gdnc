// Registers no scripts. Linked when the bridge is built without compiled
// code (no `compiled=<dir>` argument), so a plain `scons -C bridge` still
// builds; such a library reports every script as uncompiled.

#include "class_info.h"

void gdnc_register_compiled() {
}

// No export made this library, so it has no key.
const unsigned char gdnc_build_key[32] = {};
