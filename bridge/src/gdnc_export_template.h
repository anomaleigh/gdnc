// Whether an export's template was built from the editor's Godot commit.
//
// Compiled code relies on the engine's layouts (docs/architecture.md), and
// is made for the editor's Godot: on an engine built from other sources a
// game could crash. An engine names the commit it was built from, so its
// template holds that text.

#pragma once

#include <godot_cpp/classes/editor_export_platform.hpp>
#include <godot_cpp/classes/editor_export_preset.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gdnc {

// The file Godot takes the engine from for an export of `p_preset`, as
// `p_platform` picks it: the preset's own template, else the installed one.
// Empty if Godot's is not installed. Android's holds every architecture.
godot::String export_template(const godot::Ref<godot::EditorExportPlatform> &p_platform, const godot::Ref<godot::EditorExportPreset> &p_preset, const godot::PackedStringArray &p_features, const godot::String &p_arch, bool p_debug);

// Godot's installed standard web template (without GDExtension support) for a
// release export with `p_features`, or empty if it is not installed. A
// release web game is linked into the engine in it (tools/build_web_engine.py).
godot::String standard_web_template(const godot::Ref<godot::EditorExportPlatform> &p_platform, const godot::PackedStringArray &p_features);

// Why an export to the template `p_path` is refused, or empty if it is not.
// One that does not exist is Godot's to report.
godot::String template_error(const godot::String &p_path);

} // namespace gdnc
