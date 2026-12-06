// GDNCEditorPlugin implementation. See gdnc_editor_plugin.h.

#include "gdnc_editor_plugin.h"

#include "gdnc_toolchain.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

GDNCEditorPlugin::GDNCEditorPlugin() {
	// Here rather than in _enter_tree(): extension editor plugins are created
	// before GDScript registers its export plugin (EditorNode::EditorNode()
	// in editor/editor_node.cpp), so this one runs first and can skip .gd
	// files before GDScript turns them into .gdc (gdnc_export_plugin.h).
	export_plugin.instantiate();
	add_export_plugin(export_plugin);
}

GDNCEditorPlugin::~GDNCEditorPlugin() {
	remove_export_plugin(export_plugin);
}

void GDNCEditorPlugin::_enter_tree() {
	gdnc::register_toolchain_settings();
	gdnc::start_prefetch();

	button = memnew(Button);
	button->set_text("Run Compiled");
	button->set_tooltip_text("Compile the project with GDNC and run the compiled build.");
	button->connect("pressed", callable_mp(this, &GDNCEditorPlugin::run_compiled));
	add_control_to_container(CONTAINER_TOOLBAR, button);
	UtilityFunctions::print_verbose("GDNC: Run Compiled button added");
}

void GDNCEditorPlugin::_exit_tree() {
	// A command-line export (`godot --headless --export-release ...`) quits
	// with 0 even when an export plugin reported errors. SceneTree::quit()
	// has already set that code when the tree is torn down; quitting again
	// only replaces it (SceneTree::quit() in scene/main/scene_tree.cpp sets
	// the OS exit code at once; OS.exit_code is not exposed to extensions).
	if (GDNCExportPlugin::any_export_failed && DisplayServer::get_singleton()->get_name() == "headless") {
		get_tree()->quit(1);
	}

	gdnc::stop_prefetch();

	if (button != nullptr) {
		remove_control_from_container(CONTAINER_TOOLBAR, button);
		button->queue_free();
		button = nullptr;
	}
}

void GDNCEditorPlugin::run_compiled() {
	String error;
	const String target = gdnc::target_for(OS::get_singleton()->get_name(), Engine::get_singleton()->get_architecture_name());
	const String library = target.is_empty() ? String() : gdnc::library_path(target, "template_debug", error, "editor_runtime");
	const String toolchain = library.is_empty() ? String() : gdnc::find_toolchain(target, error);
	UtilityFunctions::print("GDNC: compiling the project");
	// shortcut: the editor waits for the build (seconds; minutes on the first
	// download); a background thread with progress would avoid that.
	if (toolchain.is_empty() || !gdnc::build_library(toolchain, target, "template_debug", PackedByteArray(), String(), PackedStringArray(), ProjectSettings::get_singleton()->globalize_path(library), error)) {
		UtilityFunctions::push_error("GDNC: Run Compiled failed: ", target.is_empty() ? String("no GDNC build for this machine") : error);
		// A failed build deletes the library games run from the editor load;
		// with the addon, put the editor's own (the plain bridge) back, so
		// playing the project interpreted still finds one.
		String unused;
		const String editor = library.is_empty() ? String() : gdnc::library_path(target, "template_debug", unused, "editor_hint");
		if (!editor.is_empty() && editor != library) {
			DirAccess::copy_absolute(ProjectSettings::get_singleton()->globalize_path(editor), ProjectSettings::get_singleton()->globalize_path(library));
		}
		return;
	}
	// Asked for through the environment the game inherits, not a `--gdnc`
	// argument the game would see among its own (OS.get_cmdline_user_args()).
	const PackedStringArray args({ "--path", ProjectSettings::get_singleton()->globalize_path("res://") });
	OS::get_singleton()->set_environment("GDNC_RUN_COMPILED", "1");
	const int64_t pid = OS::get_singleton()->create_process(OS::get_singleton()->get_executable_path(), args);
	OS::get_singleton()->unset_environment("GDNC_RUN_COMPILED");
	if (pid < 0) {
		UtilityFunctions::push_error("GDNC: could not start the game");
		return;
	}
	UtilityFunctions::print("GDNC: running the project compiled; its output goes to the editor's terminal.");
}
