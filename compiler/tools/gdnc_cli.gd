# Command-line front end for the GDNC compiler binary.
#
# Usage:
#   gdnc --headless --path <project> --script <repo>/compiler/tools/gdnc_cli.gd -- <command> [args]
#
# Commands:
#   version              Print the compiler version.
#   dump <res path>...   Print the recorded code-generation IR of each script.
#                        Failing scripts are reported and the others still dumped.
#   dump-all <out_dir>   Write the IR of every script in the project to
#                        <out_dir>/<path>.ir, and failures to <out_dir>/failures.txt.
#   emit [--line-map] [--strict] [--strip-names] <out_dir> <res path>...
#                        Compile the scripts to C++ in <out_dir> (an absolute
#                        path). Writes nothing if any script fails.
#   emit-all [--line-map] [--strict] [--strip-names] <out_dir>
#                        Compile every script of the project (as dump-all
#                        finds them) to C++ in <out_dir>. Reports every
#                        script that fails, and then writes nothing.
#                        Both replace the files of an earlier emit, and leave
#                        any other file in <out_dir> as it is.
#
#   report [--strict]    Print the fallback report (requirements.md §6.6):
#                        every place compiled code works on untyped values,
#                        with a suggestion, and a count per script. With
#                        --strict, exits with code 1 if there is any; with or
#                        without, if a script does not compile.
#   report --names [--keep-public-names] [--strip-names-aggressively]
#                        Print the names a release build keeps, each with its
#                        reason, and those it strips (compiler/modules/gdnc/
#                        gdnc_names.h).
#
#   build [--toolchain <dir>] --target <target> --config <config> [--key <hex>]
#         [--symbols <dir>] [--keep-public-names] [--strip-names-aggressively]
#         [--protect-strings] [--leave-out <file>] [--stop-file <file>] [--parent-pid <pid>]
#         [--emscripten <dir>] [--web-template <zip>] <out>
#                        Compile every script and build the game's GDExtension
#                        library <out> (an absolute path) with the toolchain
#                        bundle's zig (Xcode's clang for iOS and visionOS,
#                        an installed Emscripten for the web)
#                        and prebuilt runtime (tools/package_toolchain.py).
#                        <target> is <platform>-<architecture> for macOS
#                        (arm64, x86_64, or universal for both in one file),
#                        Linux and Windows (x86_64, x86_32, arm64; Linux also
#                        arm32), Android (arm64, arm32, x86_64, x86_32),
#                        web-threads or web-nothreads, or
#                        ios or visionos, which build an .xcframework for
#                        devices and simulators; <config> is
#                        template_debug or template_release. --key is the
#                        export's per-build key, 32 bytes as 64 hex digits
#                        (requirements.md §7), --fingerprint the 8 hex
#                        digits that name the build in logs and symbol files
#                        (default: from the key). The toolchain defaults to the
#                        directory of this script. The export plugin runs
#                        this command (build_library() in
#                        bridge/src/gdnc_toolchain.cpp).
#                        --symbols compiles the scripts with line-mapped debug
#                        info and writes it, with functions.json, into <dir>
#                        (an absolute path), never into <out>, which stays as
#                        stripped as its config says (docs/debugging.md); one
#                        subfolder per slice for universal and .xcframework
#                        builds.
#                        Release builds strip names (--strip-names).
#                        --leave-out names a file listing, one per line, the
#                        project files an export does not ship: they are not
#                        compiled, and the scripts that are cannot load them,
#                        as in the exported game (bridge/src/gdnc_export_files.h).
#                        --emscripten names the emsdk folder web builds use,
#                        unless the environment variable EMSDK does; with
#                        neither, they use the em++ on PATH.
#                        --web-template (release web builds) names Godot's
#                        standard web template: the game and GDNC are linked
#                        into the engine itself, and <out> is that template
#                        with the new engine (tools/build_web_engine.py).
#                        --stop-file names a file whose existence stops the
#                        build, failing, once the compiler runs already
#                        started finish: the editor's Cancel button makes it.
#                        --parent-pid names the process that started the
#                        build (the editor): once it is gone, the compiler
#                        ends at once with the compiles it started, even
#                        stuck (GDNCCompiler.exit_with_parent()).
#
#   symbolize [--symbols <dir>] [--library <file>] [<crash.txt>]
#                        Print a crash log (the file, or standard input) with
#                        each frame in the GDNC library resolved to
#                        `res://file.gd:line in function`, from the symbol
#                        files `build --symbols` wrote. The files are found
#                        by --symbols, else by the build's fingerprint in
#                        the log (`--verbose` prints it), else by the ID of
#                        the shipped library given as --library, else the
#                        newest in res://.godot/gdnc/symbols/ is used.
#
#   Every emit also writes build_key.cpp, which defines the module's
#   per-build key and fingerprint (bridge/src/class_info.h): the --key and
#   --fingerprint of build, or zeros and theirs.
#
#   --strict makes the report's findings compile errors.
#   --strip-names leaves out every name nothing looks up at run time, as
#   release builds do; --keep-public-names and --strip-names-aggressively
#   (on emit, emit-all, build and report --names) are the export options
#   "Keep Public Names" and "Strip Names Aggressively" (docs/exporting.md).
#   --protect-strings (on emit, emit-all and build) stores string constants
#   XOR-ed with the build key: the export option "Protect Strings".
#   --split-loops (on emit and emit-all) runs long loops in batches, as
#   web release builds do (gdnc::Project::split_loops).
#   --line-map adds #line directives, so native debuggers show the .gd files
#   (docs/debugging.md). They name the scripts by absolute path on this
#   machine, so builds meant to be shipped without debug info leave it off.
#
# Exits with code 0 on success and 1 on failure.
#
# The script runs under the project's own GDScript warning settings, which may
# treat any warning as an error (some contradict each other, such as
# untyped_declaration and inferred_declaration), so it ignores every warning
# of Godot 4.8 (GDScriptWarning::Code, less the three DISABLE_DEPRECATED ones
# that are never raised; spike2_check.py checks the list against Godot's).
# GDNCCompiler is reached through Object.call() because the analyzer cannot
# see engine singletons' methods on an Object-typed value.
extends SceneTree

@warning_ignore_start(
	"unassigned_variable", "unassigned_variable_op_assign", "unused_variable",
	"unused_local_constant", "unused_private_class_variable",
	"unused_parameter", "unused_signal", "shadowed_variable",
	"shadowed_variable_base_class", "shadowed_global_identifier",
	"unreachable_code", "unreachable_pattern", "standalone_expression",
	"standalone_ternary", "incompatible_ternary", "untyped_declaration",
	"inferred_declaration", "unsafe_property_access", "unsafe_method_access",
	"unsafe_cast", "unsafe_call_argument", "unsafe_void_return",
	"return_value_discarded", "static_called_on_instance", "missing_tool",
	"redundant_static_unload", "redundant_await", "missing_await",
	"assert_always_true", "assert_always_false", "integer_division",
	"narrowing_conversion", "int_as_enum_without_cast",
	"int_as_enum_without_match", "enum_variable_without_default", "empty_file",
	"deprecated_keyword", "confusable_identifier",
	"confusable_local_declaration", "confusable_local_usage",
	"confusable_capture_reassignment", "confusable_temporary_modification",
	"inference_on_variant", "native_method_override",
	"get_node_default_without_onready", "onready_with_export",
	"onready_with_cast")

## The runtime headers generated code includes (gdnc_emitter.cpp), precompiled
## once per toolchain and flags by `build`. A header missing here still works,
## it is just parsed per file.
const PCH_HEADER := "#include \"class_info.h\"\n#include \"gdnc_runtime.h\"\n#include <godot_cpp/variant/utility_functions.hpp>\n"
## Runs the compiler jobs at low priority: macOS's scheduler barely weighs
## `nice` but gives way to the user at the utility QoS class (measured: same
## build time, the foreground got 2.6x the processor time). Windows has none.
const LOW_PRIORITY: Dictionary[String, Array] = {
	"/usr/sbin/taskpolicy": ["-c", "utility"],
	"/usr/bin/nice": ["-n", "10"],
}
## A generated file's include of another script's header.
const GENERATED_INCLUDE := "#include \"script_"
## Targets built as several slices and combined: a universal macOS library,
## and iOS and visionOS .xcframeworks for devices and simulators. Each slice
## is a target of the toolchain's runtime/flags.json.
# A versioned shared library: the C library stubs zig links against
# (libc.so.6, libm.so.6, ld-linux-x86-64.so.2).
var _versioned_shared_library := RegEx.create_from_string("\\.so\\.\\d+$")
# A C runtime start object zig builds once per target (crt1.o, crti.o,
# Scrt1.o, MinGW's crt2.obj and dllcrt2.obj).
var _start_object := RegEx.create_from_string("^(dll|S)?crt\\w*\\.(o|obj)$")

# `build --stop-file`'s file, or "".
var _stop_file := ""
# The command that runs em++, for web builds, and the folder its compiler is
# in (_find_emscripten()).
var _emscripten := PackedStringArray()
var _emscripten_home := ""
# `build --web-template`'s file, or "".
var _web_template := ""
var _stop_said := false

const BUNDLES := {
	"macos-universal": ["macos-arm64", "macos-x86_64"],
	"ios": ["ios-arm64", "ios-simulator-arm64"],
	"visionos": ["visionos-arm64", "visionos-simulator-arm64"],
}


func _init() -> void:
	# Before Godot instances the project's autoloads: none of the project's
	# code runs in the compiler, but what a constant needs.
	var compiler: Object = Engine.get_singleton("GDNCCompiler")
	compiler.call("only_compile")


func _initialize() -> void:
	# Godot instances the project's autoloads (the root's only children
	# here) before this runs, their scripts as placeholders (only_compile()),
	# and readies them after it returns. Taken off the root they never enter
	# the tree, where the nodes of a scene would start (a timer, a sound).
	# They live until the commands are done: the analyzer types a scene
	# autoload by its instance's script.
	var autoloads := root.get_children()
	for node in autoloads:
		root.remove_child(node)
	var code := _run(OS.get_cmdline_user_args())
	for node in autoloads:
		node.free()
	quit(code)


func _run(args: PackedStringArray) -> int:
	if args.is_empty():
		printerr("gdnc: missing command (try: version)")
		return 1
	var compiler: Object = Engine.get_singleton("GDNCCompiler")
	match args[0]:
		"version":
			print(str(compiler.call("version")))
			return 0
		"dump":
			return _dump(compiler, args.slice(1))
		"dump-all":
			if args.size() != 2:
				printerr("gdnc: usage: dump-all <out_dir>")
				return 1
			return _dump_all(compiler, args[1])
		"emit", "emit-all":
			# Leading flags, then the output directory (and for emit, paths).
			var line_map := false
			var strict := false
			var strip := false
			var name_options := {}
			var rest := args.slice(1)
			while not rest.is_empty() and rest[0].begins_with("--"):
				if rest[0] == "--line-map":
					line_map = true
				elif rest[0] == "--strict":
					strict = true
				elif rest[0] == "--strip-names":
					strip = true
				elif rest[0] == "--split-loops":
					name_options["split_loops"] = true
				elif _name_option(rest[0], name_options):
					pass
				else:
					printerr("gdnc: unknown option '%s'" % rest[0])
					return 1
				rest = rest.slice(1)
			var paths: PackedStringArray = rest.slice(1) if args[0] == "emit" else _find_scripts("res://")
			if rest.is_empty() or (args[0] == "emit" and paths.is_empty()):
				printerr("gdnc: usage: %s [--line-map] [--strict] [--strip-names] [--keep-public-names] [--strip-names-aggressively] [--protect-strings] [--split-loops] <out_dir>%s" % [args[0], " <res path>..." if args[0] == "emit" else ""])
				return 1
			name_options["strip"] = strip
			# The build key emit writes is zeros (_write_build_key()).
			_protect_with(name_options, "")
			var error := str(compiler.call("emit_cpp", paths, rest[0], line_map, strict, name_options))
			if not error.is_empty():
				printerr(error)
				return 1
			return _write_build_key(rest[0], "", _key_fingerprint(""))
		"report":
			if args.has("--names"):
				var options := {}
				for option in args.slice(1):
					if option != "--names" and not _name_option(option, options):
						printerr("gdnc: unknown option '%s'" % option)
						return 1
				print(str(compiler.call("names_report", _find_scripts("res://"), options)).strip_edges())
				return 0 if str(compiler.call("get_last_error")).is_empty() else 1
			var report_strict := args.size() > 1 and args[1] == "--strict"
			var text := str(compiler.call("report", _find_scripts("res://")))
			print(text.strip_edges())
			var untyped := not text.strip_edges().ends_with("total: 0")
			return 1 if (report_strict and untyped) or not str(compiler.call("get_last_error")).is_empty() else 0
		"build":
			return _build(compiler, args.slice(1))
		"symbolize":
			return _symbolize(args.slice(1))
		_:
			printerr("gdnc: unknown command '%s'" % args[0])
			return 1


