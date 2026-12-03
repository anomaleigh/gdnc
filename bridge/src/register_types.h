// GDNC runtime bridge: GDExtension entry points.
// See register_types.cpp for how and when the bridge activates.

#pragma once

#include <godot_cpp/core/class_db.hpp>

void initialize_gdnc_module(godot::ModuleInitializationLevel p_level);
void uninitialize_gdnc_module(godot::ModuleInitializationLevel p_level);
