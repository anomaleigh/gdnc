// gdnc module: registration with the engine.
//
// The gdnc module turns a headless Godot editor build into the GDNC compiler.
// It exposes one engine singleton, GDNCCompiler, which compiler tooling
// (compiler/tools/gdnc_cli.gd) drives.

#include "register_types.h"

#include "gdnc_compiler.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"

static GDNCCompiler *compiler = nullptr;

void initialize_gdnc_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(GDNCCompiler);
	compiler = memnew(GDNCCompiler);
	Engine::get_singleton()->add_singleton(Engine::Singleton("GDNCCompiler", compiler));
}

void uninitialize_gdnc_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	Engine::get_singleton()->remove_singleton("GDNCCompiler");
	memdelete(compiler);
	compiler = nullptr;
}
