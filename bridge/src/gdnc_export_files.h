// The files an export leaves out.
//
// Godot's export ships the files its preset picks (the export filter, the
// selected files, the include and exclude filters); a script it leaves out
// is not in the game, so the interpreter cannot load it, nor any script
// that needs it. A GDNC export compiles the project as that game sees it:
// `gdnc build --leave-out` neither compiles these files nor lets the
// scripts it compiles find them.
//
// Godot gives no list of the files it ships before it ships them, and
// the compile cannot wait for that: the library must exist before Godot's
// file loop, whose GDExtension export ships it on meeting GDNC's
// .gdextension, and whose resource customizing swaps built-in scripts for
// stand-ins naming compiled classes (gdnc_export_plugin.h). Calling the
// bound EditorExportPlatform.export_project_files() instead would run the
// export's whole file loop, and every export plugin, a second time.

#pragma once

#include <godot_cpp/classes/editor_export_preset.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

namespace gdnc {

// The project's files (as the editor's file system lists them) that an
// export of `p_preset` does not ship, as
// EditorExportPlatform::export_project_files() picks the files it ships.
godot::PackedStringArray left_out_files(const godot::Ref<godot::EditorExportPreset> &p_preset);

// Whether an export of `p_preset` ships the project's file `p_path`, as
// left_out_files() finds, without walking the project in the commonest
// export filters (for the export dialog).
bool exports_file(const godot::Ref<godot::EditorExportPreset> &p_preset, const godot::String &p_path);

} // namespace gdnc
