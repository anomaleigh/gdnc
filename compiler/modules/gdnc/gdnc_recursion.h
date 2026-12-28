// Which functions may call themselves (gdnc_recursion.cpp).

#pragma once

#include "gdnc_emitter.h"

namespace gdnc {

// Sets IRFunction::may_call_itself, once every class is in the project.
void find_recursive_functions(Project &r_project);

} // namespace gdnc