func _dump(compiler: Object, paths: PackedStringArray) -> int:
	var result := 0
	for path: String in paths:
		var ir := str(compiler.call("dump_ir", path))
		if ir.is_empty():
			result = 1  # dump_ir has already reported the error.
		else:
			print(ir)
	return result


## Dumps every script in the project. A script that fails to compile is listed
## in failures.txt and does not stop the run; the exit code is non-zero only if
## the output cannot be written.
func _dump_all(compiler: Object, out_dir: String) -> int:
	var failures := PackedStringArray()
	for path: String in _find_scripts("res://"):
		var ir := str(compiler.call("dump_ir", path))
		if ir.is_empty():
			failures.append(str(compiler.call("get_last_error")))
			continue
		var target := out_dir.path_join(path.trim_prefix("res://").replace("::", "--") + ".ir")
		DirAccess.make_dir_recursive_absolute(target.get_base_dir())
		var file := FileAccess.open(target, FileAccess.WRITE)
		if file == null:
			printerr("gdnc: cannot write %s" % target)
			return 1
		file.store_string(ir)

	DirAccess.make_dir_recursive_absolute(out_dir)
	var report := FileAccess.open(out_dir.path_join("failures.txt"), FileAccess.WRITE)
	if report == null:
		printerr("gdnc: cannot write failures.txt in %s" % out_dir)
		return 1
	report.store_string("\n".join(failures) + ("\n" if failures else ""))
	return 0


## Every .gd file under `dir`, and every built-in script of its scenes and
## resources ("res://a.tscn::GDScript_x1"), in the folders the editor's file
## system scans (EditorFileSystem::_scan_new_dir()), which are those an
## export can ship: not hidden, not starting with ".", and not skipped by
## GDNCCompiler.skips_folder() (another project, a .gdignore, the project's
## data folder). Files in `leaving` (an export leaves them out) are skipped,
## their scenes not even opened; so are templates. Sorted for a stable order.
func _find_scripts(dir: String, leaving: Dictionary = {}) -> PackedStringArray:
	var scripts := PackedStringArray()
	var compiler: Object = Engine.get_singleton("GDNCCompiler")
	for file: String in DirAccess.get_files_at(dir):
		if leaving.has(dir.path_join(file)):
			continue
		# In any case, as Godot loads scripts (ResourceFormatLoaderGDScript).
		if file.get_extension().to_lower() == "gd":
			if not _is_template(dir.path_join(file)):
				scripts.append(dir.path_join(file))
		elif file.get_extension().to_lower() in ["tscn", "tres", "scn", "res"]:
			var builtin: PackedStringArray = compiler.call("find_builtin_scripts", dir.path_join(file))
			scripts.append_array(builtin)
	# DirAccess leaves hidden files and folders out, as the editor's scan does.
	for sub: String in DirAccess.get_directories_at(dir):
		if sub.begins_with(".") or compiler.call("skips_folder", dir.path_join(sub)):
			continue
		scripts.append_array(_find_scripts(dir.path_join(sub), leaving))
	scripts.sort()
	return scripts


## Whether `path` is a template for new scripts, in the project's folder of
## them, with a word the editor replaces (GDScriptLanguage::make_template()):
## it cannot be compiled, nor loaded in an interpreted game.
func _is_template(path: String) -> bool:
	var folder := str(ProjectSettings.get_setting("editor/script/templates_search_path"))
	if folder.is_empty() or not path.begins_with(folder.trim_suffix("/") + "/"):
		return false
	var source := FileAccess.get_file_as_string(path)
	return source.contains("_BASE_") or source.contains("_CLASS_") or source.contains("_TS_")


## `build`: emit-all, then compile and link with the toolchain bundle.
##
## Everything goes under res://.godot/gdnc/, which Godot already keeps out of
## exports and version control: the generated C++ in emit/, and objects in
## obj/<target>-<config>/, named by a hash of their source and flags, so a
## repeat build compiles only scripts whose generated code changed
## (requirements.md §8.3). A target in BUNDLES is built once per slice from
## the same generated code, and the slices are combined.
func _build(compiler: Object, args: PackedStringArray) -> int:
	var this_script: Script = get_script()
	var toolchain := this_script.resource_path.get_base_dir()
	var target := ""
	var config := ""
	var key := ""
	var fingerprint := ""
	var symbols := ""
	var leave_out := ""
	var emscripten := ""
	var name_options := { "strip": true }
	var out := ""
	var i := 0
	while i < args.size():
		if _name_option(args[i], name_options):
			i += 1
			continue
		match args[i]:
			"--toolchain", "--target", "--config", "--key", "--fingerprint", "--symbols", "--leave-out", "--stop-file", "--parent-pid", "--emscripten", "--web-template":
				if i + 1 >= args.size():
					printerr("gdnc: %s needs a value" % args[i])
					return 1
				var value := args[i + 1]
				if args[i] == "--toolchain":
					toolchain = value
				elif args[i] == "--target":
					target = value
				elif args[i] == "--key":
					key = value.to_lower()
				elif args[i] == "--fingerprint":
					fingerprint = value.to_lower()
				elif args[i] == "--symbols":
					symbols = value
				elif args[i] == "--leave-out":
					leave_out = value
				elif args[i] == "--emscripten":
					emscripten = value
				elif args[i] == "--web-template":
					_web_template = value
				elif args[i] == "--stop-file":
					_stop_file = value
				elif args[i] == "--parent-pid":
					if not value.is_valid_int():
						printerr("gdnc: --parent-pid must be a process ID")
						return 1
					GDNCCompiler.exit_with_parent(value.to_int())
				else:
					config = value
				i += 2
			_:
				out = args[i]
				i += 1
	if target.is_empty() or config.is_empty() or out.is_empty():
		printerr("gdnc: usage: build [--toolchain <dir>] --target <target> --config <config> [--key <hex>] [--fingerprint <hex>] [--symbols <dir>] [--keep-public-names] [--strip-names-aggressively] [--protect-strings] [--leave-out <file>] [--stop-file <file>] [--parent-pid <pid>] [--emscripten <dir>] [--web-template <zip>] <out>")
		return 1
	if not key.is_empty() and (key.length() != 64 or not key.is_valid_hex_number()):
		printerr("gdnc: --key must be 64 hex digits (32 bytes)")
		return 1
	if fingerprint.is_empty():
		fingerprint = _key_fingerprint(key)
	elif fingerprint.length() != 8 or fingerprint.hex_decode().size() != 4:
		printerr("gdnc: --fingerprint must be 8 hex digits")
		return 1
	if not _web_template.is_empty() and (not target.begins_with("web-") or config != "template_release"):
		printerr("gdnc: --web-template is for release builds for the web")
		return 1
	# Bundles (an .xcframework) are folders, replaced whole; any other folder
	# named as <out> is the project's, kept, as the export keeps it (remove_library()).
	if DirAccess.dir_exists_absolute(out) and not out.trim_suffix(".new").get_extension() in ["xcframework", "framework"]:
		printerr("gdnc: %s is a folder: name a library file (or an .xcframework) to build" % out)
		return 1

	var manifest_text := FileAccess.get_file_as_string(toolchain.path_join("runtime/flags.json"))
	var manifest: Variant = JSON.parse_string(manifest_text)
	var targets: Dictionary = manifest if manifest is Dictionary else {}
	var slices: Array = BUNDLES.get(target, [target])
	for slice: String in slices:
		if not targets.has(slice):
			printerr("gdnc: %s is not a GDNC toolchain for target %s (no runtime/flags.json entry)" % [toolchain, slice])
			return 1
		var target_flags: Dictionary = targets[slice]
		if not target_flags.has(config):
			printerr("gdnc: unknown config '%s'" % config)
			return 1
		var build_config := _build_config(config)
		if not target_flags.has(build_config):
			printerr("gdnc: the toolchain at %s cannot link a game into the web engine (no %s entry for %s)" % [toolchain, build_config, slice])
			return 1
		var slice_flags: Dictionary = target_flags[build_config]
		if slice_flags.has("sdk") and not _has_apple_tools():
			printerr("gdnc: %s builds need Xcode on a Mac (its %s SDK)" % [target, slice_flags["sdk"]])
			return 1
		var runtime := toolchain.path_join("runtime/%s/%s/libgdnc_runtime.a" % [slice, build_config])
		if not FileAccess.file_exists(runtime):
			printerr("gdnc: the toolchain at %s is incomplete (missing %s)" % [toolchain, runtime])
			return 1
		if slice_flags.has("emscripten") and not _find_emscripten(emscripten, str(slice_flags["emscripten"])):
			return 1
	var zig := toolchain.path_join("zig/zig.exe" if OS.get_name() == "Windows" else "zig/zig")
	if not FileAccess.file_exists(zig):
		printerr("gdnc: the toolchain at %s is incomplete (missing %s)" % [toolchain, zig])
		return 1
	if _is_mach_o(target) and not symbols.is_empty() and not _has_apple_tools():
		# shortcut: macOS symbol files need a Mac with the command line
		# tools (dsymutil, strip); elsewhere the library is built without.
		printerr("gdnc: warning: no symbol files for macOS: dsymutil and strip (Xcode command line tools) are missing")
		symbols = ""
	if not _emscripten.is_empty():
		# shortcut: no symbol files for the web; add them with a way to
		# symbolize a browser's WebAssembly backtraces.
		symbols = ""

	# A developer's own zig or C setup would change what is built, or break
	# it: zig's library folder and C library, clang's header and library
	# paths and command-line edits, lld-link's options. This process only.
	for variable in BUILD_ENVIRONMENT:
		OS.unset_environment(variable)
	var left_out := PackedStringArray()
	if not leave_out.is_empty():
		if not FileAccess.file_exists(leave_out):
			printerr("gdnc: cannot read %s" % leave_out)
			return 1
		left_out = FileAccess.get_file_as_string(leave_out).split("\n", false)
	var cache := ProjectSettings.globalize_path("res://.godot/gdnc")
	if not _lock_build(cache):
		return 1
	var result := _build_in_cache(compiler, cache, target, config, key, fingerprint, symbols, name_options, toolchain, zig, slices, targets, out, left_out)
	_unlock_build(cache)
	return result


