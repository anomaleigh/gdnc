// Registers no scripts. Linked when the bridge is built without compiled
// code (no `compiled=<dir>` argument), so a plain `scons -C bridge` still
// builds; such a library reports every script as uncompiled.

#include "class_info.h"

void gdnc_register_compiled() {
}

// No export made this library, so it has no key; the fingerprint is that of zeros.
const unsigned char gdnc_build_key[32] = {};
const char gdnc_build_fingerprint[9] = "60e05bd1";
