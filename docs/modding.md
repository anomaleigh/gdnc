# Making a GDNC game moddable

A GDNC game ships compiled: none of the game's GDScript code is in the export. Mods
can still be GDScript (requirements.md §7.1). This guide shows how.

## How mods run

- **Mods run on the stock interpreter.** Godot's GDScript interpreter is
  still in every exported game. GDNC compiles only the project's own
  scripts, and its loader claims every script path under `res://`. A `.gd`
  file loaded from elsewhere, such as `user://mods/`, is loaded and run by
  GDScript as usual, as is a script the game makes from source at run time
  (`GDScript.new()` with `source_code`).
- **Load mod scripts from outside `res://`.** A resource pack mounted with
  `ProjectSettings.load_resource_pack()` puts its files under `res://`, so
  a script in it has no compiled class and fails to load
  (`GDNC: no compiled script for res://...`), and a pack's copy of a game
  script does not replace the compiled one. Packs can still carry a mod's
  scenes and resources; its scripts load from a folder such as
  `user://mods/`.
- **Mods reach the game by name.** To a mod, compiled scripts look like
  ordinary scripts: it can call their methods, read and set their
  properties, connect to their signals, await their coroutines and add its
  own nodes. One thing tells them apart: `load("res://item.gd") is GDScript`
  is false in a mod (`is Script` is true).
- **Mods load game classes with `load()`.** A mod cannot write a game
  class's `class_name` (`Item.describe_all()` fails to parse: GDScript
  looks for `item.gd`'s source, which the export does not have). Loading
  the script gives the same class, with its static functions, static
  variables and type checks:

  ```gdscript
  var item_class = load("res://item.gd")
  item_class.describe_all(items)
  item_class.made += 1
  is_instance_of(thing, item_class)
  ```
- **Mods cannot extend compiled classes.** `extends "res://player.gd"` in a
  mod cannot work: GDScript can only extend engine classes and other
  GDScript classes (a permanent non-goal, §7.1). Give mods hooks and
  registries instead (below).

## Keep the names mods use

Release exports strip names nothing in the game looks up
([exporting.md](exporting.md#names-in-release-builds)), so a method only
your own code calls has no name a mod could use. Either:

- turn on **Keep Public Names** (`gdnc/keep_public_names`) in the export preset: every name
  without a leading underscore is kept, and `_private` names can still be
  stripped; or
- use the names your API offers as constants somewhere in the game (a name
  equal to a string constant is kept), or reach them by name yourself.

`gdnc report --names --keep-public-names` shows what a build keeps. Without
the option, a mod calling a stripped method gets the usual script error
("Nonexistent function 'add_gold'") and the game carries on.

## A mod API

Expose one deliberate surface instead of the whole game. It stays stable
across updates and keeps what mods can touch under your control. A
`ModAPI` autoload with hook signals and registries works well:

```gdscript
# mod_api.gd, an autoload named ModAPI.
extends Node

## Emitted for each enemy the game spawns.
signal enemy_spawned(enemy: Node)

## The running game, for mods to call.
var game: Game

## Item scenes mods add, by id.
var items := {}


func register_item(id: String, scene: PackedScene) -> void:
	items[id] = scene


func load_mods() -> void:
	for file in DirAccess.get_files_at("user://mods"):
		if file.get_extension() == "gd":
			var mod: Variant = load("user://mods".path_join(file)).new()
			mod.init(self)
```

A mod:

```gdscript
# user://mods/gold_mod.gd
extends RefCounted


func init(api: Node) -> void:
	api.game.add_gold(5)
	api.enemy_spawned.connect(func(enemy): print("spawned ", enemy.name))
```

`tests/projects/modding` is a smaller runnable version of it (a mod that
calls `add_gold()`, loaded from a `--mods <dir>` folder);
`tools/phase6_check.py` (`modding`) runs its mod against a stripped release
build with and without the option.

## Security

Loading a mod runs its code with the game's full rights: files, network,
everything GDScript can do. GDNC does not sandbox mods. Tell players to
install mods only from sources they trust, and do not load mods from
places a game downloads automatically.
