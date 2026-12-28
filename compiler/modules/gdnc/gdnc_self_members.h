// Writes through `self.` made plain ones (gdnc_self_members.cpp).

#pragma once

#include "gdnc_emitter.h"

namespace gdnc {

// The variable of the script `p_op`, a get_named or set_named, reaches by
// name on `self`, or nullptr: another name, or one the setter or getter answers for.
const IRMember *own_member(const IRClass &p_class, const IROp &p_op);

// Rewrites the functions of every script of `p_project`.
void use_own_members(Project &p_project);

// Whether values of type `p_type` hold no object, in them or in an element:
// storing or releasing one runs no code.
bool is_inert_type(const GDScriptDataType &p_type);

} // namespace gdnc