## Finds the Emscripten a web build uses, into _emscripten: the folder the
## environment variable EMSDK names, then `folder` (--emscripten, the editor
## setting), then the em++ on PATH. False, after printing why, unless it is
## `version`: a side module must be built with the Emscripten the engine was,
## which keeps no stable ABI between versions.
func _find_emscripten(folder: String, version: String) -> bool:
	var environment := OS.get_environment("EMSDK")
	var named_by := "the editor setting gdnc/web/emscripten_path"
	if not environment.is_empty():
		folder = environment
		named_by = "the environment variable EMSDK"
	var problem := ""
	var command := PackedStringArray(["em++"])
	if not folder.is_empty():
		command = _emscripten_in(folder)
		if command.is_empty():
			problem = "%s (from %s) holds no Emscripten" % [folder, named_by]
	if problem.is_empty():
		var output: Array = []
		var code := OS.execute(command[0], command.slice(1) + PackedStringArray(["-v"]), output, true)
		var text := "".join(output).strip_edges()
		var found := RegEx.create_from_string("(?m)^emcc .*\\) (\\d+\\.\\d+\\.\\d+)").search(text)
		var where := "the em++ on PATH" if folder.is_empty() else "%s (from %s)" % [folder, named_by]
		if code == 0 and found != null and found.get_string(1) == version:
			_emscripten = command
			var home := RegEx.create_from_string("(?m)^InstalledDir: (.*)$").search(text)
			_emscripten_home = home.get_string(1).strip_edges() if home != null else ""
			return true
		if code == 0 and found != null:
			problem = "%s is version %s" % [where, found.get_string(1)]
		elif folder.is_empty():
			problem = "none was found"
		else:
			# Its own words, such as a Python too old for it: the last line
			# that names an error (Python's version takes two lines).
			var error := text.get_slice("\n", text.count("\n"))
			for line in text.split("\n"):
				if line.contains("rror: "):
					error = line.strip_edges()
			problem = "%s does not run: %s" % [where, error]
	printerr("gdnc: web builds need Emscripten %s, the version Godot's web templates are built with, but %s. Install that version with emsdk (https://emscripten.org/docs/getting_started/downloads.html) and name its folder in the editor setting gdnc/web/emscripten_path." % [version, problem])
	return false


## The command that runs em++ from `folder`, an emsdk folder or one holding
## em++.py itself (Homebrew's libexec), or [] if it is neither. em++ is a
## Python script; an editor started from the desktop has none of the
## variables emsdk_env sets, and the system's Python may be too old for it
## (macOS's is), so the emsdk's own runs it where it has one: the newest, as
## an updated emsdk keeps its older ones.
func _emscripten_in(folder: String) -> PackedStringArray:
	for scripts: String in [folder.path_join("upstream/emscripten"), folder]:
		var script := scripts.path_join("em++.py")
		if not FileAccess.file_exists(script):
			continue
		var python := OS.get_environment("EMSDK_PYTHON")
		var own := folder.path_join("python")
		if python.is_empty() and DirAccess.dir_exists_absolute(own):
			var newest := ""
			for release in DirAccess.get_directories_at(own):
				var candidate := own.path_join(release).path_join("python.exe" if OS.get_name() == "Windows" else "bin/python3")
				# By number: 3.13 comes after 3.9.
				if release.naturalnocasecmp_to(newest) > 0 and FileAccess.file_exists(candidate):
					newest = release
					python = candidate
		if python.is_empty():
			python = "python" if OS.get_name() == "Windows" else "python3"
		return PackedStringArray([python, "-E", script])
	return PackedStringArray()


## Takes the project's build lock, `cache`/build.lock (a folder holding the
## process id in `pid`), waiting while another gdnc process builds the
## project: builds share the generated code, the object files and zig's
## cache. The folder is made with its id under another name and renamed into
## place, so a lock always has its id. One whose build is gone (killed, or
## the machine switched off) is taken over (_take_over()).
func _lock_build(cache: String) -> bool:
	DirAccess.make_dir_recursive_absolute(cache)
	var lock := cache.path_join("build.lock")
	var claim := "%s.%d" % [lock, OS.get_process_id()]
	var announced := false
	while true:
		DirAccess.make_dir_absolute(claim)
		var file := FileAccess.open(claim.path_join("pid"), FileAccess.WRITE)
		if file == null:
			_remove_tree(claim)
			printerr("gdnc: cannot write " + claim.path_join("pid"))
			return false
		file.store_string(str(OS.get_process_id()))
		file.close()
		# Fails while another lock is there (but for an emptied one, about to
		# be removed, which it may replace).
		if DirAccess.rename_absolute(claim, lock) == OK:
			return true
		_remove_tree(claim)
		if _take_over(lock):
			continue
		if _stopped():
			return false
		if not announced:
			print("gdnc: waiting for another build of this project to finish (%s)" % lock)
			announced = true
		OS.delay_msec(250)
	return false


## Removes the build lock `lock` if the process holding it is gone; true if
## it is gone now. The id is moved aside first, to `pid.<this process>`,
## which only one build can do: two builds waiting for the same gone process
## once both removed the lock, the second the one the first had just taken.
## An id whose process runs is put back. A build stopped while taking a lock
## over leaves its `pid.<n>`, which the next takes over the same way.
func _take_over(lock: String) -> bool:
	var dir := DirAccess.open(lock)
	if dir == null:
		return true
	var ids := dir.get_files()
	if ids.is_empty():
		# Emptied by a build stopped while removing it.
		return DirAccess.remove_absolute(lock) == OK
	var id := "pid" if ids.has("pid") else ids[0]
	# The process holding the lock, or the one taking it over.
	var process := _read_quietly(lock.path_join(id)) if id == "pid" else id.get_extension()
	if process.is_valid_int() and _build_runs(process.to_int()):
		return false
	var aside := lock.path_join("pid.%d" % OS.get_process_id())
	if DirAccess.rename_absolute(lock.path_join(id), aside) != OK:
		return false  # Another build moved it first.
	var holder := _read_quietly(aside)
	if holder.is_valid_int() and _build_runs(holder.to_int()):
		DirAccess.rename_absolute(aside, lock.path_join("pid"))
		return false
	DirAccess.remove_absolute(aside)
	return DirAccess.remove_absolute(lock) == OK


## The text of the file `path`, or "" if it cannot be read: another build
## may have moved it since it was listed, which is no error.
func _read_quietly(path: String) -> String:
	var file := FileAccess.open(path, FileAccess.READ)
	return file.get_as_text() if file != null else ""


## Whether `build --stop-file`'s file exists: the build stops, failing,
## between compiler runs, never during one (an object file half written).
func _stopped() -> bool:
	if _stop_file.is_empty() or not FileAccess.file_exists(_stop_file):
		return false
	if not _stop_said:
		_stop_said = true
		printerr("gdnc: stopped (%s)" % _stop_file)
	return true


## Whether process `pid` runs and is a compiler, by its program's name: the
## system may have given the id of a build long gone to another program since,
## which a build would wait for as long as that runs.
## (OS.is_process_running() knows only this process's children.)
func _build_runs(pid: int) -> bool:
	var program := OS.get_executable_path().get_file()
	var output := []
	if OS.get_name() == "Windows":
		OS.execute("tasklist", ["/FI", "PID eq %d" % pid, "/NH", "/FO", "CSV"], output)
		return "".join(output).to_lower().contains("\"%s\",\"%d\"" % [program.to_lower(), pid])
	if OS.execute("kill", ["-0", str(pid)]) != 0:
		return false
	# Without an answer (a `ps` that lacks these options), taken for a build.
	if OS.execute("ps", ["-p", str(pid), "-o", "comm="], output) != 0:
		return true
	# macOS gives the whole path, Linux the name's first 15 characters.
	return "".join(output).strip_edges().get_file().left(15) == program.left(15)


## Gives back the lock _lock_build() took.
func _unlock_build(cache: String) -> void:
	var lock := cache.path_join("build.lock")
	DirAccess.remove_absolute(lock.path_join("pid"))
	DirAccess.remove_absolute(lock)


## _build() with the project's build lock held: generates the code into
## `cache` and builds `out`. Returns the exit code.
func _build_in_cache(compiler: Object, cache: String, target: String, config: String, key: String, fingerprint: String, symbols: String, name_options: Dictionary, toolchain: String, zig: String, slices: Array, targets: Dictionary, out: String, left_out: PackedStringArray) -> int:
	# Generated code: a fresh directory, so a deleted script leaves nothing behind.
	var emit_dir := cache.path_join("emit")
	_remove_files(emit_dir)
	# Line-mapped code only with symbols: #line names the .gd files by their
	# path on this machine, which then appears only in the symbol files.
	# Debug builds keep every name, for the debugger and reflection.
	name_options["strip"] = config == "template_release"
	name_options["split_loops"] = config == "template_release" and target.begins_with("web-")
	_protect_with(name_options, key)
	# A release game raises no GDScript warnings, so none fails a script
	# there; off before the walk, which loads built-in scripts.
	if config == "template_release":
		compiler.call("ignore_warnings")
	# The scripts the export ships: its files, and the built-in scripts of its scenes and resources.
	# Left out before the walk, which loads scenes with built-in scripts:
	# nothing a left-out file holds may reach the caches.
	var leaving := {}
	for path: String in left_out:
		leaving[path] = true
	compiler.call("leave_out", left_out)
	var scripts := _find_scripts("res://", leaving)
	var error := str(compiler.call("emit_cpp", scripts, emit_dir, not symbols.is_empty(), false, name_options))
	if not error.is_empty():
		printerr(error)
		if not left_out.is_empty():
			printerr("gdnc: the export preset leaves out %d of the project's files, which the exported game cannot load, compiled or interpreted (docs/exporting.md)" % left_out.size())
		return 1
	if _stopped() or _write_build_key(emit_dir, key, fingerprint) != 0:
		return 1
	var texts := {}
	for file: String in DirAccess.get_files_at(emit_dir):
		texts[file] = FileAccess.get_file_as_string(emit_dir.path_join(file))

	DirAccess.make_dir_recursive_absolute(out.get_base_dir())
	# zig keeps a copy of everything it compiles and links in its cache (by
	# default ~/.cache/zig, hidden in the home folder) and never
	# deletes any. Here it is the project's own, pruned after each build.
	var zig_cache := cache.path_join("zig-cache")
	# Only the current toolchain's runtimes: another toolchain (a GDNC
	# update) builds its own, so the old ones go.
	var version := FileAccess.get_file_as_string(toolchain.path_join("VERSION"))
	if FileAccess.get_file_as_string(zig_cache.path_join("VERSION")) != version:
		_remove_tree(zig_cache)
		DirAccess.make_dir_recursive_absolute(zig_cache)
		var stamp := FileAccess.open(zig_cache.path_join("VERSION"), FileAccess.WRITE)
		stamp.store_string(version)
		stamp.close()
	OS.set_environment("ZIG_GLOBAL_CACHE_DIR", zig_cache)
	OS.set_environment("ZIG_LOCAL_CACHE_DIR", zig_cache)
	var result := _build_slices(slices, target, config, targets, toolchain, zig, cache, emit_dir, texts, fingerprint, symbols, out)
	OS.unset_environment("ZIG_GLOBAL_CACHE_DIR")
	OS.unset_environment("ZIG_LOCAL_CACHE_DIR")
	_prune_zig_cache(zig_cache, cache)
	return result


