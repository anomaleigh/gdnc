// GDNCEditorPlugin implementation. See gdnc_editor_plugin.h.

#include "gdnc_editor_plugin.h"

#include "gdnc_progress.h"
#include "gdnc_toolchain.h"

#include <godot_cpp/classes/confirmation_dialog.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/editor_file_system.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_settings.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_uid.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/script_editor.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/timer.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

static const char *const RUN_COMPILED_TOOLTIP = "Run Compiled (GDNC): compile the project and run the compiled build.";

GDNCEditorPlugin::GDNCEditorPlugin() {
	// Export plugins run sorted by name (EditorExportPlatform::
	// export_project_files()): "GDNC" comes before "GDScript", so this one
	// skips .gd files before GDScript turns them into .gdc
	// (gdnc_export_plugin.h), but after "GDExtension".
	export_plugin.instantiate();
	add_export_plugin(export_plugin);
}

GDNCEditorPlugin::~GDNCEditorPlugin() {
	remove_export_plugin(export_plugin);
}

void GDNCEditorPlugin::_enter_tree() {
	gdnc::register_toolchain_settings();
	gdnc::remove_replaced_addon_files();
	gdnc::start_prefetch();

	button = memnew(Button);
	button->set_theme_type_variation("RunBarButton");
	// As EditorRunBar's buttons: a click leaves the focus where it was, so
	// Space or Enter in a script does not press the button again.
	button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	button->set_accessibility_name("Run Compiled (GDNC)");
	button->set_tooltip_text(RUN_COMPILED_TOOLTIP);
	button->connect("pressed", callable_mp(this, &GDNCEditorPlugin::run_compiled));
	button->connect("theme_changed", callable_mp(this, &GDNCEditorPlugin::update_icon));
	add_control_to_container(CONTAINER_TOOLBAR, button);
	update_icon();
	Timer *timer = memnew(Timer);
	timer->set_wait_time(0.5);
	timer->set_autostart(true);
	timer->connect("timeout", callable_mp(this, &GDNCEditorPlugin::update_progress));
	button->add_child(timer);
	UtilityFunctions::print_verbose("GDNC: Run Compiled button added");
}

void GDNCEditorPlugin::_exit_tree() {
	// A command-line export (`godot --headless --export-release ...`) quits
	// with 0 even when an export plugin reported errors. SceneTree::quit()
	// has already set that code when the tree is torn down; quitting again
	// only replaces it (SceneTree::quit() in scene/main/scene_tree.cpp sets
	// the OS exit code at once; OS.exit_code is not exposed to extensions).
	// With or without --headless: CI under a virtual display has a window.
	if (GDNCExportPlugin::any_export_failed && gdnc::command_line_export()) {
		get_tree()->quit(1);
	}

	gdnc::stop_prefetch();

	if (button != nullptr) {
		remove_control_from_container(CONTAINER_TOOLBAR, button);
		button->queue_free();
		button = nullptr;
	}
}

// Godot's play icon (MainPlay.svg) with a lightning bolt: FG and BG become
// the editor's text and background colours (update_icon()).
static const char *const RUN_COMPILED_ICON = R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><path fill="FG" stroke="FG" stroke-linejoin="round" stroke-width="2" d="M3 12V4l7 4z"/><path fill="FG" stroke="BG" stroke-width="1" d="M13 5 9 11h2.2l-1 4.5L15.5 9h-2.3l1.8-4z"/></svg>)";

void GDNCEditorPlugin::update_icon() {
	const Color text = button->get_theme_color("font_color", "Label");
	const Color background = button->get_theme_color("base_color", "Editor");
	const String svg = String(RUN_COMPILED_ICON).replace("FG", "#" + text.to_html(false)).replace("BG", "#" + background.to_html(false));
	Ref<Image> image;
	image.instantiate();
	if (image->load_svg_from_string(svg, EditorInterface::get_singleton()->get_editor_scale()) == OK) {
		button->set_button_icon(ImageTexture::create_from_image(image));
	}
}

