// GDNCLoader: serves compiled scripts in place of `.gd` files.
//
// A GDNC export contains no `.gd` files, but scenes, resources, autoloads and
// preload() calls still refer to scripts by their original `res://*.gd`
// paths. The bridge registers this loader at the front of the engine's loader
// list, so it is asked first for every such path and answers with the
// matching GDNCScript.
//
// This works without engine changes because ResourceLoader::_load() in
// core/io/resource_loader.cpp asks each loader in order (recognize_path(),
// then load()) and never checks that the file exists on disk first.
//
// Scripts with no compiled version get an invalid GDNCScript and an error
// naming the script, never the interpreter (see GDNCLoader::_load()); a path
// with no file either (a script the export left out) fails in GDScript's
// loader, as in an interpreted game.
//
// Built-in scripts (GDScript sub-resources of a scene or resource, known as
// "res://a.tscn::GDScript_x1") are compiled too. Their text would make the
// engine create a GDScript, so each is turned into a GDNCScript that names
// its compiled class ("script/compiled", GDNCScript::_set()): the export
// saves its files so (gdnc_export_plugin.h); a game run from source (Run
// Compiled) gets them so from a pack the compiler writes, loaded over the
// project (overlay_builtin_scripts()).

#pragma once

#include <godot_cpp/classes/resource_format_loader.hpp>

namespace gdnc {

// In a game run from source: loads the pack `gdnc build` writes
// (res://.godot/gdnc/builtin_scripts.pck), which holds every file with
// built-in scripts, saved with each replaced by a GDNCScript naming its
// compiled class, over the project's own files, so they load as in an
// export. With a pack loaded, the engine lists res:// folders as they were
// at start-up.
void overlay_builtin_scripts();
// Deletes this run's copy of the pack, at exit.
void remove_builtin_overlay();

} // namespace gdnc

class GDNCLoader : public godot::ResourceFormatLoader {
	GDCLASS(GDNCLoader, godot::ResourceFormatLoader)

protected:
	static void _bind_methods() {}

public:
	godot::PackedStringArray _get_recognized_extensions() const override;
	bool _recognize_path(const godot::String &p_path, const godot::StringName &p_type) const override;
	bool _handles_type(const godot::StringName &p_type) const override;
	godot::String _get_resource_type(const godot::String &p_path) const override;
	bool _exists(const godot::String &p_path) const override;
	godot::Variant _load(const godot::String &p_path, const godot::String &p_original_path, bool p_use_sub_threads, int32_t p_cache_mode) const override;
};
