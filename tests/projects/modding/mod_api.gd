# The game's mod surface (docs/modding.md): what mods may touch, and the
# loading of every mod in the mods folder.
extends Node

## Emitted for each mod loaded, with its file name.
signal mod_loaded(file: String)

## The running game, for mods to call.
var game: Game


func load_mods() -> void:
	var args := OS.get_cmdline_user_args()
	var index := args.find("--mods")
	var folder := args[index + 1] if index >= 0 and index + 1 < args.size() else "user://mods"
	for file in DirAccess.get_files_at(folder):
		if file.get_extension() != "gd":
			continue
		var script: Variant = load(folder.path_join(file))
		var mod: Variant = script.new()
		mod.init(self)
		mod_loaded.emit(file)