## Builds every slice of `target` into `out` (several are combined into a
## universal file or an .xcframework). Returns the exit code.
func _build_slices(slices: Array, target: String, config: String, targets: Dictionary, toolchain: String, zig: String, cache: String, emit_dir: String, texts: Dictionary, fingerprint: String, symbols: String, out: String) -> int:
	var built := PackedStringArray()
	var compiled := 0
	var total := 0
	for slice: String in slices:
		# A bundle's slices are built in the cache under the library's own
		# name (which their symbol files take), then combined into `out`.
		var slice_out := out
		if slices.size() > 1:
			slice_out = cache.path_join("slices").path_join(slice).path_join(out.get_file().trim_suffix(".new").trim_suffix(".xcframework").trim_suffix(".dylib") + ".dylib")
			DirAccess.make_dir_recursive_absolute(slice_out.get_base_dir())
		var slice_symbols := symbols if symbols.is_empty() or slices.size() == 1 else symbols.path_join(slice)
		var target_flags: Dictionary = targets[slice]
		var build_config := _build_config(config)
		var config_flags: Dictionary = target_flags[build_config]
		var counts := _build_slice(slice, build_config, config_flags, toolchain, zig, cache, emit_dir, texts, fingerprint, slice_symbols, slice_out)
		OS.unset_environment("ZIG_LIBC")
		if counts.is_empty():
			for file in built:
				DirAccess.remove_absolute(file)
			return 1
		built.append(slice_out)
		compiled += counts[0]
		total += counts[1]
	if slices.size() > 1:
		# A universal file as Godot's macOS export writes one (LipO).
		var failure: String = Engine.get_singleton("GDNCCompiler").call("write_fat", out, built) if target == "macos-universal" else _write_xcframework(built, slices, out)
		for file in built:
			DirAccess.remove_absolute(file)
		if not failure.is_empty():
			printerr("gdnc: writing %s failed: %s" % [out, failure])
			return 1
	print("gdnc: built %s (%d of %d files compiled), build key %s" % [out, compiled, total, fingerprint])
	return 0


## The toolchain's entry (runtime/flags.json) for a build of `config`.
func _build_config(config: String) -> String:
	return config if _web_template.is_empty() else "linked"


## Compiles the generated code in `emit_dir` (`texts`: its files' contents)
## for the single target `slice` with its manifest entry `flags`, and links
## it with the slice's runtime into `out`, with symbol files in `symbols` if
## not "". Returns [files compiled, files], or [] after printing the error.
func _build_slice(slice: String, config: String, flags: Dictionary, toolchain: String, zig: String, cache: String, emit_dir: String, texts: Dictionary, fingerprint: String, symbols: String, out: String) -> Array:
	# Apple's mobile SDKs build with Xcode's clang, the web with Emscripten,
	# everything else with zig.
	var cc := zig
	var cc_args := PackedStringArray(["c++"])
	if flags.has("sdk"):
		cc = "xcrun"
		cc_args = PackedStringArray(["--sdk", flags["sdk"], "clang++"])
	elif flags.has("emscripten"):
		cc = _emscripten[0]
		cc_args = _emscripten.slice(1)
	var runtime := toolchain.path_join("runtime/%s/%s/libgdnc_runtime.a" % [slice, config])
	var obj_dir := cache.path_join("obj/%s-%s" % [slice, config])
	DirAccess.make_dir_recursive_absolute(obj_dir)
	if flags.has("sysroot"):
		# Android: zig has no C library for it, so it is told where the
		# runtime pack's copy of the NDK's is (tools/zig_build.py libc_file()).
		var sysroot := toolchain.path_join("runtime").path_join(slice).path_join("sysroot")
		var sysroot_info: Dictionary = flags["sysroot"]
		var triple: String = sysroot_info["triple"]
		var lib := sysroot.path_join("lib").path_join(triple)
		var libc := obj_dir.path_join("libc.txt")
		var writer := FileAccess.open(libc, FileAccess.WRITE)
		writer.store_string("include_dir=%s\nsys_include_dir=%s\ncrt_dir=%s\ncc_dir=%s\nmsvc_lib_dir=\nkernel32_lib_dir=\ndarwin_sdk_dir=\n"
				% [sysroot.path_join("include"), sysroot.path_join("include").path_join(triple), lib, lib])
		writer.close()
		# _build() unsets it after each slice.
		OS.set_environment("ZIG_LIBC", libc)
	var include := toolchain.path_join("runtime/include")
	var compile_list: Array = flags["compile"]
	var compile_flags := PackedStringArray(compile_list)
	if not symbols.is_empty():
		# Debug info for the generated code only: the prebuilt runtime has none.
		compile_flags[compile_flags.find("-g0")] = "-g"
	var include_list: Array = flags["include"]
	for sub: String in include_list:
		compile_flags.append("-I" + include.path_join(sub))
	# What every object depends on besides its own code: the flags, the
	# toolchain release (which fixes the runtime headers) and, for the web,
	# where Emscripten is: the precompiled header names its headers by path,
	# and clang rejects it once they are elsewhere.
	var shared := (" ".join(compile_flags) + _emscripten_home + "\n" + FileAccess.get_file_as_string(toolchain.path_join("VERSION"))).sha256_text()
	# The runtime headers every generated file includes, parsed once into a
	# precompiled header: most of a small script's compile time otherwise.
	var pch := obj_dir.path_join(shared + ".pch")
	# One header per precompiled header: clang rejects a .pch whose header
	# changed or went, so builds with other flags must not rewrite it.
	var pch_source := obj_dir.path_join(shared + ".h")
	if not FileAccess.file_exists(pch) or not FileAccess.file_exists(pch_source):
		var writer := FileAccess.open(pch_source, FileAccess.WRITE)
		writer.store_string(PCH_HEADER)
		writer.close()
		var pch_job := PackedStringArray(cc_args)
		pch_job.append_array(compile_flags)
		# Written aside and renamed, so an interrupted build leaves no half file.
		# Without the headers' times: a toolchain unpacked again gives them new
		# ones, and clang would reject the header. Their content is already in
		# the file name (`shared` includes the toolchain's VERSION).
		pch_job.append_array(["-Xclang", "-fno-pch-timestamp", "-x", "c++-header", pch_source, "-o", pch + ".tmp"])
		var pch_failure := _execute(cc, pch_job)
		if not pch_failure.is_empty() or DirAccess.rename_absolute(pch + ".tmp", pch) != OK:
			printerr("gdnc: precompiling the runtime headers failed:\n" + pch_failure)
			return []
	var jobs: Array[PackedStringArray] = []
	var objects := PackedStringArray()
	for file: String in texts:
		if file.get_extension() != "cpp":
			continue
		# An object depends on its own source and the generated headers it
		# includes, directly or through one another, so editing one script
		# recompiles only the scripts that use its header.
		var identity: String = shared + texts[file]
		for header: String in _generated_includes(file, texts):
			identity += texts[header]
		# Named after its source first: zig's Mach-O linker lays objects
		# out in the order of their names, and a name of the hash alone
		# shuffled the game's code at every toolchain change (each moves
		# timings a few per cent, docs/benchmarks.md).
		var object := obj_dir.path_join(file.get_basename() + "-" + identity.sha256_text() + ".o")
		objects.append(object)
		if not FileAccess.file_exists(object):
			var job := PackedStringArray(cc_args)
			job.append_array(compile_flags)
			# Unpacking the toolchain again gives the runtime headers new
			# times; compare their content instead, which VERSION fixes.
			job.append_array(["-include-pch", pch, "-fpch-validate-input-files-content", "-c", emit_dir.path_join(file), "-o", object + ".tmp"])
			jobs.append(job)
	var failure := _run_parallel(cc, jobs)
	# Each object written aside and renamed once all compiled, as the
	# precompiled header is: zig leaves an empty object for a source it
	# failed to compile (for macOS), which the next build would link.
	var compiled := failure.is_empty() and not _stopped()
	for job in jobs:
		var written: String = job[job.size() - 1]
		if not compiled:
			DirAccess.remove_absolute(written)
		elif DirAccess.rename_absolute(written, written.trim_suffix(".tmp")) != OK:
			failure = "could not move " + written
	if _stopped():
		return []
	if not failure.is_empty():
		printerr("gdnc: compiling the generated C++ failed:\n" + failure)
		return []

	var link := PackedStringArray(cc_args)
	var link_list: Array = flags["link"]
	link.append_array(PackedStringArray(link_list))
	if slice.begins_with("windows-"):
		# Keep the import library in the cache, not next to the game's DLL.
		link.append("-Wl,--out-implib," + obj_dir.path_join("gdnc.lib"))
	elif _is_mach_o(slice):
		# The install name defaults to the path linked to, in the build cache,
		# which would put this machine's paths into every game. Godot loads
		# the library by path; on iOS and visionOS its framework finds it
		# through @rpath.
		link.append("-Wl,-install_name,@rpath/" + out.get_file().trim_suffix(".new"))
	elif not flags.has("emscripten"):  # Its link flags name the only export.
		# Linux and Android: export the entry point only. Hidden visibility
		# does not reach what the C++ runtime marks for export itself (on
		# arm32, libc++abi's __cxa_end_cleanup).
		var exports := obj_dir.path_join("exports.map")
		var writer := FileAccess.open(exports, FileAccess.WRITE)
		writer.store_string("{ global: gdnc_library_init; local: *; };\n")
		writer.close()
		link.append("-Wl,--version-script," + exports)
	link.append_array(objects)
	link.append(runtime)
	if not _web_template.is_empty():
		failure = _link_web_template(cc, link, toolchain.path_join("runtime").path_join(slice).path_join("engine"), out, obj_dir)
		if not failure.is_empty():
			printerr("gdnc: linking the web engine failed:\n" + failure)
			return []
		_prune_cache(obj_dir, objects + PackedStringArray([pch, pch_source]))
		return [jobs.size(), objects.size()]
	if slice.begins_with("windows-"):
		OS.set_environment("_LINK_", WINDOWS_LINK)
	if symbols.is_empty():
		link.append_array(["-o", out])
		failure = _link(cc, link, obj_dir)
	else:
		failure = _link_with_symbols(cc, link, slice, config, fingerprint, out, symbols, emit_dir, obj_dir)
	OS.unset_environment("_LINK_")
	if not failure.is_empty():
		printerr("gdnc: linking %s failed:\n%s" % [out, failure])
		return []
	_prune_cache(obj_dir, objects + PackedStringArray([pch, pch_source, obj_dir.path_join("gdnc.lib"), obj_dir.path_join("libc.txt"), obj_dir.path_join("exports.map")]))
	return [jobs.size(), objects.size()]


## Links the game (`link`: em++'s arguments, its objects and GDNC's runtime)
## into the web engine in the folder `engine` (tools/build_web_engine.py), and
## writes `out`: the template _web_template with that engine in place of its
## own. Returns an error, or "".
func _link_web_template(cc: String, link: PackedStringArray, engine: String, out: String, obj_dir: String) -> String:
	var loader := FileAccess.get_file_as_bytes(engine.path_join("engine.js"))
	if loader.is_empty() or not FileAccess.file_exists(engine.path_join("KEY")):
		return "the toolchain is incomplete (missing files in %s)" % engine
	var work := obj_dir.path_join("engine")
	_remove_tree(work)
	DirAccess.make_dir_recursive_absolute(work)
	link = link + PackedStringArray(["-Wl,--whole-archive", engine.path_join("engine.a"), "-Wl,--no-whole-archive"])
	for flag in FileAccess.get_file_as_string(engine.path_join("LINK_FLAGS")).split("\n", false):
		link.append(flag.replace("{engine}", engine))
	link.append_array(["-o", work.path_join("godot.js")])
	var failure := _link(cc, link, obj_dir)
	if failure.is_empty():
		# As platform/web/SCsub joins them, a line between.
		var script := FileAccess.get_file_as_bytes(work.path_join("godot.js"))
		script.append_array("\n".to_utf8_buffer())
		script.append_array(loader)
		failure = _write_web_template({"godot.js": script, "godot.wasm": FileAccess.get_file_as_bytes(work.path_join("godot.wasm"))}, out)
	_remove_tree(work)
	return failure


