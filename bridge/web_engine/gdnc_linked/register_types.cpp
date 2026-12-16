// Godot module gdnc_linked: starts GDNC in a web engine it is linked into.
//
// A release web export links the game's compiled scripts and GDNC's bridge
// into the engine itself (tools/build_web_engine.py), so there is no library
// for Godot to open. This registers the bridge's entry point instead, through
// the engine's own call for extensions without a file; from there on it is
// an extension like any other. The addon's .gdextension is skipped in these
// games by its exclude_tags (tools/package_addon.py).

#include "register_types.h"

#include "core/extension/gdextension_manager.h"

extern "C" GDExtensionBool gdnc_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization);

void initialize_gdnc_linked_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SERVERS) {
		return;
	}
	GDExtensionInitializationFunction init = &gdnc_library_init;
	const GDExtensionManager::LoadStatus status = GDExtensionManager::get_singleton()->load_extension_from_function("libgodot://gdnc", GDExtensionPtr<const GDExtensionInitializationFunction>(&init));
	ERR_FAIL_COND_MSG(status != GDExtensionManager::LOAD_STATUS_OK, "GDNC: the linked-in scripts did not start.");
}

void uninitialize_gdnc_linked_module(ModuleInitializationLevel p_level) {}
