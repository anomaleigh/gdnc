// GDNC runtime bridge: GDExtension entry points.
//
// The bridge lets a stock Godot export run compiled GDScript. It activates in
// exports that carry the "gdnc" feature tag, which GDNC adds to the export
// preset, and in a game run given `--gdnc` after `--` (e.g.
// `godot --path <project> -- --gdnc`), which runs the project compiled
// without exporting it (tools/run_compiled.py and several checks do this;
// the editor's Run Compiled button asks for the same with
// GDNC_RUN_COMPILED=1 in the game's environment). Everywhere else, including the editor and
// ordinary runs launched from it, the bridge registers nothing, so
// development stays fully interpreted (requirements.md §2); the editor only
// gets the export plugin and the "Run Compiled" button (gdnc_editor_plugin.h).

#include "register_types.h"

#include "class_info.h"
#include "gdnc_coroutine.h"
#include "gdnc_debugger.h"
#include "gdnc_editor_plugin.h"
#include "gdnc_language.h"
#include "gdnc_loader.h"
#include "gdnc_runtime.h"
#include "gdnc_runtime_internal.h"
#include "gdnc_script.h"

#include <gdextension_interface.h>
#include <godot_cpp/classes/editor_plugin_registration.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/gd_extension.hpp>
#include <godot_cpp/classes/gd_extension_manager.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

// Whether this run is a GDNC-compiled export. Decided once at initialisation.
static bool gdnc_active = false;

static GDNCLanguage *language = nullptr;

static Ref<GDNCLoader> loader;

// GDNC is built for single-precision engines, as Godot's official builds
// are; in a double-precision build (precision=double) vectors and Variants
// have other sizes, so GDNC registers nothing there. Decided at the first
// level, before anything else runs.
static bool precision_matches = false;

// GDExtensionManager.extension_loaded: the extension's classes are registered,
// but the engine does not list it yet, and the game's own handlers run next.
static void extension_loaded(const Ref<GDExtension> &p_extension) {
	gdnc::forget_extension_accessors();
}

void initialize_gdnc_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		precision_matches = OS::get_singleton()->has_feature("single");
		if (!precision_matches) {
			ERR_PRINT("GDNC: this Godot build uses double precision (precision=double); GDNC supports single-precision builds only, so it is disabled.");
		}
	}
	if (!precision_matches) {
		return;
	}
#ifdef DEBUG_ENABLED
	// Only in the debug library, which is the one the editor loads (an
	// editor has the "debug" feature, never "release"): release games, which
	// never reach this level, then ship none of the editor's code, which
	// the linker drops unreferenced.
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		// The export plugin and the "Run Compiled" button; the runtime stays
		// inactive in the editor. Internal (unexposed): the editor's
		// documentation generator creates a throwaway instance of every
		// exposed class, and the plugin registers its export plugin when
		// created, which crashed the editor the first time it loaded GDNC.
		// The editor still creates the plugin
		// (ClassDB::_instantiate_allow_unexposed, EditorNode).
		GDREGISTER_INTERNAL_CLASS(GDNCExportPlugin);
		GDREGISTER_INTERNAL_CLASS(GDNCEditorPlugin);
		EditorPlugins::add_by_type<GDNCEditorPlugin>();
		return;
	}