## Writes `out`: the zip _web_template with the files `replaced` (name: bytes)
## in place of its own. Returns an error, or "".
func _write_web_template(replaced: Dictionary, out: String) -> String:
	var template := ZIPReader.new()
	if template.open(_web_template) != OK:
		return "cannot read the web template " + _web_template
	var writer := ZIPPacker.new()
	if writer.open(out) != OK:
		return "cannot write " + out
	var found := 0
	var written := true
	for file in template.get_files():
		var data: PackedByteArray = replaced[file] if replaced.has(file) else template.read_file(file)
		found += int(replaced.has(file))
		written = written and not (replaced.has(file) and data.is_empty())
		written = written and writer.start_file(file) == OK and writer.write_file(data) == OK and writer.close_file() == OK
	written = writer.close() == OK and written
	template.close()
	if found != replaced.size():
		return "%s is not one of Godot's web templates (no %s)" % [_web_template, " or ".join(PackedStringArray(replaced.keys()))]
	return "" if written else "cannot write " + out


## Whether `target` builds Mach-O code (macOS, iOS, visionOS).
func _is_mach_o(target: String) -> bool:
	return target.get_slice("-", 0) in ["macos", "ios", "visionos"]


## Writes the .xcframework folder `out` holding the dynamic libraries
## `libraries`, built for the targets `slices` (a device and a simulator).
## Godot's iOS and visionOS exports turn each into a framework inside the
## Xcode project (EditorExportPlatformAppleEmbedded::_convert_to_framework).
## Returns an error, or "".
func _write_xcframework(libraries: PackedStringArray, slices: Array, out: String) -> String:
	_remove_tree(out)
	# libgdnc.ios.template_debug.xcframework[.new] -> libgdnc.ios.template_debug.dylib
	var binary := out.get_file().trim_suffix(".new").trim_suffix(".xcframework") + ".dylib"
	var entries := ""
	for n in slices.size():
		var slice: String = slices[n]
		# ios-arm64, ios-arm64-simulator, xros-arm64...: as xcodebuild names them.
		var platform := "xros" if slice.begins_with("visionos") else "ios"
		var simulator := slice.contains("-simulator-")
		var identifier := platform + "-arm64" + ("-simulator" if simulator else "")
		DirAccess.make_dir_recursive_absolute(out.path_join(identifier))
		if DirAccess.copy_absolute(libraries[n], out.path_join(identifier).path_join(binary)) != OK:
			return "cannot copy " + libraries[n]
		entries += "\t\t<dict>\n"
		entries += "\t\t\t<key>BinaryPath</key>\n\t\t\t<string>%s</string>\n" % binary
		entries += "\t\t\t<key>LibraryIdentifier</key>\n\t\t\t<string>%s</string>\n" % identifier
		entries += "\t\t\t<key>LibraryPath</key>\n\t\t\t<string>%s</string>\n" % binary
		entries += "\t\t\t<key>SupportedArchitectures</key>\n\t\t\t<array>\n\t\t\t\t<string>arm64</string>\n\t\t\t</array>\n"
		entries += "\t\t\t<key>SupportedPlatform</key>\n\t\t\t<string>%s</string>\n" % platform
		if simulator:
			entries += "\t\t\t<key>SupportedPlatformVariant</key>\n\t\t\t<string>simulator</string>\n"
		entries += "\t\t</dict>\n"
	var file := FileAccess.open(out.path_join("Info.plist"), FileAccess.WRITE)
	if file == null:
		return "cannot write %s/Info.plist" % out
	file.store_string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
			+ "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
			+ "<plist version=\"1.0\">\n<dict>\n\t<key>AvailableLibraries</key>\n\t<array>\n" + entries + "\t</array>\n"
			+ "\t<key>CFBundlePackageType</key>\n\t<string>XFWK</string>\n"
			+ "\t<key>XCFrameworkFormatVersion</key>\n\t<string>1.0</string>\n</dict>\n</plist>\n")
	return ""


## Deletes the file or folder `path`, with everything in it.
func _remove_tree(path: String) -> void:
	var folder := DirAccess.open(path) if DirAccess.dir_exists_absolute(path) else null
	if folder != null:
		folder.include_hidden = true  # One hidden file left would keep the folder.
		for dir in folder.get_directories():
			_remove_tree(path.path_join(dir))
		for file in folder.get_files():
			DirAccess.remove_absolute(path.path_join(file))
	DirAccess.remove_absolute(path)


## Prunes zig's cache `dir` to what is slow to rebuild and does not grow with
## builds: the C and C++ runtimes zig builds once per target (archives and
## start objects, whose manifests would otherwise outlive them) and the
## versioned C library stubs it links against (libc.so.6...), with the
## manifests zig finds them by. Everything else is a copy of an object or
## library a build compiled or linked, with its manifest (which names a file
## in the project's `build_dir`), and would otherwise pile up with every
## export.
func _prune_zig_cache(dir: String, build_dir: String) -> void:
	var manifests := dir.path_join("h")
	if not DirAccess.dir_exists_absolute(manifests):
		return  # zig has not run: another compiler builds iOS, visionOS and the web.
	for file: String in DirAccess.get_files_at(manifests):
		# Bytes, not UTF-8: a manifest holds binary digests too.
		if FileAccess.get_file_as_bytes(manifests.path_join(file)).get_string_from_ascii().contains(build_dir):
			DirAccess.remove_absolute(manifests.path_join(file))
	var entries := dir.path_join("o")
	for entry: String in DirAccess.get_directories_at(entries):
		var path := entries.path_join(entry)
		var keep := false
		for file: String in DirAccess.get_files_at(path):
			if file.ends_with(".a") or file.ends_with(".lib") or _versioned_shared_library.search(file) != null or _start_object.search(file) != null:
				keep = true
				break
		if not keep:
			_remove_tree(path)
	_remove_tree(dir.path_join("tmp"))


## Deletes what an earlier build left in `obj_dir` and this one did not use:
## objects of code since changed (every release export's new build key
## changes all of it), and precompiled headers of other flags or toolchains.
## Without this the cache grows by a full set of objects per export.
func _prune_cache(obj_dir: String, used: PackedStringArray) -> void:
	for file: String in DirAccess.get_files_at(obj_dir):
		var path := obj_dir.path_join(file)
		if not used.has(path):
			DirAccess.remove_absolute(path)


## Records the name-stripping option `arg` in `options` (the keys of
## GDNCCompiler.emit_cpp()'s strip_names); false if `arg` is not one.
func _name_option(arg: String, options: Dictionary) -> bool:
	match arg:
		"--keep-public-names":
			options["keep_public"] = true
		"--strip-names-aggressively":
			options["aggressive"] = true
		"--protect-strings":
			options["protect"] = true
		_:
			return false
	return true


## With --protect-strings in `options`, sets the key constants are
## protected with: `key` (hex), or the zeros of a build without one.
func _protect_with(options: Dictionary, key: String) -> void:
	if options.get("protect", false):
		options["protect_key"] = key if not key.is_empty() else "00".repeat(32)


## Runs `program` with `args`; returns its output if it fails, or "".
func _execute(program: String, args: PackedStringArray) -> String:
	var output: Array = []
	var code := OS.execute(program, args, output, true)
	if code == 0:
		return ""
	return "%s exited with %d:\n%s" % [program.get_file(), code, "".join(output)]


## The environment variables zig, clang, lld-link and em++ read that a build
## must not inherit (_build()).
const BUILD_ENVIRONMENT: Array[String] = ["ZIG_LIB_DIR", "ZIG_LIBC", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH",
		"OBJC_INCLUDE_PATH", "OBJCPLUS_INCLUDE_PATH", "LIBRARY_PATH", "CCC_OVERRIDE_OPTIONS", "LINK", "_LINK_", "EMCC_CFLAGS"]


## lld-link's options for every Windows link, through its _LINK_ variable
## (zig takes no -Wl for them): keep unused sections. lld-link removes them
## whenever zig writes no .pdb, and with them the static constructors that
## register godot-cpp's engine classes (each tied to a variable nothing
## reads), so every wrapped engine object printed "Cannot find instance
## binding callbacks". Keep in sync with WINDOWS_LINK in tools/zig_build.py.
const WINDOWS_LINK := "/OPT:NOREF"


## The longest command line a link passes directly: a Windows one holds at
## most 32767 UTF-16 characters (CreateProcessW, which OS.execute() calls),
## fewer than the object paths of a few hundred scripts.
const LONGEST_COMMAND := 30000


## Runs the link `args` with `cc`. Its objects (side by side in `args`, in
## the build cache `obj_dir`) are named from the project's folder, the
## working directory (Godot's --path), which keeps the command short and the
## project's own path out of it. A command too long for Windows reads them
## from a response file, on every host, so that each host links big
## projects the same way. zig reads an apostrophe there as a quote, with no
## way to escape it: other arguments stay on the command line, and objects
## whose name still has one (named in full: the working directory is not
## the project's) are passed directly where the limit is far higher than
## Windows'. The file goes after
## the link; one an interrupted build left is pruned by the next
## (_prune_cache()).
func _link(cc: String, args: PackedStringArray, obj_dir: String) -> String:
	args = args.duplicate()
	var objects := PackedStringArray()
	var apostrophe := false
	var project := ProjectSettings.globalize_path("res://").trim_suffix("/") + "/"
	for i in args.size():
		if args[i].begins_with(obj_dir) and args[i].get_extension() == "o":
			var relative := args[i].trim_prefix(project)
			if relative != args[i] and FileAccess.file_exists(relative):
				args[i] = relative
			objects.append(args[i])
			apostrophe = apostrophe or args[i].contains("'")
	var length := cc.length()
	for arg in args:
		length += arg.length() + 3  # A space and quotes.
	# GDNC_TEST_LONGEST_COMMAND: a lower limit, for tools/phase3_check.py.
	var longest := int(OS.get_environment("GDNC_TEST_LONGEST_COMMAND")) if OS.has_environment("GDNC_TEST_LONGEST_COMMAND") else LONGEST_COMMAND
	if cc == "xcrun" or length <= longest:
		return _execute(cc, args)  # xcrun: macOS only, whose limit is a megabyte.
	if objects.is_empty() or apostrophe:
		if objects.is_empty() or OS.get_name() != "Windows":
			return _execute(cc, args)
		return "linking %d objects needs a response file, and zig cannot read an apostrophe (') in one: move the project to a folder whose path has no apostrophe (%s)" % [objects.size(), ProjectSettings.globalize_path("res://")]
	print("gdnc: linking %d objects through a response file" % objects.size())
	var response := obj_dir.path_join("link.rsp")
	var file := FileAccess.open(response, FileAccess.WRITE)
	if file == null:
		return "cannot write " + response
	for object: String in objects:
		file.store_string(_response_argument(object) + "\n")
	file.close()
	var first := args.find(objects[0])
	var command := args.slice(0, first)
	command.append("@" + response)
	command.append_array(args.slice(first + objects.size()))
	var failure := _execute(cc, command)
	DirAccess.remove_absolute(response)
	return failure