// Twice a second: while the toolchain downloads in the background, the
// button is dimmed and its tooltip says how far it has got (Run Compiled
// still works; it waits for the download in its progress window).
void GDNCEditorPlugin::update_progress() {
	if (!addon_update_offered && gdnc::addon_outdated()) {
		offer_addon_update();
	}
	const String progress = gdnc::progress_window_open() ? String() : gdnc::progress_text();
	if (progress == shown_progress) {
		return;
	}
	shown_progress = progress;
	button->set_modulate(Color(1, 1, 1, progress.is_empty() ? 1.0 : 0.5));
	button->set_tooltip_text(progress.is_empty() ? String(RUN_COMPILED_TOOLTIP) : String(RUN_COMPILED_TOOLTIP) + "\n\nGDNC toolchain: " + progress);
}

// Asked once per editor start: the addon is in the project (often under
// version control), so it changes only when the developer says so. The
// editor cannot load a new library into itself: it restarts. With
// GDNC_ACCEPT_ADDON_UPDATE=1 in the environment, updated without asking and
// without the restart (tools/phase5_check.py: a headless editor shows no
// dialog, and a restarted one would outlive the check).
void GDNCEditorPlugin::offer_addon_update() {
	addon_update_offered = true;
	if (OS::get_singleton()->get_environment("GDNC_ACCEPT_ADDON_UPDATE") == "1") {
		gdnc::update_addon();
		return;
	}
	ConfirmationDialog *dialog = memnew(ConfirmationDialog);
	dialog->set_title("GDNC Update");
	dialog->set_text("A new version of GDNC is ready.\n"
					 "Update the GDNC addon in this project now? The editor will restart.");
	dialog->set_ok_button_text("Update and Restart");
	dialog->set_cancel_button_text("Later");
	dialog->connect("confirmed", callable_mp(this, &GDNCEditorPlugin::update_addon));
	EditorInterface::get_singleton()->popup_dialog_centered(dialog);
}

void GDNCEditorPlugin::update_addon() {
	bool updated = false;
	if (!gdnc::run_with_progress("Updating GDNC", [&]() { updated = gdnc::update_addon(); }, nullptr)) {
		UtilityFunctions::push_warning("GDNC: the addon can't be updated while an export or Run Compiled is running. Restart the editor once it has finished to be asked again.");
		return;
	}
	if (updated) {
		EditorInterface::get_singleton()->restart_editor(true);
	}
}

// Why the editor's Play would not start the main scene at once, or empty:
// the checks of EditorNode::ensure_main_scene() (editor/editor_node.cpp),
// where Play asks for a scene instead, then runs it without
// GDNC_RUN_COMPILED, interpreted.
static String main_scene_problem() {
	const String main_scene = ProjectSettings::get_singleton()->get_setting_with_override("application/run/main_scene");
	if (main_scene.is_empty()) {
		return "the project has no main scene";
	}
	const String path = ResourceUID::ensure_path(main_scene);
	if (!FileAccess::file_exists(path)) {
		return vformat("its main scene '%s' does not exist", main_scene);
	}
	// ResourceLoader::get_resource_type(), which the API does not offer: the type the editor found.
	if (EditorInterface::get_singleton()->get_resource_filesystem()->get_file_type(path) != "PackedScene") {
		return vformat("its main scene '%s' is not a scene file", main_scene);
	}
	return String();
}