#endif
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	// Custom export features are stored in the exported project settings, so
	// they are already readable when extensions initialise.
	// `--gdnc` (or GDNC_RUN_COMPILED=1 in the environment, which Run
	// Compiled uses so the game's own arguments are the ones it was given)
	// counts only in a game run from source: never in the editor itself, and
	// never in an export (which has the feature tag, or is not a GDNC export
	// at all).
	OS *os = OS::get_singleton();
	const bool asked = os->get_cmdline_user_args().has("--gdnc") || os->get_environment("GDNC_RUN_COMPILED") == "1";
	const bool run_compiled = asked && !Engine::get_singleton()->is_editor_hint() && !os->has_feature("template");
	gdnc_active = os->has_feature("gdnc") || run_compiled;
	if (!gdnc_active) {
		if (Engine::get_singleton()->is_editor_hint()) {
			// For the stand-ins of built-in scripts a GDNC export saves
			// (GDNCScript::make_stand_in()); internal, so the editor offers
			// no GDNCScript resource of its own.
			GDREGISTER_INTERNAL_CLASS(GDNCScript);
		}
		UtilityFunctions::print_verbose("GDNC: bridge inactive");
		return;
	}

	// Generated code reads simple Variants in place (gdnc_runtime.h).
	if (!gdnc::check_variant_layout()) {
		ERR_PRINT("GDNC: this engine's Variant layout is not the one GDNC was built for; compiled scripts are disabled.");
		gdnc_active = false;
		return;
	}

	UtilityFunctions::print_verbose("GDNC: bridge active");
	UtilityFunctions::print_verbose(gdnc::refcount_offset >= 0 ? vformat("GDNC: native reference counting (RefCounted::refcount at %d)", gdnc::refcount_offset) : String("GDNC: native reference counting off (refcount not found)"));
	UtilityFunctions::print_verbose(gdnc::object_id_offset >= 0 ? vformat("GDNC: native object IDs (Object::_instance_id at %d)", gdnc::object_id_offset) : String("GDNC: native object IDs off (ID not found)"));
	UtilityFunctions::print_verbose(gdnc::container_refcount_native ? "GDNC: native reference counting of Arrays and Dictionaries" : "GDNC: native reference counting of Arrays and Dictionaries off (layout not as expected)");
	UtilityFunctions::print_verbose(gdnc::name_refcount_native ? "GDNC: native reference counting of StringNames and NodePaths" : "GDNC: native reference counting of StringNames and NodePaths off (layout not as expected)");
	UtilityFunctions::print_verbose(gdnc::packed_refcount_offset >= 0 ? vformat("GDNC: native reference counting of packed arrays (count at %d)", gdnc::packed_refcount_offset) : String("GDNC: native reference counting of packed arrays off (count not found)"));
	UtilityFunctions::print_verbose(gdnc::string_refcount_offset != 0 ? vformat("GDNC: native reference counting of Strings (count at %d)", gdnc::string_refcount_offset) : String("GDNC: native reference counting of Strings off (count not found)"));
	UtilityFunctions::print_verbose(gdnc::array_data_offset >= 0 ? "GDNC: Arrays read natively" : "GDNC: Arrays read through the engine (layout not as expected)");
	UtilityFunctions::print_verbose(gdnc::internal_inline_native ? "GDNC: native values inside Variants (String, Array, Dictionary...)" : "GDNC: native values inside Variants off (layout not as expected)");
	UtilityFunctions::print_verbose(gdnc::internal_heap_native ? "GDNC: native transforms inside Variants (Transform2D, AABB, Basis, Transform3D, Projection)" : "GDNC: native transforms inside Variants off (layout not as expected)");
	UtilityFunctions::print_verbose(gdnc::packed_array_offset >= 0 && gdnc::packed_data_offset >= 0 ? vformat("GDNC: packed arrays read natively (Vector at %d, elements at %d)", gdnc::packed_array_offset, gdnc::packed_data_offset) : String("GDNC: packed arrays read through the engine (layout not as expected)"));
	UtilityFunctions::print_verbose(gdnc::string_size_native ? "GDNC: native String lengths and comparisons" : "GDNC: String lengths and comparisons through the engine (layout not as expected)");
	UtilityFunctions::print_verbose(gdnc::name_string_offset >= 0 ? vformat("GDNC: StringName text read natively (at %d)", gdnc::name_string_offset) : String("GDNC: StringName text read through the engine (layout not as expected)"));
	// String methods by their hashes (godot-cpp's own, from the API it was
	// generated with): an engine that changed a signature answers none, and
	// loops over a String take the engine's iter_get(), char() godot-cpp's
	// String::chr().
	gdnc::string_substr = godot::internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_STRING, "substr", 787537301);
	gdnc::string_chr = godot::internal::get_builtin_method(GDEXTENSION_VARIANT_TYPE_STRING, "chr", 897497541);
	String missing_string_methods;
	for (const auto &[method, name] : { std::pair{ gdnc::string_substr, "substr()" }, std::pair{ gdnc::string_chr, "chr()" } }) {
		if (method == nullptr) {
			missing_string_methods += String(missing_string_methods.is_empty() ? "" : ", ") + "String." + name;
		}
	}
	UtilityFunctions::print_verbose(missing_string_methods.is_empty() ? String("GDNC: String methods by pointer (substr(), chr())") : "GDNC: String methods through the engine (not found by their hashes: " + missing_string_methods + ")");
	UtilityFunctions::print_verbose(gdnc::empty_string_is_zero && gdnc::empty_packed_is_zero ? "GDNC: native empty Strings and packed arrays" : "GDNC: native empty Strings and packed arrays off (not zero bytes)");
	UtilityFunctions::print_verbose(gdnc::empty_result_native ? "GDNC: native results of Array, Dictionary and NodePath type" : "GDNC: native results of Array, Dictionary and NodePath type off (not written over null ones)");
	UtilityFunctions::print_verbose(gdnc::array_read_only_offset >= 0 ? vformat("GDNC: native Array writes (read-only at %d, typed at %d)", gdnc::array_read_only_offset, gdnc::array_typed_offset) : String("GDNC: native Array writes off (layout not as expected)"));
	UtilityFunctions::print_verbose(gdnc::dictionary_layout.native ? vformat("GDNC: native Dictionary reads (map at %d, typed key at %d, name hash at %d)", gdnc::dictionary_layout.map, gdnc::dictionary_layout.typed_key, gdnc::dictionary_layout.name_hash) : String("GDNC: native Dictionary reads off (layout not as expected)"));
	UtilityFunctions::print_verbose(gdnc::dictionary_layout.typed_value >= 0 ? vformat("GDNC: native Dictionary overwrites (read-only at %d, typed value at %d)", gdnc::dictionary_layout.read_only, gdnc::dictionary_layout.typed_value) : String("GDNC: native Dictionary overwrites off (layout not as expected)"));
	// The export prints the same fingerprint (gdnc_export_build.cpp), so
	// a check can tell which build this is without the key being revealed.
	UtilityFunctions::print_verbose("GDNC: build key ", gdnc::key_fingerprint(gdnc::build_key()));