## `arg` quoted for a response file as zig reads one, by Windows' rules:
## backslashes are literal except before a quote, so those are doubled and
## a quote in the argument is escaped.
func _response_argument(arg: String) -> String:
	var quoted := "\""
	var backslashes := 0
	for c in arg:
		if c == "\\":
			backslashes += 1
			continue
		quoted += "\\".repeat(backslashes * 2 + 1) + "\"" if c == "\"" else "\\".repeat(backslashes) + c
		backslashes = 0
	return quoted + "\\".repeat(backslashes * 2) + "\""


## Removes `flag` from `args`, if there.
func _remove_flag(args: PackedStringArray, flag: String) -> void:
	if args.has(flag):
		args.remove_at(args.find(flag))


## Whether macOS's developer tools (dsymutil, strip, atos) are installed.
## Without them /usr/bin/dsymutil is a stub that offers to install them in a
## dialog, so check before running one.
func _has_apple_tools() -> bool:
	return OS.get_name() == "macOS" and OS.execute("xcode-select", ["-p"]) == 0


## Links the library `out` (`link` is the compiler `cc`'s arguments without -o) and writes
## its symbol files into the directory `symbols`. The shipped library is
## stripped as the config's link flags say; the symbol files are the only way
## back from it to names and lines (requirements.md §7, §8.7 level 3):
##   - macOS: <library>.dSYM, with the library's UUID, so Instruments, lldb
##     and atos find it;
##   - Linux and Android: .build-id/<xx>/<rest>.debug, the layout gdb, perf
##     and Android's tools look up by the library's build ID;
##   - Windows: <library>.pdb, which the DLL names (by file name only).
## Every platform also gets functions.json, which `gdnc symbolize` reads:
## the address range of each compiled function, with its .gd file, name and
## first line. Returns the error output of a failed step, or "".
func _link_with_symbols(cc: String, link: PackedStringArray, target: String, config: String, fingerprint: String, out: String, symbols: String, emit_dir: String, obj_dir: String) -> String:
	DirAccess.make_dir_recursive_absolute(symbols)
	# build_library() (bridge/src/gdnc_toolchain.cpp) builds into <library>.new.
	var name := out.get_file().trim_suffix(".new")
	var release := config == "template_release"
	var table := []  # The unstripped link's function symbols (_symbol_table()).
	var debug_file := ""  # The debug info, relative to `symbols`.
	var failure := ""
	if _is_mach_o(target):
		# Linked with every symbol and stab, which dsymutil needs, then
		# stripped in place: strip keeps the UUID, so the dSYM matches the
		# shipped file. _build() made sure the tools are there.
		_remove_flag(link, "-Wl,-x")
		_remove_flag(link, "-Wl,-S")
		link.append_array(["-o", out])
		failure = _link(cc, link, obj_dir)
		if failure.is_empty():
			table = _symbol_table(out)
			debug_file = "%s.dSYM/Contents/Resources/DWARF/%s" % [name, name]
			failure = _execute("dsymutil", [out, "-o", symbols.path_join(name + ".dSYM")])
			# dsymutil names the DWARF file after its input, <library>.new.
			var dwarf := symbols.path_join(debug_file).get_base_dir().path_join(out.get_file())
			if failure.is_empty() and dwarf != symbols.path_join(debug_file):
				DirAccess.rename_absolute(dwarf, symbols.path_join(debug_file))
		if failure.is_empty():
			failure = _execute("strip", ["-x", "-S", out] if release else ["-S", out])
		if failure.is_empty() and release:
			failure = _blank_local_names(out)
		if failure.is_empty():
			failure = _execute("codesign", ["--force", "-s", "-", out])  # strip invalidates the signature.
	elif target.get_slice("-", 0) in ["linux", "android"]:
		# zig cannot split ELF debug info, so link twice with one build ID:
		# once with everything, as the debug file, once as the shipped library.
		var build_id := "\n".join(link).sha1_text()
		debug_file = ".build-id/%s/%s.debug" % [build_id.substr(0, 2), build_id.substr(2)]
		DirAccess.make_dir_recursive_absolute(symbols.path_join(debug_file).get_base_dir())
		var full := PackedStringArray(link)
		_remove_flag(full, "-s")
		full.append_array(["-Wl,--build-id=0x" + build_id, "-o", symbols.path_join(debug_file)])
		failure = _link(cc, full, obj_dir)
		if failure.is_empty():
			table = _symbol_table(symbols.path_join(debug_file))
			link.append_array(["-Wl,--build-id=0x" + build_id, "-o", out])
			if not release:
				link.append("-Wl,--strip-debug")
			failure = _link(cc, link, obj_dir)
	else:
		# lld-link's _LINK_ variable (WINDOWS_LINK, set by _build()) adds:
		# /DEBUG:SYMTAB, a COFF symbol table at the end of the DLL, read
		# below and then cut off; /PDBALTPATH, which keeps this machine's path
		# out of the DLL: it names the .pdb by file name only, the name zig
		# gives it (the -o path with .pdb for its extension), kept when it moves.
		var pdb := out.get_basename() + ".pdb"
		debug_file = pdb.get_file()
		OS.set_environment("_LINK_", WINDOWS_LINK + " /DEBUG:SYMTAB /PDBALTPATH:%_PDB%")
		_remove_flag(link, "-s")
		link.append_array(["-g", "-o", out])
		failure = _link(cc, link, obj_dir)
		if failure.is_empty():
			table = _symbol_table(out)
			DirAccess.remove_absolute(symbols.path_join(debug_file))
			if DirAccess.rename_absolute(pdb, symbols.path_join(debug_file)) != OK:
				failure = "cannot move %s to %s" % [pdb, symbols]
		if failure.is_empty() and release:
			failure = _drop_coff_symbols(out)
	if not failure.is_empty():
		return failure
	if table.is_empty():
		return "no symbols found in the unstripped link of " + name
	return _write_functions(symbols, table, emit_dir, {
		"library": name,
		"target": target,
		"config": config,
		"fingerprint": fingerprint,
		"id": _library_id(out),
		"debug_file": debug_file,
	})


## Runs `program` once per argument list in `jobs`, one at a time per
## processor but one, at low priority where the system allows, so an
## export leaves the editor and the rest of the machine responsive while
## it compiles (requirements.md, export). Returns the output of the first
## failure, or "".
func _run_parallel(program: String, jobs: Array[PackedStringArray]) -> String:
	for runner: String in LOW_PRIORITY:
		if not FileAccess.file_exists(runner):
			continue
		var lowered: Array[PackedStringArray] = []
		for job in jobs:
			var args := PackedStringArray(LOW_PRIORITY[runner])
			args.append(program)
			args.append_array(job)
			lowered.append(args)
		jobs = lowered
		program = runner
		break
	var state := { "next": 0, "failure": "" }
	var mutex := Mutex.new()
	var worker := func() -> void:
		while true:
			mutex.lock()
			var index: int = state["next"]
			state["next"] = index + 1
			var stop: bool = index >= jobs.size() or not str(state["failure"]).is_empty()
			if not stop and _stopped():
				state["failure"] = "stopped"
				stop = true
			mutex.unlock()
			if stop:
				return
			var output: Array = []
			if OS.execute(program, jobs[index], output, true) != 0:
				mutex.lock()
				if str(state["failure"]).is_empty():
					state["failure"] = "".join(output)
				mutex.unlock()
	var threads: Array[Thread] = []
	for n in mini(maxi(OS.get_processor_count() - 1, 1), maxi(jobs.size(), 1)):
		var thread := Thread.new()
		thread.start(worker)
		threads.append(thread)
	for thread in threads:
		thread.wait_to_finish()
	return str(state["failure"])


## The generated headers `file` includes, directly or through other generated
## headers, sorted: `texts` holds every generated file's text by name.
func _generated_includes(file: String, texts: Dictionary) -> PackedStringArray:
	var found := PackedStringArray()
	var pending := [file]
	while not pending.is_empty():
		var text: String = texts.get(pending.pop_back(), "")
		var at := text.find(GENERATED_INCLUDE)
		while at != -1:
			var start := at + GENERATED_INCLUDE.length() - "script_".length()
			var header := text.substr(start, text.find("\"", start) - start)
			if not found.has(header):
				found.append(header)
				pending.append(header)
			at = text.find(GENERATED_INCLUDE, start)
	found.sort()
	return found


## Deletes the files directly in `dir` (creating it if needed).
func _remove_files(dir: String) -> void:
	DirAccess.make_dir_recursive_absolute(dir)
	for file: String in DirAccess.get_files_at(dir):
		DirAccess.remove_absolute(dir.path_join(file))


## The fingerprint of a build given none: from its key `hex`, or from zeros
## if `hex` is empty (key_fingerprint() in bridge/src/class_info.h).
func _key_fingerprint(hex: String) -> String:
	return (hex if not hex.is_empty() else "00".repeat(32)).sha256_text().substr(0, 8)


## Writes build_key.cpp into `dir`: the build's `fingerprint` and the
## module's per-build key from `hex` (64 hex digits), or zeros if `hex` is
## empty.
func _write_build_key(dir: String, hex: String, fingerprint: String) -> int:
	var key := hex.hex_decode() if not hex.is_empty() else PackedByteArray()
	key.resize(32)
	var bytes := PackedStringArray()
	for byte in key:
		bytes.append("0x%02x" % byte)
	var file := FileAccess.open(dir.path_join("build_key.cpp"), FileAccess.WRITE)
	if file == null:
		printerr("gdnc: cannot write build_key.cpp in %s" % dir)
		return 1
	file.store_string("// Generated by gdnc: this build's key (requirements.md section 7.1,\n"
			+ "// bridge/src/class_info.h). Do not edit.\n\n"
			+ "extern const unsigned char gdnc_build_key[32];\n"
			+ "const unsigned char gdnc_build_key[32] = { %s };\n" % ", ".join(bytes)
			+ "extern const char gdnc_build_fingerprint[9];\n"
			+ "const char gdnc_build_fingerprint[9] = \"%s\";\n" % fingerprint)
	return 0


## The function symbols of the library or debug file at `path`, as
## [start, size, name] with start relative to the library's load address
## (Mach-O and ELF virtual address, PE RVA) and size 0 where the format has
## none. Reads Mach-O (64-bit) nlist tables, ELF .symtab (32- and 64-bit)
## and PE COFF tables; returns [] for anything else. zig's linkers write no link map,
## so this is where functions.json gets its addresses.
func _symbol_table(path: String) -> Array:
	var data := FileAccess.get_file_as_bytes(path)
	if data.size() < 64:
		return []
	if data.decode_u32(0) == 0xfeedfacf:
		return _macho_symbols(data)
	if data.slice(0, 4) == PackedByteArray([0x7f, 0x45, 0x4c, 0x46]):
		return _elf_symbols(data)
	if data.slice(0, 2) == PackedByteArray([0x4d, 0x5a]):
		return _coff_symbols(data)
	return []


## The NUL-terminated string at `offset` of `data`.
func _c_string(data: PackedByteArray, offset: int) -> String:
	var end := data.find(0, offset)
	return data.slice(offset, end if end >= 0 else data.size()).get_string_from_utf8()