void GDNCEditorPlugin::run_compiled() {
	const String problem = main_scene_problem();
	if (!problem.is_empty()) {
		UtilityFunctions::push_error("GDNC: Run Compiled: ", problem, ". Set one in Project Settings > Application > Run > Main Scene, then press Run Compiled again.");
		return;
	}
	// The running game, if any, stopped as the editor's Play stops it
	// (EditorRunBar::play_main_scene()), but before the build: it holds the
	// library the build replaces, which Windows will not replace in use.
	EditorInterface::get_singleton()->stop_playing_scene();
	// Saved as Play saves before it runs the game, when the editor setting
	// asks (EditorNode::try_autosave()): scenes, then scripts. Here before
	// the build reads the files; play_main_scene() saving them only after
	// would run the scripts as they were last saved.
	if (bool(EditorInterface::get_singleton()->get_editor_settings()->get_setting("run/auto_save/save_before_running"))) {
		EditorInterface::get_singleton()->save_all_scenes();
		EditorInterface::get_singleton()->get_script_editor()->save_all_scripts();
	}
	String error;
	const String target = gdnc::target_for(OS::get_singleton()->get_name(), Engine::get_singleton()->get_architecture_name());
	const String library = target.is_empty() ? String() : gdnc::library_path(gdnc::editor_runtime_features(), error);
	bool built = false;
	const bool ran = gdnc::run_with_progress("Run Compiled", [&]() {
		// Until the build is done: no other editor changes the toolchain meanwhile.
		const gdnc::ToolchainLock lock;
		gdnc::set_progress("Getting the GDNC toolchain");
		const String toolchain = library.is_empty() ? String() : gdnc::find_toolchain(PackedStringArray({ target }), error);
		if (!toolchain.is_empty()) {
			UtilityFunctions::print("GDNC: compiling the project...");
			gdnc::set_progress("Compiling scripts...");
			const uint64_t start = Time::get_singleton()->get_ticks_msec();
			built = gdnc::build_library(toolchain, target, "template_debug", PackedByteArray(), String(), String(), PackedStringArray(), ProjectSettings::get_singleton()->globalize_path(library), error);
			if (built) {
				UtilityFunctions::print(vformat("GDNC: compiled the project in %.1f s", (Time::get_singleton()->get_ticks_msec() - start) / 1000.0));
			}
		}
		if (gdnc::work_cancelled()) { // At any step: the toolchain's download, its lock, the build.
			built = false;
			error = "cancelled";
		}
	}, gdnc::stop_build);
	if (!ran) {
		UtilityFunctions::push_error("GDNC: Run Compiled: GDNC is already compiling the project; try again once it has finished.");
		return;
	}
	// The work thread's lines reach the Output panel through deferred calls
	// (EditorLog), so this one is deferred too, to come after them.
	callable_mp(this, &GDNCEditorPlugin::start_compiled).call_deferred(built, error, target, library);
}

void GDNCEditorPlugin::start_compiled(bool p_built, const String &p_error, const String &p_target, const String &p_library) {
	if (!p_built) {
		if (p_error == "cancelled") {
			UtilityFunctions::print("GDNC: Run Compiled cancelled.");
		} else {
			UtilityFunctions::push_error("GDNC: Run Compiled failed: ", p_target.is_empty() ? String("no GDNC build for this machine") : p_error);
		}
		// A failed build deletes the library games run from the editor load;
		// with the addon, put the editor's own (the plain bridge) back, so
		// playing the project interpreted still finds one.
		String unused;
		const String editor = p_library.is_empty() ? String() : gdnc::library_path(gdnc::editor_features(), unused);
		if (!editor.is_empty() && editor != p_library) {
			DirAccess::copy_absolute(ProjectSettings::get_singleton()->globalize_path(editor), ProjectSettings::get_singleton()->globalize_path(p_library));
		}
		return;
	}
	// Started as the editor's own Play button starts it (EditorRun::run()),
	// so the game connects to the editor's debugger, prints to the Output
	// panel and stops with the Stop button. Compiled is asked for through
	// the environment the game inherits (EditorRun starts it before
	// play_main_scene() returns), not a `--gdnc` argument the game would see
	// among its own (OS.get_cmdline_user_args()).
	OS::get_singleton()->set_environment("GDNC_RUN_COMPILED", "1");
	EditorInterface::get_singleton()->play_main_scene();
	OS::get_singleton()->unset_environment("GDNC_RUN_COMPILED");
	if (EditorInterface::get_singleton()->is_playing_scene()) {
		UtilityFunctions::print("GDNC: running the project compiled.");
	} else {
		const String problem = main_scene_problem();
		UtilityFunctions::push_error("GDNC: Run Compiled: the editor did not start the project", problem.is_empty() ? String() : ": " + problem, ".");
	}
}
