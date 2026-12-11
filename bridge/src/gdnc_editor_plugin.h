// GDNCEditorPlugin: GDNC in the editor (requirements.md §3.3, §2.4).
//
// - Adds the export plugin (gdnc_export_plugin.h), so Godot's normal export
//   produces a compiled game.
// - Adds a "Run Compiled" toolbar button, an icon beside Godot's run buttons
//   and styled as they are (a play triangle with a lightning bolt), dimmed
//   with the step in its tooltip while the toolchain downloads in the
//   background: it builds the open project's GDNC
//   library for this machine with the toolchain (gdnc_toolchain.h) and
//   runs the game as the editor's Play button does, with
//   GDNC_RUN_COMPILED=1 in its environment, which runs it compiled without
//   exporting (register_types.cpp): with the editor's debugger, the Output
//   panel and the Stop button.
// - Registers the toolchain editor settings, and starts fetching the
//   toolchain in the background if it is not cached (gdnc_toolchain.h).
// - When that finds the project's addon from another GDNC release than the
//   toolchain, offers once to update it and restart the editor.
//
// Registered only at the editor initialisation level, so exports never see
// it. Written in C++ inside the bridge rather than as a GDScript addon:
// a GDScript plugin would be .gd files that an all-or-nothing export must
// compile, and its export plugin would run too late.

#pragma once

#include "gdnc_export_plugin.h"

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/editor_plugin.hpp>

class GDNCEditorPlugin : public godot::EditorPlugin {
	GDCLASS(GDNCEditorPlugin, godot::EditorPlugin)

	godot::Button *button = nullptr;
	godot::String shown_progress;
	godot::Ref<GDNCExportPlugin> export_plugin;

	void run_compiled();
	void start_compiled(bool p_built, const godot::String &p_error, const godot::String &p_target, const godot::String &p_library);
	void update_icon();
	void update_progress();
	bool addon_update_offered = false;
	void offer_addon_update();
	void update_addon();

protected:
	static void _bind_methods() {}

public:
	GDNCEditorPlugin();
	~GDNCEditorPlugin();

	void _enter_tree() override;
	void _exit_tree() override;
};