## Mach-O: defined, non-debug symbols in the __TEXT,__text section
## (<mach-o/loader.h>, <mach-o/nlist.h>).
func _macho_symbols(data: PackedByteArray) -> Array:
	var sections: Array[String] = [""]  # Section numbers count from 1.
	var symtab := -1
	var offset := 32
	for n in data.decode_u32(16):
		var command := data.decode_u32(offset)
		if command == 0x19:  # LC_SEGMENT_64
			for s in data.decode_u32(offset + 64):
				var section := offset + 72 + 80 * s
				sections.append(data.slice(section + 16, section + 32).get_string_from_ascii() + "," + data.slice(section, section + 16).get_string_from_ascii())
		elif command == 0x2:  # LC_SYMTAB
			symtab = offset
		offset += data.decode_u32(offset + 4)
	if symtab < 0:
		return []
	var symbols := []
	var strings := data.decode_u32(symtab + 16)
	for n in data.decode_u32(symtab + 12):
		var entry := data.decode_u32(symtab + 8) + 16 * n
		var type := data[entry + 4]
		var section := data[entry + 5]
		# N_SECT and not a stab; in __TEXT,__text.
		if type & 0xe0 == 0 and type & 0x0e == 0x0e and section < sections.size() and sections[section] == "__TEXT,__text":
			symbols.append([data.decode_u64(entry + 8), 0, _c_string(data, strings + data.decode_u32(entry))])
	return symbols


## ELF: STT_FUNC symbols of .symtab (<elf.h>), of a 32- or 64-bit file.
func _elf_symbols(data: PackedByteArray) -> Array:
	var elf := _ElfLayout.new(data)
	var symbols := []
	for s in elf.section_count:
		var header := elf.section_header(s)
		if data.decode_u32(header + 4) != 2:  # SHT_SYMTAB
			continue
		var strings := elf.section_offset(elf.section_header(data.decode_u32(header + elf.word * 4 + 8)))
		var table := elf.section_offset(header)
		var symbol_size := 24 if elf.word == 8 else 16
		for entry in range(table, table + elf.section_size(header), symbol_size):
			# Elf64_Sym: name, info, other, shndx, value, size;
			# Elf32_Sym: name, value, size, info, other, shndx.
			var info := data[entry + (4 if elf.word == 8 else 12)]
			var section := data.decode_u16(entry + (6 if elf.word == 8 else 14))
			if info & 0xf == 2 and section != 0:  # STT_FUNC, defined
				var value := elf.read_word(entry + (8 if elf.word == 8 else 4))
				var size := elf.read_word(entry + (16 if elf.word == 8 else 8))
				if elf.machine == 40:  # EM_ARM: bit 0 marks Thumb code, not an address.
					value &= ~1
				symbols.append([value, size, _c_string(data, strings + data.decode_u32(entry))])
	return symbols


## Reads the parts of an ELF header that differ between 32- and 64-bit files.
class _ElfLayout:
	var data: PackedByteArray
	var word: int  # 4 or 8: the size of addresses and offsets.
	var machine: int
	var section_count: int
	var _headers: int
	var _header_size: int

	func _init(p_data: PackedByteArray) -> void:
		data = p_data
		word = 8 if data[4] == 2 else 4  # EI_CLASS: ELFCLASS64 or ELFCLASS32.
		machine = data.decode_u16(0x12)
		_headers = read_word(0x28 if word == 8 else 0x20)  # e_shoff
		_header_size = data.decode_u16(0x3a if word == 8 else 0x2e)
		section_count = data.decode_u16(0x3c if word == 8 else 0x30)

	func read_word(offset: int) -> int:
		return data.decode_u64(offset) if word == 8 else data.decode_u32(offset)

	func section_header(index: int) -> int:
		return _headers + _header_size * index

	## sh_offset and sh_size; sh_link follows them at offset 4 * word + 8.
	func section_offset(header: int) -> int:
		return read_word(header + (24 if word == 8 else 16))

	func section_size(header: int) -> int:
		return read_word(header + (32 if word == 8 else 20))


## PE: function symbols of the COFF symbol table (lld-link /DEBUG:SYMTAB),
## at their RVA (the PE/COFF specification, "COFF Symbol Table").
func _coff_symbols(data: PackedByteArray) -> Array:
	var pe := data.decode_u32(0x3c)
	var table := data.decode_u32(pe + 12)
	var count := data.decode_u32(pe + 16)
	var section_table := pe + 24 + data.decode_u16(pe + 20)
	var strings := table + 18 * count
	var symbols := []
	var n := 0
	while n < count:
		var entry := table + 18 * n
		var section := data.decode_s16(entry + 12)
		if data.decode_u16(entry + 14) == 0x20 and section > 0:  # A function, defined in a section.
			var name := _c_string(data, strings + data.decode_u32(entry + 4)) if data.decode_u32(entry) == 0 else data.slice(entry, entry + 8).get_string_from_ascii()
			var section_rva := data.decode_u32(section_table + 40 * (section - 1) + 12)
			symbols.append([section_rva + data.decode_u32(entry + 8), 0, name])
		n += 1 + data[entry + 17]  # Skip the auxiliary records.
	return symbols


## Cuts the COFF symbol table off the end of the DLL at `path`, so it ships
## without names; nothing else in the file changes, so its .pdb still
## matches. Returns an error, or "".
func _drop_coff_symbols(path: String) -> String:
	var data := FileAccess.get_file_as_bytes(path)
	var pe := data.decode_u32(0x3c)
	var table := data.decode_u32(pe + 12)
	if table == 0:
		return ""
	data.encode_u32(pe + 12, 0)  # PointerToSymbolTable
	data.encode_u32(pe + 16, 0)  # NumberOfSymbols
	return _write_library(path, data.slice(0, table))


## Mach-O: removes the names of the local symbols `strip -x` keeps (private
## externs that zig's linker reaches through the GOT, which strip may not
## drop), so no compiled function's name ships. Each points to an empty
## string, and its name's bytes are zeroed where no other symbol uses them.
## Returns an error, or "".
func _blank_local_names(path: String) -> String:
	var data := FileAccess.get_file_as_bytes(path)
	var offset := 32
	var symtab := -1
	for n in data.decode_u32(16):
		if data.decode_u32(offset) == 0x2:  # LC_SYMTAB
			symtab = offset
		offset += data.decode_u32(offset + 4)
	if symtab < 0:
		return ""
	var symbols := data.decode_u32(symtab + 8)
	var strings := data.decode_u32(symtab + 16)
	var empty := data.find(0, strings) - strings
	var kept := {}  # String table offsets of names that stay.
	var blanked := []
	for n in data.decode_u32(symtab + 12):
		var entry := symbols + 16 * n
		var name := data.decode_u32(entry)
		if data[entry + 4] & 0x01 == 0 and name != 0:  # Not N_EXT: local.
			blanked.append(name)
			data.encode_u32(entry, empty)
		else:
			kept[name] = true
	for name: int in blanked:
		var start: int = strings + name
		var end := data.find(0, start)
		# Linkers share string tails ("_x" is the end of "__x"), so a
		# remaining name may start inside this one (zero only up to it) or
		# contain it (zero nothing).
		for other: int in kept:
			var other_start: int = strings + other
			if other_start <= start and data.find(0, other_start) >= start:
				end = start
			elif other_start > start and other_start < end:
				end = other_start
		for i in range(start, end):
			data[i] = 0
	return _write_library(path, data)


## Writes the library `path` anew; returns an error, or "". A full disk cuts
## a file short without an error: a library cut short would ship.
func _write_library(path: String, data: PackedByteArray) -> String:
	var file := FileAccess.open(path, FileAccess.WRITE)
	if file == null:
		return "cannot write " + path
	file.store_buffer(data)
	file.close()
	return "" if FileAccess.get_file_as_bytes(path).size() == data.size() else "cannot write " + path


## The compiled functions of the generated C++ in `emit_dir`, by script and
## function index ("<script>:<function>"), as {source, function, line}; and
## "<script>" alone for the script's other code. Taken from the
## DebugFunction each function is defined with (gdnc_emitter.cpp,
## debug_function()), whose line is the function's first line with code.
func _compiled_functions(emit_dir: String) -> Dictionary:
	var path_pattern := RegEx.create_from_string('SCRIPT_PATH = ("(?:[^"\\\\]|\\\\.)*");')
	var function_pattern := RegEx.create_from_string('DebugFunction debug_fn(\\d+)\\w*\\(("(?:[^"\\\\]|\\\\.)*"), SCRIPT_PATH, (\\d+)\\);')
	var functions := {}
	for file: String in DirAccess.get_files_at(emit_dir):
		if not file.begins_with("script_") or file.get_extension() != "cpp":
			continue
		var script := file.trim_prefix("script_").get_basename()
		var text := FileAccess.get_file_as_string(emit_dir.path_join(file))
		var path := path_pattern.search(text)
		if path == null:
			continue
		var source := _c_literal(path.get_string(1))
		functions[script] = { "source": source, "function": "", "line": 0 }
		for found in function_pattern.search_all(text):
			functions[script + ":" + found.get_string(1)] = { "source": source, "function": _c_literal(found.get_string(2)), "line": found.get_string(3).to_int() }
	return functions


## The text of a C string literal written by the emitter's c_string():
## printable ASCII, and octal escapes for every other byte.
func _c_literal(literal: String) -> String:
	var bytes := PackedByteArray()
	var i := 1
	while i < literal.length() - 1:
		if literal[i] == "\\":
			var digits := literal.substr(i + 1, 3)
			bytes.append(((digits.unicode_at(0) - 48) << 6) | ((digits.unicode_at(1) - 48) << 3) | (digits.unicode_at(2) - 48))
			i += 4
		else:
			bytes.append(literal.unicode_at(i))
			i += 1
	return bytes.get_string_from_utf8()


## The script and function index a mangled C++ symbol belongs to, as
## "<script>:<function>" for a compiled function (fn<k>_..., or its
## coroutine's Frame<k>), "<script>" for other code of the script, or "".
## Itanium mangling writes each name as <length><identifier>, e.g.
## _ZN13gdnc_script_416fn1_describe_allE...
func _function_key(symbol: String) -> String:
	var at := symbol.find("gdnc_script_")
	if at < 0:
		return ""
	var digits := at
	while digits > 0 and symbol.unicode_at(digits - 1) >= 48 and symbol.unicode_at(digits - 1) <= 57:
		digits -= 1
	var length := symbol.substr(digits, at - digits).to_int()
	var script := symbol.substr(at + 12, length - 12)
	if length <= 12 or not script.is_valid_int():
		return ""
	var function := RegEx.create_from_string("^\\d+(?:fn|Frame)(\\d+)").search(symbol.substr(at + length))
	return script + ":" + function.get_string(1) if function != null else script


## Writes functions.json into `symbols`: `info` (the library, its target,
## config, build fingerprint, SHA-256 and debug file), and the address
## range of every symbol of compiled code in `table` (_symbol_table()) with
## the function it belongs to. Returns an error, or "".
func _write_functions(symbols: String, table: Array, emit_dir: String, info: Dictionary) -> String:
	var compiled := _compiled_functions(emit_dir)
	table.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0])
	var functions := []
	for n in table.size():
		var symbol: String = table[n][2]
		var key := _function_key(symbol)
		if key.is_empty() or not compiled.has(key.get_slice(":", 0)):
			continue
		var start: int = table[n][0]
		var size: int = table[n][1]
		var end: int = start + size
		if table[n][1] == 0:
			# No sizes in Mach-O and COFF: a function ends where the next
			# symbol starts (shortcut: the last one gets 64 KiB).
			end = start + 0x10000
			for later in range(n + 1, table.size()):
				if table[later][0] > start:
					end = table[later][0]
					break
		var found: Dictionary = compiled.get(key, compiled[key.get_slice(":", 0)])
		var entry := found.duplicate()
		entry["start"] = start
		entry["end"] = end
		functions.append(entry)
	info["functions"] = functions
	var file := FileAccess.open(symbols.path_join("functions.json"), FileAccess.WRITE)
	if file == null:
		return "cannot write functions.json in " + symbols
	file.store_string(JSON.stringify(info, "\t") + "\n")
	return ""