#ifdef DEBUG_ENABLED
	// Compiled code checks this at every line (GDNC_LINE, gdnc_debugger.h).
	gdnc::debugger_active = EngineDebugger::get_singleton()->is_active();
#else
	// As GDScriptLanguage's constructor decides whether a release build
	// tracks call stacks (feature overrides applied, as for any setting).
	gdnc::reports_call_stack = ProjectSettings::get_singleton()->get_setting_with_override("debug/settings/gdscript/always_track_call_stacks");
#endif
	gdnc::max_call_stack = ProjectSettings::get_singleton()->get_setting_with_override("debug/settings/gdscript/max_call_stack");

	GDREGISTER_CLASS(GDNCLanguage);
	GDREGISTER_CLASS(GDNCScript);
	GDREGISTER_CLASS(GDNCLoader);
	GDREGISTER_CLASS(GDNCFunctionState);

	GDNCScript::make_no_script();
	gdnc_register_compiled();
	gdnc::link_classes();
	if (run_compiled) {
		gdnc::overlay_builtin_scripts();
	}

	language = memnew(GDNCLanguage);
	Engine::get_singleton()->register_script_language(language);

	// At the front, so this loader is asked before the built-in GDScript
	// loader for every `.gd` path (see gdnc_loader.h).
	loader.instantiate();
	ResourceLoader::get_singleton()->add_resource_format_loader(loader, true);

	if (run_compiled) { // Only an editor build emits it.
		GDExtensionManager::get_singleton()->connect("extension_loaded", callable_mp_static(&extension_loaded));
	}
}

// Frees what godot-cpp attached to the extensions' own objects, which Godot
// destroys after closing this library: freeing it then would call code that
// is gone. An export hands them to GDNC's plugin (_customize_resource()), as
// it does every resource it has not cached.
static void release_extension_objects() {
	GDExtensionManager *manager = GDExtensionManager::get_singleton();
	for (const String &path : manager->get_loaded_extensions()) {
		GDExtensionObjectPtr object = nullptr;
		{
			const Ref<GDExtension> extension = manager->get_extension(path);
			if (extension.is_valid()) {
				object = extension->_owner;
			}
		}
		if (object != nullptr) {
			godot::gdextension_interface::object_free_instance_binding(object, godot::gdextension_interface::token);
		}
	}
}

void uninitialize_gdnc_module(ModuleInitializationLevel p_level) {
	if (!precision_matches) {
		return;
	}
#ifdef DEBUG_ENABLED // As in initialize_gdnc_module().
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorPlugins::remove_by_type<GDNCEditorPlugin>();
		return;
	}
#endif
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	release_extension_objects();
	if (!gdnc_active) {
		return;
	}

	const Callable on_extension_loaded = callable_mp_static(&extension_loaded);
	if (GDExtensionManager::get_singleton()->is_connected("extension_loaded", on_extension_loaded)) {
		GDExtensionManager::get_singleton()->disconnect("extension_loaded", on_extension_loaded);
	}

	// First, so the resources compiled code holds as constants (scripts
	// among them) are released while their language and loader still exist.
	gdnc::clear_constants();
	gdnc::remove_builtin_overlay();
	gdnc::release_scripts();
	gdnc::release_debug_names();

	// Reverse order of initialisation.
	ResourceLoader::get_singleton()->remove_resource_format_loader(loader);
	loader.unref();

	Engine::get_singleton()->unregister_script_language(language);
	memdelete(language);
	language = nullptr;

	gdnc::clear_registry();
	GDNCScript::free_no_script();
}

extern "C" {

GDExtensionBool GDE_EXPORT gdnc_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);
	init_obj.register_initializer(initialize_gdnc_module);
	init_obj.register_terminator(uninitialize_gdnc_module);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init_obj.init();
}

} // extern "C"