## `symbolize`: resolves the GDNC library's frames of a crash log (see the
## usage at the top).
func _symbolize(args: PackedStringArray) -> int:
	var symbols := ""
	var library := ""
	var input := ""
	var i := 0
	while i < args.size():
		if args[i] in ["--symbols", "--library"] and i + 1 < args.size():
			if args[i] == "--symbols":
				symbols = args[i + 1]
			else:
				library = args[i + 1]
			i += 2
		elif args[i].begins_with("--"):
			printerr("gdnc: usage: symbolize [--symbols <dir>] [--library <file>] [<crash.txt>]")
			return 1
		else:
			input = args[i]
			i += 1
	var text := ""
	if input.is_empty():
		var chunk := OS.read_buffer_from_stdin(1 << 16)
		while not chunk.is_empty():
			text += chunk.get_string_from_utf8()
			chunk = OS.read_buffer_from_stdin(1 << 16)
	else:
		text = FileAccess.get_file_as_string(input)
		if text.is_empty():
			printerr("gdnc: cannot read " + input)
			return 1

	if symbols.is_empty():
		symbols = _find_symbols(text, library)
		if symbols.is_empty():
			return 1
	symbols = _slice_symbols(symbols, library)
	var info: Variant = JSON.parse_string(FileAccess.get_file_as_string(symbols.path_join("functions.json")))
	if not info is Dictionary:
		printerr("gdnc: %s has no functions.json" % symbols)
		return 1
	var info_dict: Dictionary = info
	var functions: Array = info_dict["functions"]

	# Godot's crash handlers print "[<n>] <address> (<module>+<offset>) - <symbol>"
	# (platform/*/crash_handler_*.cpp), offsets in hex without 0x. The module
	# is the library's file name, which may hold parentheses ("Game (3D).dll").
	var frame_pattern := RegEx.create_from_string("^\\[(\\d+)\\] \\S+ \\((.+?)\\+(?:0x)?([0-9a-fA-F]+)\\) - ")
	var names := _library_names(symbols, library)
	var lines := text.split("\n")
	var frames := {}  # Line index -> address to look up.
	for n in lines.size():
		var frame := frame_pattern.search(lines[n].strip_edges())
		if frame != null and (frame.get_string(2).begins_with("libgdnc") or names.has(frame.get_string(2))):
			# A return address is just after the call: look up the call.
			frames[n] = maxi(frame.get_string(3).hex_to_int() - 1, 0)
	var exact := _exact_lines(symbols, info_dict, frames.values())
	for n in lines.size():
		if not frames.has(n):
			print(lines[n])
			continue
		var address: int = frames[n]
		var frame_number := lines[n].strip_edges().get_slice("]", 0) + "]"
		var found: Dictionary = {}
		for function: Dictionary in functions:
			var start: int = function["start"]
			var end: int = function["end"]
			if address >= start and address < end:
				found = function
				break
		if found.is_empty():
			print("%s (not compiled GDScript) %s" % [frame_number, lines[n].strip_edges()])
		elif str(found["function"]).is_empty():
			print("%s %s (outside any function)" % [frame_number, found["source"]])
		elif exact.has(address):
			print("%s %s:%d in %s" % [frame_number, found["source"], exact[address], found["function"]])
		else:
			var first_line: int = found["line"]  # JSON numbers parse as floats.
			print("%s %s:%d in %s (the function's first line)" % [frame_number, found["source"], first_line, found["function"]])
	return 0


## The file names other than libgdnc... that the game's GDNC library of the
## symbol files `symbols` may have in a crash log: the name a Windows or Linux
## export shipped it under (its export record's `library=`, in `symbols` or
## the build folder above a slice's), and that of `library` if given.
func _library_names(symbols: String, library: String) -> PackedStringArray:
	var names := PackedStringArray()
	if not library.is_empty():
		names.append(library.get_file())
	for folder: String in [symbols, symbols.get_base_dir()]:
		for line: String in FileAccess.get_file_as_string(folder.path_join("export.txt")).split("\n", false):
			if line.begins_with("library="):
				names.append(line.trim_prefix("library=").strip_edges())
				return names
	return names


## The symbol directory for a crash log `text`: by the build's fingerprint
## it prints, by the _library_id() of `library`, or the newest one, with a
## warning.
## Prints an error and returns "" if there is none.
func _find_symbols(text: String, library: String) -> String:
	var store_root := ProjectSettings.globalize_path("res://.godot/gdnc/symbols")
	var stores := DirAccess.get_directories_at(store_root)
	if stores.is_empty():
		printerr("gdnc: no symbol files in %s; give --symbols <dir>" % store_root)
		return ""
	var fingerprint := RegEx.create_from_string("GDNC: build key ([0-9a-f]{8})").search(text)
	if fingerprint != null:
		if stores.has(fingerprint.get_string(1)):
			return store_root.path_join(fingerprint.get_string(1))
		printerr("gdnc: the log names build %s, whose symbol files are not in %s" % [fingerprint.get_string(1), store_root])
		return ""
	if not library.is_empty():
		var id := _library_id(library)
		for store in stores:
			for folder in _symbol_sets(store_root.path_join(store)):
				if not id.is_empty() and FileAccess.get_file_as_string(folder.path_join("functions.json")).contains('"%s"' % id):
					return store_root.path_join(store)
		printerr("gdnc: no symbol files in %s match %s" % [store_root, library])
		return ""
	var newest := ""
	var newest_time := 0
	for store in stores:
		for folder in _symbol_sets(store_root.path_join(store)):
			var time := FileAccess.get_modified_time(folder.path_join("functions.json"))
			if newest.is_empty() or time > newest_time:
				newest = store
				newest_time = time
	printerr("gdnc: warning: the log names no build; using the newest symbol files (%s). Pass --library <the game's GDNC library> to be sure." % newest)
	return store_root.path_join(newest)


## The folders of one build's symbol files `store`: `store` itself, or for a
## universal or .xcframework build (`build`'s BUNDLES) one per slice,
## named after the slice's target.
func _symbol_sets(store: String) -> PackedStringArray:
	if FileAccess.file_exists(store.path_join("functions.json")):
		return PackedStringArray([store])
	var sets := PackedStringArray()
	for slice in DirAccess.get_directories_at(store):
		if FileAccess.file_exists(store.path_join(slice).path_join("functions.json")):
			sets.append(store.path_join(slice))
	return sets


## The symbol files of `store` (a build's folder) for one library: a
## bundle's slice whose library ID is that of `library`, else its first
## slice, with a warning. A crash log does not say which slice ran.
func _slice_symbols(store: String, library: String) -> String:
	var sets := _symbol_sets(store)
	if sets.size() < 2:
		return store
	var id := _library_id(library) if not library.is_empty() else ""
	for folder in sets:
		if not id.is_empty() and FileAccess.get_file_as_string(folder.path_join("functions.json")).contains('"%s"' % id):
			return folder
	printerr("gdnc: warning: %s holds symbol files for %s; using %s. Give --symbols <one of them> for another." % [store, ", ".join(Array(sets).map(func(folder: String) -> String: return folder.get_file())), sets[0].get_file()])
	return sets[0]


## Exact .gd lines for `addresses`, by address, from the debug info with the
## platform's symbolizer: atos on macOS, iOS and visionOS, addr2line (GNU
## binutils) on Linux and Android. Windows .pdb files need a Windows debugger, so a Windows
## build gets none (the functions' first lines only). Addresses the tools
## place outside a .gd file are left out.
func _exact_lines(symbols: String, info: Dictionary, addresses: Array) -> Dictionary:
	var lines := {}
	if addresses.is_empty() or str(info["target"]).begins_with("windows-"):
		return lines
	var debug_file := symbols.path_join(str(info["debug_file"]))
	var hex := PackedStringArray()
	for address: int in addresses:
		hex.append("0x%x" % address)
	var output: Array = []
	# With the frames inlined at each address (-i), innermost first: a line
	# of the script calls the runtime's inline helpers (an engine call's
	# ptrcall_cached()), which the innermost frame alone would name instead.
	var answers := PackedStringArray()
	if _is_mach_o(str(info["target"])):
		if not _has_apple_tools():
			return lines
		var atos := PackedStringArray(["-i", "-o", debug_file, "-l", "0x0"])
		atos.append_array(hex)
		OS.execute("atos", atos, output, true)
		# Each address's frames, then an empty line.
		answers = "".join(output).strip_edges().split("\n\n")
	else:
		var addr2line := PackedStringArray(["-i", "-a", "-e", debug_file])
		addr2line.append_array(hex)
		if OS.execute("addr2line", addr2line, output, true) != 0:
			return lines
		# Each address's frames after the address itself (-a).
		answers = ("\n" + "".join(output).strip_edges()).split("\n0x")
		answers.remove_at(0)
	# atos ends each frame with "(<file>:<line>)", addr2line prints
	# "<file>:<line>"; the first .gd frame is the script's line.
	var location := RegEx.create_from_string("([^\\s(/\\\\]+\\.gd):(\\d+)")
	for n in mini(answers.size(), addresses.size()):
		var found := location.search(answers[n])
		if found != null:
			lines[addresses[n]] = found.get_string(2).to_int()
	return lines


## The ID native tools match a library and its debug info by, in hex: the
## Mach-O LC_UUID, the ELF GNU build ID, or the PE CodeView GUID and age.
## It survives what an export does to the library (macOS re-signs it), so
## `symbolize --library` can find a game's symbol files. "" if there is none.
func _library_id(path: String) -> String:
	var data := FileAccess.get_file_as_bytes(path)
	if data.size() < 64:
		return ""
	if data.decode_u32(0) == 0xfeedfacf:
		var offset := 32
		for n in data.decode_u32(16):
			if data.decode_u32(offset) == 0x1b:  # LC_UUID
				return data.slice(offset + 8, offset + 24).hex_encode()
			offset += data.decode_u32(offset + 4)
	elif data.slice(0, 4) == PackedByteArray([0x7f, 0x45, 0x4c, 0x46]):
		var elf := _ElfLayout.new(data)
		for s in elf.section_count:
			var header := elf.section_header(s)
			var note := elf.section_offset(header)
			# SHT_NOTE holding NT_GNU_BUILD_ID; its name "GNU\0" is 4 bytes.
			if data.decode_u32(header + 4) == 7 and data.decode_u32(note + 8) == 3:
				return data.slice(note + 16, note + 16 + data.decode_u32(note + 4)).hex_encode()
	elif data.slice(0, 2) == PackedByteArray([0x4d, 0x5a]):
		var pe := data.decode_u32(0x3c)
		var sections := pe + 24 + data.decode_u16(pe + 20)
		# The debug directory: data directory 6 of the optional header, whose
		# directories start at 96 in PE32 (magic 0x10b) and 112 in PE32+.
		var directories := 96 if data.decode_u16(pe + 24) == 0x10b else 112
		var debug_rva := data.decode_u32(pe + 24 + directories + 6 * 8)
		for s in data.decode_u16(pe + 6):
			var section := sections + 40 * s
			var rva := data.decode_u32(section + 12)
			if debug_rva >= rva and debug_rva < rva + data.decode_u32(section + 8):
				var entry := data.decode_u32(section + 20) + debug_rva - rva
				var record := data.decode_u32(entry + 24)  # PointerToRawData
				# IMAGE_DEBUG_TYPE_CODEVIEW, an "RSDS" record: GUID and age.
				if data.decode_u32(entry + 12) == 2 and data.slice(record, record + 4).get_string_from_ascii() == "RSDS":
					return data.slice(record + 4, record + 24).hex_encode()
	return ""
