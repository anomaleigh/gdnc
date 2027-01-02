// GDNCCompiler implementation. See gdnc_compiler.h.

#include "gdnc_compiler.h"

#include "gdnc_emitter.h"
#include "gdnc_ir.h"
#include "gdnc_names.h"
#include "gdnc_recorder.h"
#include "gdnc_recursion.h"
#include "gdnc_report.h"
#include "gdnc_self_members.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/core_globals.h"
#include "core/extension/gdextension.h"
#include "core/io/compression.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/pck_packer.h"
#include "core/io/resource.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "core/string/print_string.h"
#include "core/variant/variant_parser.h"
#include "core/version.h"
#include "editor/export/lipo.h"
#include "editor/file_system/editor_file_system.h"

#include "modules/gdscript/gdscript.h"
#include "modules/gdscript/gdscript_analyzer.h"
#include "modules/gdscript/gdscript_cache.h"
#include "modules/gdscript/gdscript_compiler.h"
#include "modules/gdscript/gdscript_parser.h"
#include "modules/gdscript/gdscript_tokenizer.h"

#ifdef WINDOWS_ENABLED
#include "drivers/windows/file_access_windows.h"
using HostFileAccess = FileAccessWindows;
#else
#include "drivers/unix/file_access_unix.h"
using HostFileAccess = FileAccessUnix;
#endif


namespace {

// Installs the recording generator for the lifetime of the scope and always
// removes it again, including on error paths, so a failed compile can never
// leave the engine recording.
class RecordingScope {
public:
	explicit RecordingScope(gdnc::IRSession *p_session) {
		gdnc::GDNCRecordingGenerator::session = p_session;
		GDScriptCompiler::generator_factory = &gdnc::GDNCRecordingGenerator::create;
		GDScriptCompiler::constant_observer = &gdnc::GDNCRecordingGenerator::observe_constant;
		GDScriptCompiler::named_constant_observer = &gdnc::GDNCRecordingGenerator::observe_named_constant;
	}
	~RecordingScope() {
		GDScriptCompiler::named_constant_observer = nullptr;
		GDScriptCompiler::constant_observer = nullptr;
		GDScriptCompiler::generator_factory = nullptr;
		gdnc::GDNCRecordingGenerator::session = nullptr;
	}
};

String format_error(const String &p_path, int p_line, const String &p_message) {
	return vformat("%s:%d: %s", p_path, p_line, p_message);
}

// Runs `p_compile`, which compiles the script `p_path`, and returns the
// first error GDScript::reload() prints for it there (a parse, analysis or
// compile error, which Godot prints as "Parse Error: message" or "Compile
// Error: message" at the error's line), as "path:line: message"; or an
// empty string. Errors printed for the scripts it depends on are theirs.
template <typename Compile>
String first_reload_error(const String &p_path, const Compile &p_compile) {
	struct Capture {
		String path;
		String error;
	} capture{ p_path, String() };
	ErrorHandlerList handler;
	handler.userdata = &capture;
	handler.errfunc = [](void *p_userdata, const char *p_function, const char *p_file, int p_line, const char *p_error, const char *, bool, ErrorHandlerType p_type) {
		Capture &found = *static_cast<Capture *>(p_userdata);
		if (p_type != ERR_HANDLER_SCRIPT || !found.error.is_empty() || strcmp(p_function, "GDScript::reload") != 0 || String::utf8(p_file) != found.path) {
			return;
		}
		String message = String::utf8(p_error);
		for (const char *prefix : { "Parse Error: ", "Compile Error: " }) {
			if (message.begins_with(prefix)) {
				message = message.substr(strlen(prefix));
				break;
			}
		}
		found.error = format_error(found.path, p_line, message);
	};
	add_error_handler(&handler);
	p_compile();
	remove_error_handler(&handler);
	return capture.error;
}

// The error a failed compile of `p_path` reports: GDScript::reload()'s own
// (`p_printed`); should it have printed none for this script, the first
// parse or analysis error of `p_source`, as reload() would print it.
String compile_failure(const String &p_path, const String &p_source, const String &p_printed, Error p_error) {
	if (!p_printed.is_empty()) {
		return p_printed;
	}
	GDScriptParser parser;
	GDScriptAnalyzer analyzer(&parser);
	if (parser.parse(p_source, p_path, false) != OK || analyzer.analyze() != OK) {
		const GDScriptParser::ParserError &error = parser.get_errors().front()->get();
		return format_error(p_path, error.start_line, error.message);
	}
	return format_error(p_path, 0, vformat("compile failed (%s)", error_names[p_error]));
}

// Fills `r_members` from a GDScript member table (instance or static
// variables), sorted by index. `MemberTable` is a HashMap of GDScript's
// private MemberInfo type, whose fields are readable.
template <typename MemberTable>
void describe_members(const GDScript &p_script, const MemberTable &p_table, Vector<gdnc::IRMember> &r_members) {
	r_members.resize(p_table.size());
	for (const auto &member : p_table) {
		gdnc::IRMember &ir_member = r_members.write[member.value.index];
		ir_member.name = member.key;
		ir_member.index = member.value.index;
		ir_member.type = member.value.data_type;
		ir_member.info = member.value.property_info;
		ir_member.exported = member.value.property_info.usage & PROPERTY_USAGE_EDITOR;
		ir_member.setter = member.value.setter;
		ir_member.getter = member.value.getter;
	}
}

// The class header: base type and member variables, sorted by index so the
// text never depends on hash map ordering.
gdnc::IRClass describe_class(const GDScript &p_script, const gdnc::IRSession &p_session) {
	gdnc::IRClass ir_class;
	ir_class.path = p_script.get_fully_qualified_name();
	ir_class.script_path = p_script.get_script_path();
	Ref<Script> base_script = p_script.get_base_script();
	ir_class.base_is_script = base_script.is_valid();
	ir_class.base = ir_class.base_is_script ? gdnc::script_name(base_script.ptr()) : String(p_script.get_instance_base_type());
	ir_class.global_name = p_script.get_global_name();
	ir_class.native_base = p_script.get_instance_base_type();
	ir_class.is_abstract = p_script.is_abstract();
	ir_class.is_tool = p_script.is_tool();
	const ResourceUID::ID uid = p_script.get_path().is_empty() ? ResourceUID::INVALID_ID : ResourceLoader::get_resource_uid(p_script.get_path());
	if (uid != ResourceUID::INVALID_ID) {
		ir_class.uid = ResourceUID::get_singleton()->id_to_text(uid);
	}

	describe_members(p_script, p_script.debug_get_member_indices(), ir_class.members);
	// debug_get_static_variable_indices() is added by compiler/patches/0002.
	describe_members(p_script, p_script.debug_get_static_variable_indices(), ir_class.statics);

	// get_constants() only reads, but is not declared const. In declaration
	// order (HashMap keeps insertion order), which get_script_constant_map()
	// shows.
	HashMap<StringName, Variant> constants;
	const_cast<GDScript &>(p_script).get_constants(&constants);
	const HashMap<StringName, Ref<gdnc::Fold>> *folds = p_session.named_folds.getptr(&p_script);
	for (const KeyValue<StringName, Variant> &constant : constants) {
		const Ref<gdnc::Fold> *fold = folds != nullptr ? folds->getptr(constant.key) : nullptr;
		ir_class.constants.push_back({ constant.key, constant.value, fold != nullptr ? *fold : Ref<gdnc::Fold>() });
	}

	for (const KeyValue<StringName, GDScriptFunction *> &function : p_script.get_member_functions()) {
		ir_class.method_info[function.key] = function.value->get_method_info();
	}

	List<MethodInfo> signals;
	p_script.get_script_signal_list(&signals);
	for (const MethodInfo &signal : signals) {
		ir_class.signals.push_back(signal);
	}
	ir_class.rpc_config = p_script.get_rpc_config();
	return ir_class;
}

// Appends the IR of `p_script` and then of its inner classes (recursively,
// sorted by name so the order never depends on hash map iteration).
// Functions are matched to classes by fully qualified name; functions of
// other scripts, compiled as dependencies, are recorded too and skipped here.
void append_class_text(const GDScript &p_script, const gdnc::IRSession &p_session, String &r_text) {
	gdnc::IRClass ir_class = describe_class(p_script, p_session);
	for (const gdnc::IRFunction &function : p_session.functions) {
		if (function.class_name == ir_class.path) {
			ir_class.functions.push_back(function);
		}
	}
	r_text += gdnc::to_text(ir_class);

	Vector<StringName> names;
	for (const KeyValue<StringName, Ref<GDScript>> &subclass : p_script.get_subclasses()) {
		names.push_back(subclass.key);
	}
	names.sort_custom<StringName::AlphCompare>();
	for (const StringName &name : names) {
		append_class_text(*p_script.get_subclasses()[name].ptr(), p_session, r_text);
	}
}

// The built-in scripts compiled so far ("res://a.tscn::GDScript_x1", a
// GDScript sub-resource of a scene or resource), kept loaded so their source
// stays at hand (script_source()).
HashMap<String, Ref<GDScript>> builtin_scripts;

// Releases them at the end of each GDNCCompiler call, while the engine that
// frees them still runs.
struct BuiltinScriptsScope {
	~BuiltinScriptsScope() { builtin_scripts.clear(); }
};

// A script's source: its .gd file's, or a built-in script's.
String script_source(const String &p_path) {
	const Ref<GDScript> *builtin = builtin_scripts.getptr(p_path);
	return builtin != nullptr ? (*builtin)->get_source_code() : FileAccess::get_file_as_string(p_path);
}

// Compiles a built-in script as its file loads it, recording into
// `r_session`. On failure, sets r_error and returns a null reference.
Ref<GDScript> compile_builtin_script(const String &p_path, gdnc::IRSession &r_session, String &r_error) {
	const String file = p_path.get_slice("::", 0);
	const Ref<Resource> owner = ResourceLoader::load(file);
	Ref<GDScript> script = ResourceCache::get_ref(p_path);
	if (owner.is_null() || script.is_null()) {
		r_error = format_error(p_path, 0, "cannot load the built-in script");
		return Ref<GDScript>();
	}
	builtin_scripts[p_path] = script;
	Error err = OK;
	const String printed = first_reload_error(p_path, [&]() {
		RecordingScope recording(&r_session);
		err = script->reload(true);
	});
	if (!r_session.errors.is_empty()) {
		r_error = r_session.errors[0];
		return Ref<GDScript>();
	}
	if (err != OK) {
		r_error = compile_failure(p_path, script->get_source_code(), printed, err);
		return Ref<GDScript>();
	}
	return script;
}

// Compiles the script with recording into `r_session`. On failure, sets
// r_error to "path:line: message" and returns a null reference.
Ref<GDScript> compile_script(const String &p_path, gdnc::IRSession &r_session, String &r_error) {
	if (p_path.contains("::")) {
		return compile_builtin_script(p_path, r_session, r_error);
	}
	Error err;
	const String source = FileAccess::get_file_as_string(p_path, &err);
	if (err != OK) {
		r_error = format_error(p_path, 0, "cannot read file");
		return Ref<GDScript>();
	}

	// Compile through GDScriptCache, exactly as the engine loads a script, so
	// the cache ends up in the same state as after a normal load and later
	// scripts that depend on this one compile as they would in Godot.
	// (Compiling a separate uncached copy left a null or uncompiled entry
	// marked as "full" in the cache, which broke later dependents.)
	// `p_update_from_disk` forces a fresh compile even if the script is
	// already cached, so its code generation is always recorded.
	Ref<GDScript> script;
	const String printed = first_reload_error(p_path, [&]() {
		RecordingScope recording(&r_session);
		script = GDScriptCache::get_full_script(p_path, err, String(), true);
	});
	if (!r_session.errors.is_empty()) {
		r_error = r_session.errors[0];
		return Ref<GDScript>();
	}
	if (script.is_null() || err != OK) {
		r_error = compile_failure(p_path, source, printed, err);
		return Ref<GDScript>();
	}
	return script;
}

// Compiles the script with recording and returns its IR text. On failure,
// sets r_error to "path:line: message" and returns an empty string.
String compile_and_record(const String &p_path, String &r_error) {
	gdnc::IRSession session;
	Ref<GDScript> script = compile_script(p_path, session, r_error);
	if (script.is_null()) {
		return String();
	}
	String text;
	append_class_text(*script.ptr(), session, text);
	return text;
}

// Describes `p_script` (with its functions from `p_session`), then its inner
// classes, recursively, appending each to `r_classes`. Returns false, with
// r_error set, on a construct the emitter cannot take.
bool describe_for_emit(const GDScript &p_script, const gdnc::IRSession &p_session, Vector<gdnc::IRClass> &r_classes, String &r_error) {
	gdnc::IRClass ir_class = describe_class(p_script, p_session);
	ir_class.is_inner = !r_classes.is_empty();
	for (const gdnc::IRFunction &function : p_session.functions) {
		if (function.class_name == ir_class.path) {
			ir_class.functions.push_back(function);
		}
	}
	// GDScript keeps inner classes in declaration order, the order
	// GDScript::_static_init() initialises them in.
	for (const KeyValue<StringName, Ref<GDScript>> &inner : p_script.get_subclasses()) {
		ir_class.inner_classes.push_back(inner.value->get_fully_qualified_name());
	}
	r_classes.push_back(ir_class);
	for (const KeyValue<StringName, Ref<GDScript>> &inner : p_script.get_subclasses()) {
		if (!describe_for_emit(*inner.value.ptr(), p_session, r_classes, r_error)) {
			return false;
		}
	}
	return true;
}

// Compiles the script and describes it, then its inner classes, for the
// emitter (gdnc_emitter.h): pass 1 of emit_cpp(). On failure, sets r_error to
// "path:line: message" and returns false.
bool compile_for_emit(const String &p_path, Vector<gdnc::IRClass> &r_classes, String &r_error) {
	gdnc::IRSession session;
	Ref<GDScript> script = compile_script(p_path, session, r_error);
	if (script.is_null()) {
		return false;
	}
	// A rest parameter (`...args`) is not a parameter in the IR but the
	// function's first local, which the compiler adds before the body's
	// (GDScriptCompiler::_parse_function()). Whether there is one is only
	// known from the compiled function, for methods and lambdas alike.
	for (const KeyValue<const void *, int> &compiled : session.function_ids) {
		gdnc::IRFunction &function = session.functions.write[compiled.value];
		if (static_cast<const GDScriptFunction *>(compiled.key)->is_vararg()) {
			if (function.locals.is_empty()) {
				r_error = format_error(p_path, function.initial_line, vformat("gdnc: unsupported rest parameter in function '%s' (its local was not recorded)", function.name));
				return false;
			}
			function.rest_slot = function.locals[0].slot;
		}
	}
	return describe_for_emit(*script.ptr(), session, r_classes, r_error);
}

} // namespace

// The project's file access (FileAccess::ACCESS_RESOURCES), with the files
// an export leaves out missing (GDNCCompiler::leave_out()). Every read of a
// res:// path comes here: a script's source, a scene, an import file.
class FileAccessLeavingOut : public HostFileAccess {
public:
	static inline HashSet<String> left_out;

	static void install() {
		make_default<FileAccessLeavingOut>(ACCESS_RESOURCES);
	}

	Error open_internal(const String &p_path, int p_mode_flags) override {
		return left_out.has(p_path) ? ERR_FILE_NOT_FOUND : HostFileAccess::open_internal(p_path, p_mode_flags);
	}

	bool file_exists(const String &p_path) override {
		return !left_out.has(p_path) && HostFileAccess::file_exists(p_path);
	}
};

void GDNCCompiler::leave_out(const PackedStringArray &p_paths) {
	if (p_paths.is_empty()) {
		return;
	}
	for (const String &path : p_paths) {
		FileAccessLeavingOut::left_out.insert(path);
		FileAccessLeavingOut::left_out.insert(path + ".import");
		// As the export's filtered class list (EditorExportPlatform::_get_filtered_cache()).
		ScriptServer::remove_global_class_by_path(path);
	}
	FileAccessLeavingOut::install();
}

void GDNCCompiler::_bind_methods() {
	ClassDB::bind_method(D_METHOD("version"), &GDNCCompiler::version);
	ClassDB::bind_static_method("GDNCCompiler", D_METHOD("only_compile"), &GDNCCompiler::only_compile);
	ClassDB::bind_method(D_METHOD("leave_out", "paths"), &GDNCCompiler::leave_out);
	ClassDB::bind_static_method("GDNCCompiler", D_METHOD("find_builtin_scripts", "file"), &GDNCCompiler::find_builtin_scripts);
	ClassDB::bind_static_method("GDNCCompiler", D_METHOD("skips_folder", "path"), &GDNCCompiler::skips_folder);
	ClassDB::bind_static_method("GDNCCompiler", D_METHOD("exit_with_parent", "pid"), &GDNCCompiler::exit_with_parent);
	ClassDB::bind_static_method("GDNCCompiler", D_METHOD("ignore_warnings"), &GDNCCompiler::ignore_warnings);
	ClassDB::bind_static_method("GDNCCompiler", D_METHOD("write_fat", "out", "slices"), &GDNCCompiler::write_fat);
	ClassDB::bind_method(D_METHOD("dump_ir", "path"), &GDNCCompiler::dump_ir);
	ClassDB::bind_method(D_METHOD("get_last_error"), &GDNCCompiler::get_last_error);
	ClassDB::bind_method(D_METHOD("emit_cpp", "paths", "out_dir", "line_map", "strict", "strip_names"), &GDNCCompiler::emit_cpp, DEFVAL(false), DEFVAL(false), DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("names_report", "paths", "options"), &GDNCCompiler::names_report, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("report", "paths"), &GDNCCompiler::report);
}

// Release templates are built without DEBUG_ENABLED, where
// GDScriptParser::push_warning() and the warning levels do not exist.
// update_project_settings() applies the setting now: Godot's own call
// (settings_changed) comes a frame later.
void GDNCCompiler::ignore_warnings() {
	ProjectSettings::get_singleton()->set_setting("debug/gdscript/warnings/enable", false);
	GDScriptParser::update_project_settings();
}

bool GDNCCompiler::skips_folder(const String &p_path) {
	return EditorFileSystem::_should_skip_directory(p_path);
}

String GDNCCompiler::write_fat(const String &p_out, const PackedStringArray &p_slices) {
	Vector<String> files;
	for (const String &slice : p_slices) {
		files.push_back(slice);
	}
	return LipO::create_file(p_out, files) ? String() : String("LipO could not combine the slices");
}

namespace {

// A built-in GDScript in a scene or resource's text: the range of its
// section's header, and that of its source property.
struct BuiltinScript {
	String id;
	int from = 0;
	int to = 0;
	int source_from = -1;
	int source_to = -1;
};

// The position after what starts at `p_at` in text VariantParser reads, when
// that is a string or a comment; otherwise `p_at`.
int skip_string_or_comment(const String &p_text, int p_at) {
	const int length = p_text.length();
	if (p_text[p_at] == '"') {
		// Up to its closing quote (\" and \\ are escaped).
		for (p_at++; p_at < length && p_text[p_at] != '"'; p_at += p_text[p_at] == '\\' ? 2 : 1) {
		}
		return MIN(p_at + 1, length);
	}
	if (p_text[p_at] == ';') {
		const int end = p_text.find_char('\n', p_at);
		return end < 0 ? length : end;
	}
	return p_at;
}

// The built-in GDScripts of the text scene or resource `p_text`, however its
// headers are written: Godot's saver puts the type first and an ID in
// quotes, but its loader takes any order, spacing and number IDs, as tools,
// hand edits and older formats write them. Not one without a source, as the
// editor can leave behind: Godot never compiles it and gives it to no object,
// so it stays as it is, here and in an export (GDNCExportPlugin::stand_in()).
Vector<BuiltinScript> builtin_scripts_in(const String &p_text) {
	Vector<BuiltinScript> scripts;
	if (!p_text.contains("\"GDScript\"")) {
		return scripts;
	}
	const int length = p_text.length();
	bool in_script = false; // In the section of the last of `scripts`.
	for (int at = 0; at < length;) {
		const int skipped = skip_string_or_comment(p_text, at);
		if (skipped > at || is_whitespace(p_text[at])) {
			at = MAX(skipped, at + 1);
			continue;
		}
		// A section's header, or a property: its name, then a value, which
		// ends at a line's end outside brackets.
		const int from = at;
		const bool header = p_text[at] == '[';
		int depth = 0;
		for (; at < length; at++) {
			const int end = skip_string_or_comment(p_text, at);
			if (end > at) {
				at = end - 1;
				continue;
			}
			const char32_t c = p_text[at];
			if (c == '[' || c == '(' || c == '{') {
				depth++;
			} else if (c == ']' || c == ')' || c == '}') {
				depth--;
				if (header && depth == 0) {
					at++;
					break;
				}
			} else if (c == '\n' && depth <= 0) {
				break;
			}
		}
		at = MIN(at, length);
		if (header && !p_text.substr(from + 1, at - from).strip_edges().begins_with("sub_resource")) {
			// Not parsed: the parser would load a node's instance=ExtResource("2") from the path "2".
			in_script = false;
			continue;
		}
		if (!header) {
			const int equals = p_text.find_char('=', from);
			if (in_script && equals >= 0 && equals < at && p_text.substr(from, equals - from).strip_edges() == "script/source") {
				scripts.write[scripts.size() - 1].source_from = from;
				scripts.write[scripts.size() - 1].source_to = at;
			}
			continue;
		}
		VariantParser::StreamString stream;
		stream.s = p_text.substr(from, at - from);
		VariantParser::Tag tag;
		String error;
		int line = 1;
		in_script = VariantParser::parse_tag(&stream, line, error, tag) == OK && tag.name == "sub_resource" && tag.fields.has("type") && tag.fields.has("id") && String(tag.fields["type"]) == "GDScript";
		if (in_script) {
			BuiltinScript script;
			script.id = tag.fields["id"];
			script.from = from;
			script.to = at;
			scripts.push_back(script);
		}
	}
	for (int i = scripts.size() - 1; i >= 0; i--) {
		if (scripts[i].source_from < 0) {
			scripts.remove_at(i);
		}
	}
	return scripts;
}

} // namespace

PackedStringArray GDNCCompiler::find_builtin_scripts(const String &p_file) {
	PackedStringArray paths;
	// In any case, as Godot's loaders read extensions.
	const String extension = p_file.get_extension().to_lower();
	if (extension == "tscn" || extension == "tres") {
		const Vector<uint8_t> data = FileAccess::get_file_as_bytes(p_file);
		// Read, not loaded: loading would compile every built-in script, and fill
		// the resource cache, before leave_out() hides the files an export
		// leaves out.
		const String text = String::utf8((const char *)data.ptr(), data.size());
		for (const BuiltinScript &script : builtin_scripts_in(text)) {
			paths.push_back(p_file + "::" + script.id);
		}
	} else {
		// Only a file with a GDScript sub-resource is loaded, to find its
		// scripts: Godot lists a binary file's sub-resource classes from its
		// header, compressed (the editor's default) or not.
		HashSet<StringName> classes;
		ResourceLoader::get_classes_used(p_file, &classes);
		if (classes.has(SNAME("GDScript"))) {
			const Ref<Resource> owner = ResourceLoader::load(p_file);
			List<Ref<Resource>> cached;
			ResourceCache::get_cached_resources(&cached);
			for (const Ref<Resource> &resource : cached) {
				const GDScript *script = Object::cast_to<GDScript>(resource.ptr());
				if (resource->get_path().begins_with(p_file + "::") && script != nullptr && !script->get_source_code().is_empty()) {
					paths.push_back(resource->get_path());
				}
			}
			paths.sort();
		}
	}
	return paths;
}

String GDNCCompiler::version() const {
	return vformat("gdnc (Godot %s)", GODOT_VERSION_NUMBER "." GODOT_VERSION_STATUS);
}

void GDNCCompiler::only_compile() {
	GDScript::only_compiling = true;
}

String GDNCCompiler::dump_ir(const String &p_path) {
	const BuiltinScriptsScope builtin_scope;
	last_error = String();
	String ir = compile_and_record(p_path, last_error);
	if (!last_error.is_empty()) {
		print_error(last_error);
	}
	return ir;
}

String GDNCCompiler::report(const PackedStringArray &p_paths) {
	const BuiltinScriptsScope builtin_scope;
	PackedStringArray paths = p_paths;
	paths.sort();
	last_error = String();
	String text;
	String summary;
	int total = 0;
	for (const String &path : paths) {
		Vector<gdnc::IRClass> classes;
		String error;
		if (!compile_for_emit(path, classes, error)) {
			text += error + "\n";
			last_error += error + "\n";
			continue;
		}
		int count = 0;
		for (const gdnc::IRClass &ir_class : classes) {
			const Vector<gdnc::ReportFinding> findings = gdnc::dynamic_code(ir_class);
			text += gdnc::format_findings(ir_class, findings);
			count += findings.size();
		}
		total += count;
		summary += vformat("%s: %d %s\n", path, count, count == 1 ? "place with untyped code" : "places with untyped code");
	}
	return text + (text.is_empty() ? "" : "\n") + summary + vformat("total: %d\n", total);
}

namespace {

// The group a name the analyser checks belongs to, if the engine a game
// runs on may lack it: EDITOR_GROUP for the editor's classes and
// singletons, which export templates never register (ClassDB's API_EDITOR
// and API_EDITOR_EXTENSION); the .gdextension path of an add-on's classes
// and singletons (API_EXTENSION), which a platform its library does not
// support lacks; the engine module or renderer of a class some platforms'
// export templates are built without (platform_group()); or an empty string.
const char *const EDITOR_GROUP = "editor";

// The engine's own classes that Godot's export templates lack, on every
// platform (LightmapperRD, the editor's light baker, though ClassDB has it as
// API_CORE) or on some: OpenXR on the web, iOS and visionOS; WebXR on
// visionOS; what needs a RenderingDevice on the web. An engine has all of a
// group or none of it. Compared with the official templates of every
// platform; mirror_check.py watches what decides it (docs/UPGRADING.md).
String platform_group(const StringName &p_class) {
	static const HashSet<StringName> rendering_device = {
		"FramebufferCacheRD", "RDAccelerationStructureGeometry", "RDAccelerationStructureInstance", "RDAttachmentFormat", "RDFramebufferPass",
		"RDHitGroup", "RDPipelineColorBlendState", "RDPipelineColorBlendStateAttachment", "RDPipelineDepthStencilState",
		"RDPipelineMultisampleState", "RDPipelineRasterizationState", "RDPipelineShader", "RDPipelineSpecializationConstant",
		"RDSamplerState", "RDShaderFile", "RDShaderSPIRV", "RDShaderSource", "RDTextureFormat", "RDTextureView", "RDUniform",
		"RDVertexAttribute", "RenderDataRD", "RenderSceneBuffersRD", "RenderSceneDataRD", "RenderingDevice", "Texture2DArrayRD",
		"Texture2DRD", "Texture3DRD", "TextureCubemapArrayRD", "TextureCubemapRD", "TextureLayeredRD", "TextureStreaming",
		"UniformSetCacheRD"
	};
	if (p_class == SNAME("LightmapperRD")) {
		return EDITOR_GROUP;
	}
	if (p_class == SNAME("WebXRInterface")) {
		return "webxr";
	}
	if (String(p_class).begins_with("OpenXR")) {
		return "openxr";
	}
	return rendering_device.has(p_class) ? "rendering_device" : "";
}

String missing_group(const StringName &p_name) {
	StringName class_name = p_name;
	if (!ClassDB::class_exists(class_name)) {
		Object *singleton = Engine::get_singleton()->has_singleton(p_name) ? Engine::get_singleton()->get_singleton_object(p_name) : nullptr;
		if (singleton == nullptr) {
			return String();
		}
		class_name = singleton->get_class_name();
	}
	const ClassDB::APIType api = ClassDB::get_api_type(class_name);
	if (api == ClassDB::API_EDITOR || api == ClassDB::API_EDITOR_EXTENSION) {
		return EDITOR_GROUP;
	}
	const ClassDB::ClassInfo *info = ClassDB::classes.getptr(class_name);
	if (api == ClassDB::API_CORE) {
		return platform_group(class_name);
	}
	if (api != ClassDB::API_EXTENSION || info == nullptr || info->gdextension == nullptr || info->gdextension->library == nullptr) {
		return String();
	}
	return info->gdextension->library->get_path();
}

// What the analysis below hides: the editor's names, and those of the
// other groups in hidden_groups (every group's while it is null); and the hidden
// names it met, with their groups.
const HashSet<String> *hidden_groups = nullptr;
HashMap<StringName, String> *hidden_named = nullptr;

// GDScriptAnalyzer::class_hidden (engine patch 0006).
bool hidden_name(const StringName &p_class) {
	const String group = missing_group(p_class);
	if (group.is_empty() || (group != EDITOR_GROUP && hidden_groups != nullptr && !hidden_groups->has(group))) {
		return false;
	}
	hidden_named->insert(p_class, group);
	return true;
}

// Whether a preload's resource is one a game loads as its script is analysed
// (a script among them is only parsed then).
bool is_preloaded_resource(const Ref<Resource> &p_resource) {
	return p_resource.is_valid() && !Object::cast_to<Script>(p_resource.ptr()) && p_resource->get_path().begins_with("res://");
}

// Forgets every analysis of `p_paths` still held: scripts that name
// themselves, or each other in a circle, hold each other's for good
// (GDScriptParserRef). The next one is made afresh. All are taken first:
// remove_parser() also removes those of the scripts that use it, which
// has_parser() then no longer finds, and only clear() frees a circle.
void drop_analyses(const PackedStringArray &p_paths) {
	Vector<Ref<GDScriptParserRef>> held;
	for (const String &path : p_paths) {
		if (GDScriptCache::has_parser(path)) {
			Error err;
			held.push_back(GDScriptCache::get_parser(path, GDScriptParserRef::EMPTY, err));
		}
	}
	for (const Ref<GDScriptParserRef> &analysis : held) {
		GDScriptCache::remove_parser(analysis->get_path());
	}
	for (const Ref<GDScriptParserRef> &analysis : held) {
		analysis->clear();
	}
}

// Whether the script `p_path` fails GDScript's analysis with the editor's
// names and those of the other groups in `p_groups` (all of them if null)
// missing; `r_named`: the hidden names the analysis met; `r_errors`: each
// error GDScript::reload() prints, as its line, a record separator (\x1e)
// and its message, separated by group separators (\x1d); then a unit
// separator (\x1f) and the resources the analysis preloads before it fails,
// in order, separated likewise.
bool fails_analysis(const String &p_path, const HashSet<String> *p_groups, HashMap<StringName, String> &r_named, String &r_errors) {
	GDScriptParser parser;
	if (parser.parse(script_source(p_path), p_path, false) != OK) {
		return false;
	}
	hidden_groups = p_groups;
	hidden_named = &r_named;
	GDScriptAnalyzer::class_hidden = &hidden_name;
	// The engine's own prints here are of this analysis only.
	ErrorHandlerList quiet;
	quiet.errfunc = [](void *, const char *, const char *, int, const char *, const char *, bool, ErrorHandlerType) {};
	add_error_handler(&quiet);
	static PackedStringArray *preloads = nullptr;
	PackedStringArray preloaded;
	preloads = &preloaded;
	GDScriptAnalyzer::preload_observer = [](const GDScriptParser::PreloadNode *p_preload) {
		if (is_preloaded_resource(p_preload->resource)) {
			preloads->push_back(p_preload->resource->get_path());
		}
	};
	GDScriptAnalyzer analyzer(&parser);
	const Error err = analyzer.analyze();
	remove_error_handler(&quiet);
	GDScriptAnalyzer::preload_observer = nullptr;
	preloads = nullptr;
	GDScriptAnalyzer::class_hidden = nullptr;
	hidden_named = nullptr;
	hidden_groups = nullptr;
	if (err == OK) {
		return false;
	}
	// GDScript::reload() prints every analysis error, in order.
	PackedStringArray errors;
	for (const GDScriptParser::ParserError &error : parser.get_errors()) {
		errors.push_back(itos(error.start_line) + "\x1e" + error.message);
	}
	r_errors = String("\x1d").join(errors) + "\x1f" + String("\x1d").join(preloaded);
	return true;
}

// More groups (add-ons and platform_group()'s) than this named by one script get no entry for each set of
// them missing, only for all of them.
// shortcut: a script naming over 4 groups, some missing where it runs, loads
// as if none were; upgrade if a game ever names that many in one script.
constexpr int MAX_ADDON_SETS = 4;

// How the script `p_path` fails to load in an exported game whose engine
// lacks the editor's classes and some add-ons' or platform_group()'s: GDScript's analyser run as
// there (engine patch 0006), once for each set of those groups it names
// missing (each loads whole or not at all). load_errors entries
// (gdnc_ir.h): "P", the missing names the script names, comma-separated, a
// unit separator (\x1f), then the errors (fails_analysis()); none for a set
// whose analysis passes. fails_to_load_here() takes the entry whose names
// are those missing where the game runs. A script's error counts against
// those that use it only as it is found: after a failure the analyses of
// `p_paths`, every script, are dropped, for the next script to find it too.
Vector<String> template_load_failures(const String &p_path, const PackedStringArray &p_paths) {
	HashMap<StringName, String> named;
	String all_errors;
	if (!fails_analysis(p_path, nullptr, named, all_errors)) {
		return Vector<String>();
	}
	drop_analyses(p_paths);
	if (named.is_empty()) {
		return Vector<String>();
	}
	Vector<String> addons;
	for (const KeyValue<StringName, String> &name : named) {
		if (name.value != EDITOR_GROUP && !addons.has(name.value)) {
			addons.push_back(name.value);
		}
	}
	addons.sort();
	const bool each_set = addons.size() <= MAX_ADDON_SETS;
	const int all = each_set ? (1 << addons.size()) - 1 : 1;
	Vector<String> entries;
	for (int set = 0; set <= all; set++) {
		HashSet<String> hidden;
		for (int i = 0; i < addons.size(); i++) {
			if (each_set ? (set & (1 << i)) != 0 : set == all) {
				hidden.insert(addons[i]);
			}
		}
		PackedStringArray names;
		for (const KeyValue<StringName, String> &name : named) {
			if (name.value == EDITOR_GROUP || hidden.has(name.value)) {
				names.push_back(name.key);
			}
		}
		if (names.is_empty()) {
			continue;
		}
		String errors = all_errors;
		HashMap<StringName, String> met;
		if (set != all && !fails_analysis(p_path, &hidden, met, errors)) {
			continue;
		}
		names.sort();
		entries.push_back("P" + String(",").join(names) + "\x1f" + errors);
	}
	return entries;
}

// What the analysis of a script records (engine patch 0007): the script, and
// where its preloads and dependencies go.
static String recording_path;
static Vector<String> *recording_messages = nullptr;
static Vector<String> *recording_dependencies = nullptr;

// What the engine does analysing the script `p_path` (load_errors and
// dependency_order in gdnc_ir.h) into `r_class`: its errors and warnings,
// as "E" or "W", the error's code, a unit separator and its message, and the
// resources it preloads, as "R" and the path, in order; and the scripts it
// depends on. The scripts it depends on are compiled already, so only its
// own print.
static void record_load(const String &p_path, gdnc::IRClass &r_class) {
	Vector<String> &messages = r_class.load_errors;
	ErrorHandlerList handler;
	handler.userdata = &messages;
	handler.errfunc = [](void *p_userdata, const char *, const char *p_file, int p_line, const char *p_error, const char *p_message, bool, ErrorHandlerType p_type) {
		if (p_type == ERR_HANDLER_ERROR || p_type == ERR_HANDLER_WARNING) {
			// Both parts, as a game's Logger gets them (a log prints the message, or the code without one).
			const String text = String::utf8(p_error) + "\x1f" + String::utf8(p_message != nullptr ? p_message : "");
			// Lower case for an error only debug builds have (a check of MATH_CHECKS), which release builds do not print.
			const bool debug_only = gdnc::is_debug_check(p_file, p_line);
			const String type = p_type == ERR_HANDLER_ERROR ? (debug_only ? "e" : "E") : (debug_only ? "w" : "W");
			static_cast<Vector<String> *>(p_userdata)->push_back(type + text);
		}
	};
	recording_path = p_path;
	recording_messages = &messages;
	recording_dependencies = &r_class.dependency_order;
	GDScriptAnalyzer::preload_observer = [](const GDScriptParser::PreloadNode *p_preload) {
		if (is_preloaded_resource(p_preload->resource)) {
			recording_messages->push_back("R" + p_preload->resource->get_path());
		}
	};
	GDScriptCache::dependency_observer = [](const String &p_owner, const String &p_path) {
		const String path = ResourceUID::ensure_path(p_path);
		if (p_owner == recording_path && !recording_dependencies->has(path)) {
			recording_dependencies->push_back(path);
		}
	};
	GDScriptParser parser;
	add_error_handler(&handler);
	if (parser.parse(script_source(p_path), p_path, false) == OK) {
		GDScriptAnalyzer analyzer(&parser);
		analyzer.analyze();
	}
	remove_error_handler(&handler);
	GDScriptAnalyzer::preload_observer = nullptr;
	GDScriptCache::dependency_observer = nullptr;
	recording_messages = nullptr;
	recording_dependencies = nullptr;
}

// A script's analysis loads what those it uses preload, unless one held from
// before has (drop_analyses()): a base naming the script that extends it. A
// game may load the script first, so those are recorded afresh.
static void record_loads_again(const PackedStringArray &p_paths, Vector<gdnc::IRClass> &r_classes) {
	HashMap<String, int> indices;
	for (int i = 0; i < p_paths.size(); i++) {
		indices[p_paths[i]] = i;
	}
	const auto misses_one = [&](const gdnc::IRClass &p_class) {
		for (const String &used : p_class.dependency_order) {
			const int *index = indices.getptr(used);
			for (const String &entry : index != nullptr ? r_classes[*index].load_errors : Vector<String>()) {
				if (entry.begins_with("R") && !p_class.load_errors.has(entry)) {
					return true;
				}
			}
		}
		return false;
	};
	for (int i = 0; i < p_paths.size(); i++) {
		if (misses_one(r_classes[i])) {
			gdnc::IRClass &script = r_classes.write[i];
			script.load_errors.clear();
			script.dependency_order.clear();
			drop_analyses(p_paths);
			record_load(p_paths[i], script);
		}
	}
}

static bool loads_script(const String &p_path, const String &p_script, const HashMap<String, Vector<String>> &p_loads, HashSet<String> &r_seen) {
	if (p_path == p_script) {
		return true;
	}
	if (r_seen.has(p_path)) {
		return false;
	}
	r_seen.insert(p_path);
	Vector<String> next;
	if (const Vector<String> *loads = p_loads.getptr(p_path)) {
		next = *loads;
	} else {
		List<String> used;
		ResourceLoader::get_dependencies(p_path, &used);
		for (const String &entry : used) {
			// "uid://...::Type::res://path", or the path.
			next.push_back(ResourceUID::ensure_path(entry.get_slice("::", entry.get_slice_count("::") - 1)));
		}
	}
	for (const String &path : next) {
		if (loads_script(path, p_script, p_loads, r_seen)) {
			return true;
		}
	}
	return false;
}

} // namespace

bool gdnc::loads_script(const Project &p_project, const String &p_path, const String &p_script) {
	HashSet<String> seen;
	return ::loads_script(p_path, p_script, p_project.script_loads, seen);
}

namespace {

// The scripts that loading the resource file `p_path` asks for, and the
// resource files, each after those it uses, itself last. `r_seen`: those met,
// as scenes may use each other in a circle.
static void files_of(const String &p_path, Vector<String> &r_files, HashSet<String> &r_seen) {
	if (r_seen.has(p_path)) {
		return;
	}
	r_seen.insert(p_path);
	const String extension = p_path.get_extension().to_lower();
	if (extension != "gd" && extension != "gdc") {
		List<String> used;
		ResourceLoader::get_dependencies(p_path, &used);
		for (const String &entry : used) {
			files_of(ResourceUID::ensure_path(entry.get_slice("::", entry.get_slice_count("::") - 1)), r_files, r_seen);
		}
	}
	r_files.push_back(p_path);
}

// Marks each script's preloads whose loading may load the script itself, such
// as its own scene, or one whose script names its class: "C" for "R", and those
// files that load asks for that may be loading already, scripts and what may
// load the script, for the game to check (load_circle(),
// bridge/src/class_info.cpp). Leaves out the files that use a resource's
// script itself, such as its own .tres: the interpreter loads those before the
// script is compiled, their resources without an instance of it, and the
// compiled script on first use. (A node's script has no instances in a scene
// that loads.)
static void mark_cyclic_preloads(gdnc::Project &r_project, const PackedStringArray &p_paths) {
	Vector<gdnc::IRClass> &r_classes = r_project.classes;
	HashMap<String, Vector<String>> &loads = r_project.script_loads;
	for (int i = 0; i < p_paths.size(); i++) {
		Vector<String> &script_loads = loads[p_paths[i]];
		script_loads = r_classes[i].dependency_order;
		for (const String &entry : r_classes[i].load_errors) {
			if (entry.begins_with("R")) {
				script_loads.push_back(entry.substr(1));
			}
		}
	}
	for (int i = 0; i < p_paths.size(); i++) {
		Vector<String> &entries = r_classes.write[i].load_errors;
		const bool of_nodes = ClassDB::is_parent_class(StringName(r_classes[i].native_base), SNAME("Node"));
		for (int j = entries.size() - 1; j >= 0; j--) {
			String &entry = entries.write[j];
			if (entry.begins_with("R") && gdnc::loads_script(r_project, entry.substr(1), p_paths[i])) {
				Vector<String> files, may_be_loading;
				HashSet<String> seen;
				files_of(entry.substr(1), files, seen);
				if (!of_nodes && files.has(p_paths[i])) {
					entries.remove_at(j);
					continue;
				}
				for (const String &file : files) {
					if (p_paths.has(file) || gdnc::loads_script(r_project, file, p_paths[i])) {
						may_be_loading.push_back(file);
					}
				}
				entry = "C" + String("\x1f").join(may_be_loading);
			}
		}
	}
}

// The scripts of `p_paths` that the code of the script `p_path` names: by
// class_name, by preload("...") and by extends "...".
static HashSet<String> scripts_named(const String &p_path, const PackedStringArray &p_paths) {
	HashSet<String> named;
	GDScriptTokenizerText tokenizer;
	const String source = script_source(p_path); // The tokenizer reads it in place.
	tokenizer.set_source_code(source);
	GDScriptTokenizer::Token::Type before = GDScriptTokenizer::Token::EMPTY;
	GDScriptTokenizer::Token::Type last = GDScriptTokenizer::Token::EMPTY;
	for (GDScriptTokenizer::Token token = tokenizer.scan(); token.type != GDScriptTokenizer::Token::TK_EOF; token = tokenizer.scan()) {
		String path;
		if (token.type == GDScriptTokenizer::Token::IDENTIFIER) {
			if (ScriptServer::is_global_class(token.get_identifier())) {
				path = ScriptServer::get_global_class_path(token.get_identifier());
			}
		} else if (token.type == GDScriptTokenizer::Token::LITERAL && token.literal.get_type() == Variant::STRING &&
				(last == GDScriptTokenizer::Token::EXTENDS || (last == GDScriptTokenizer::Token::PARENTHESIS_OPEN && before == GDScriptTokenizer::Token::PRELOAD))) {
			path = ResourceUID::ensure_path(token.literal);
			if (path.is_relative_path()) {
				path = p_path.get_base_dir().path_join(path).simplify_path();
			}
		}
		if (path != p_path && p_paths.has(path)) {
			named.insert(path);
		}
		before = last;
		last = token.type;
	}
	return named;
}

// Loads each script of `p_paths` once, in the order the game does as far as
// its files tell. GDScript fully loads a script's dependencies, and so
// initialises their static variables, in the order it met them; and it meets
// some while it compiles whichever script it loads first, looking up a
// member of another whose type or value names a third. So the order is
// recorded (GDScript::noted_dependencies()) from the script a load starts
// at: the autoloads, which Godot loaded before this; the main scene's; then
// the scripts no other names, which only a scene, a resource or load() can
// load; then any left. What a script loaded first by some other path would
// record is not known here. Kept in Project::first_loads now, as each later
// compile of a script here adds to what is noted, and a game compiles it once.
static void load_as_started(const PackedStringArray &p_paths, gdnc::Project &r_project) {
	if (!GDScript::only_compiling) {
		return; // Nothing would be noted.
	}
	// A script's errors come from its own compile, after this.
	const bool print_errors = CoreGlobals::print_error_enabled;
	CoreGlobals::print_error_enabled = false;
	const auto load = [&](const String &p_path) {
		if (!p_path.contains("::")) {
			Error err;
			GDScriptCache::get_full_script(p_path, err);
		}
	};
	HashSet<String> seen;
	const auto load_scene = [&](const auto &p_self, const String &p_file) -> void {
		if (seen.has(p_file)) {
			return;
		}
		seen.insert(p_file);
		if (p_paths.has(p_file)) {
			load(p_file);
			return;
		}
		List<String> used;
		ResourceLoader::get_dependencies(p_file, &used);
		for (const String &entry : used) {
			p_self(p_self, ResourceUID::ensure_path(entry.get_slice("::", entry.get_slice_count("::") - 1)));
		}
	};
	const String main_scene = ResourceUID::ensure_path(GLOBAL_GET("application/run/main_scene"));
	if (!main_scene.is_empty() && FileAccess::exists(main_scene)) {
		load_scene(load_scene, main_scene);
	}
	HashSet<String> named;
	for (const String &path : p_paths) {
		for (const String &other : scripts_named(path, p_paths)) {
			named.insert(other);
		}
	}
	for (const String &path : p_paths) {
		if (!named.has(path)) {
			load(path);
		}
	}
	for (const String &path : p_paths) {
		load(path);
	}
	CoreGlobals::print_error_enabled = print_errors;
	for (const String &path : p_paths) {
		if (!path.contains("::")) {
			Vector<String> &loads = r_project.first_loads[path];
			for (const String &dependency : GDScript::noted_dependencies(path)) {
				loads.push_back(ResourceUID::ensure_path(dependency));
			}
		}
	}
}

// Pass 1 of emit_cpp() and names_report(): compiles every script of the
// sorted `p_paths` into `r_project`, so that pass 2 knows all of them when a
// script refers to another (gdnc::Project). Scripts are numbered in path
// order, then their inner classes after all of them. `r_errors` gets one
// entry per script, so every failing one is reported, in path order.
void compile_project(const PackedStringArray &p_paths, bool p_strict, gdnc::Project &r_project, Vector<String> &r_errors) {
	r_errors.resize(p_paths.size());
	load_as_started(p_paths, r_project);
	Vector<gdnc::IRClass> inner_classes;
	for (int i = 0; i < p_paths.size(); i++) {
		Vector<gdnc::IRClass> classes;
		if (compile_for_emit(p_paths[i], classes, r_errors.write[i])) {
			inner_classes.append_array(classes.slice(1));
		}
		r_project.index_of_path[p_paths[i]] = i;
		r_project.classes.push_back(classes.is_empty() ? gdnc::IRClass() : classes[0]);
	}
	for (int i = 0; i < p_paths.size(); i++) {
		if (r_errors[i].is_empty()) {
			record_load(p_paths[i], r_project.classes.write[i]);
		}
	}
	record_loads_again(p_paths, r_project.classes);
	// Then as an exported game analyses them, none with what was found above.
	drop_analyses(p_paths);
	for (int i = 0; i < p_paths.size(); i++) {
		if (r_errors[i].is_empty()) {
			r_project.classes.write[i].load_errors.append_array(template_load_failures(p_paths[i], p_paths));
		}
	}
	drop_analyses(p_paths);
	mark_cyclic_preloads(r_project, p_paths);
	for (const gdnc::IRClass &inner : inner_classes) {
		r_project.index_of_path[inner.path] = r_project.classes.size();
		r_project.classes.push_back(inner);
	}
	for (const gdnc::IRClass &ir_class : r_project.classes) {
		r_project.source_files.push_back(ProjectSettings::get_singleton()->globalize_path(ir_class.script_path));
	}
	gdnc::assign_class_ids(r_project);
	gdnc::find_shared_constants(r_project);
	// Strict mode: untyped code is an error, reported with the others.
	if (p_strict) {
		for (int i = 0; i < r_project.classes.size(); i++) {
			const int *file = r_project.index_of_path.getptr(r_project.classes[i].script_path);
			const int slot = file != nullptr ? *file : MIN(i, p_paths.size() - 1);
			if (slot < 0 || !r_errors[slot].is_empty()) {
				continue;
			}
			const String findings = gdnc::format_findings(r_project.classes[i], gdnc::dynamic_code(r_project.classes[i])).strip_edges();
			if (!findings.is_empty()) {
				r_errors.write[slot] = findings.replace("\n", " [strict]\n") + " [strict]";
			}
		}
	}
	gdnc::use_own_members(r_project);
	gdnc::find_recursive_functions(r_project);
}

// Decides which names a stripped build of `p_project` keeps
// (gdnc_names.h), from what its generated code uses: every script is
// emitted once, its output discarded.
gdnc::NameAnalysis analyse_project_names(const gdnc::Project &p_project, const Dictionary &p_options) {
	HashMap<String, String> used;
	for (int i = 0; i < p_project.classes.size(); i++) {
		String cpp, header, error;
		gdnc::Emitter::emit_script(p_project, i, script_source(p_project.classes[i].script_path), cpp, header, error, &used);
	}
	gdnc::NameOptions options;
	options.keep_public = p_options.get("keep_public", false);
	options.aggressive = p_options.get("aggressive", false);
	return gdnc::analyse_names(p_project, used, options);
}

// The text scene or resource `p_text` (the file `p_path`) with each built-in
// GDScript turned into a GDNCScript of the same ID whose "script/compiled"
// property names its compiled class (GDNCScript::_set() in
// bridge/src/gdnc_script.cpp), without its source. Each is changed in place,
// so whatever refers to it (a node, a resource's script) is unchanged.
String rewrite_builtin_scripts(const String &p_text, const String &p_path) {
	String out;
	int from = 0;
	for (const BuiltinScript &script : builtin_scripts_in(p_text)) {
		out += p_text.substr(from, script.from - from) + "[sub_resource type=\"GDNCScript\" id=\"" + script.id + "\"]\nscript/compiled = \"" + (p_path + "::" + script.id).c_escape_multiline() + "\"";
		out += p_text.substr(script.to, script.source_from - script.to);
		from = script.source_to;
	}
	return out + p_text.substr(from);
}

// Writes the pack Run Compiled loads over the project
// (gdnc::overlay_builtin_scripts() in bridge/src/gdnc_loader.cpp): each file
// with built-in scripts among `p_paths`, rewritten (rewrite_builtin_scripts()).
// A binary file is saved as text first, and the pack remaps its path to
// that copy, as Godot's export remaps the files it converts. Replaces the
// earlier pack, or deletes it when there are none. Returns an error
// message, or an empty string.
String write_builtin_overlay(const PackedStringArray &p_paths) {
	const String pack = ProjectSettings::get_singleton()->globalize_path("res://.godot/gdnc/builtin_scripts.pck");
	Vector<String> files;
	for (const String &path : p_paths) {
		const String file = path.get_slice("::", 0);
		if (path.contains("::") && !files.has(file)) {
			files.push_back(file);
		}
	}
	if (files.is_empty()) {
		DirAccess::remove_absolute(pack);
		return String();
	}
	DirAccess::make_dir_recursive_absolute(pack.get_base_dir()); // Not there in a project never opened.
	PCKPacker packer;
	if (packer.pck_start(pack + ".part") != OK) {
		return vformat("gdnc: cannot write %s", pack);
	}
	for (int i = 0; i < files.size(); i++) {
		const String extension = files[i].get_extension().to_lower();
		if (extension == "tscn" || extension == "tres") {
			packer.add_file_from_buffer(files[i], rewrite_builtin_scripts(FileAccess::get_file_as_string(files[i]), files[i]).to_utf8_buffer());
			continue;
		}
		// A copy of its own, so the one compiling loaded stays as it was.
		const Ref<Resource> resource = ResourceLoader::load(files[i], "", ResourceFormatLoader::CACHE_MODE_IGNORE);
		const String copy = vformat("res://.godot/gdnc/builtin/%d.%s", i, extension == "scn" ? "tscn" : "tres");
		DirAccess::make_dir_recursive_absolute(ProjectSettings::get_singleton()->globalize_path(copy.get_base_dir()));
		if (resource.is_null() || ResourceSaver::save(resource, copy) != OK) {
			return vformat("gdnc: cannot save %s as text (%s)", files[i], copy);
		}
		const String text = FileAccess::get_file_as_string(copy);
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(copy));
		packer.add_file_from_buffer(copy, rewrite_builtin_scripts(text, files[i]).to_utf8_buffer());
		packer.add_file_from_buffer(files[i] + ".remap", vformat("[remap]\n\npath=\"%s\"\n", copy).to_utf8_buffer());
	}
	packer.flush();
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir->rename(pack + ".part", pack) != OK) {
		return vformat("gdnc: cannot write %s", pack);
	}
	return String();
}

// The text of a generated file, as emit_cpp() keeps it until all are written:
// in UTF-8 and compressed, about a twentieth of the String.
struct GeneratedText {
	Vector<uint8_t> packed;
	int64_t size = 0; // Unpacked.

	explicit GeneratedText(const String &p_text) {
		const CharString text = p_text.utf8();
		size = text.length();
		// Not Zstandard: a project's settings can make it very slow.
		packed.resize(Compression::get_max_compressed_buffer_size(size, Compression::MODE_FASTLZ));
		packed.resize(Compression::compress(packed.ptrw(), (const uint8_t *)text.get_data(), size, Compression::MODE_FASTLZ));
	}

	// Empty if it cannot be unpacked.
	Vector<uint8_t> unpack() const {
		Vector<uint8_t> text;
		text.resize(size);
		if (Compression::decompress(text.ptrw(), size, packed.ptr(), packed.size(), Compression::MODE_FASTLZ) != size) {
			text.clear();
		}
		return text;
	}
};

} // namespace

// Whether the project turns on always_track_call_stacks, on its own or with
// a feature tag ("...always_track_call_stacks.windows"): the compiled code
// then keeps the call stack, and the game decides at start-up whether to
// report it (gdnc::reports_call_stack). A project that never turns it on
// pays nothing.
static bool tracks_call_stacks() {
	static const String setting = "debug/settings/gdscript/always_track_call_stacks";
	List<PropertyInfo> properties;
	ProjectSettings::get_singleton()->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if ((property.name == setting || property.name.begins_with(setting + ".")) && bool(ProjectSettings::get_singleton()->get_setting(property.name))) {
			return true;
		}
	}
	return false;
}

String GDNCCompiler::names_report(const PackedStringArray &p_paths, const Dictionary &p_options) {
	const BuiltinScriptsScope builtin_scope;
	PackedStringArray paths = p_paths;
	paths.sort();
	gdnc::Project project;
	project.track_call_stacks = tracks_call_stacks(); // Its frames name every function.
	Vector<String> errors;
	compile_project(paths, false, project, errors);
	PackedStringArray reported;
	for (const String &error : errors) {
		if (!error.is_empty()) {
			reported.push_back(error);
		}
	}
	last_error = String("\n").join(reported);
	if (!reported.is_empty()) {
		return last_error;
	}
	return gdnc::format_names(analyse_project_names(project, p_options));
}

String GDNCCompiler::emit_cpp(const PackedStringArray &p_paths, const String &p_out_dir, bool p_line_map, bool p_strict, const Dictionary &p_strip_names) {
	const BuiltinScriptsScope builtin_scope;
	PackedStringArray paths = p_paths;
	paths.sort();
	gdnc::Project project;
	project.line_map = p_line_map;
	project.track_call_stacks = tracks_call_stacks();
	project.split_loops = p_strip_names.get("split_loops", false);
	Vector<String> errors;
	compile_project(paths, p_strict, project, errors);

	bool failed = false;
	for (const String &error : errors) {
		failed = failed || !error.is_empty();
	}
	const PackedByteArray protect_key = String(p_strip_names.get("protect_key", "")).hex_decode();
	if (!protect_key.is_empty()) {
		ERR_FAIL_COND_V_MSG(protect_key.size() != 32, "gdnc: protect_key must be 32 bytes", "gdnc: protect_key must be 64 hex digits");
		project.protect_key.resize(32);
		memcpy(project.protect_key.ptrw(), protect_key.ptr(), 32);
	}
	if (bool(p_strip_names.get("strip", false)) && !failed) {
		const gdnc::NameAnalysis names = analyse_project_names(project, p_strip_names);
		if (!names.dynamic.is_empty() && !bool(p_strip_names.get("aggressive", false))) {
			print_line(vformat("gdnc: names: every name is kept, because %s (and %d more places; see `gdnc report --names`)", names.dynamic[0], names.dynamic.size() - 1));
		} else {
			project.strip_names = true;
			for (const String &name : names.stripped) {
				project.stripped_names.insert(name);
			}
			print_line(vformat("gdnc: names: %d kept, %d stripped (`gdnc report --names` lists them)", names.kept.size(), names.stripped.size()));
			for (const String &reason : names.dynamic) {
				print_line("gdnc: warning: " + reason);
			}
		}
	}

	// Pass 2: emit everything in memory first, so a failure writes nothing.
	// Each class gives a .cpp and a .h (what other scripts may use of it),
	// kept compressed: a large project's are gigabytes.
	Vector<String> files;
	Vector<GeneratedText> contents;
	for (int i = 0; i < project.classes.size(); i++) {
		if (i < paths.size() && !errors[i].is_empty()) {
			continue;
		}
		String cpp;
		String header;
		String error;
		if (gdnc::Emitter::emit_script(project, i, script_source(project.classes[i].script_path), cpp, header, error) != OK) {
			// An inner class's error belongs to its file, reported once.
			const int *file = project.index_of_path.getptr(project.classes[i].script_path);
			String &slot = errors.write[file != nullptr ? *file : 0];
			if (slot.is_empty()) {
				slot = error;
			}
			continue;
		}
		files.push_back(vformat("script_%d.cpp", project.ids[i]));
		contents.push_back(GeneratedText(cpp));
		files.push_back(vformat("script_%d.h", project.ids[i]));
		contents.push_back(GeneratedText(header));
	}
	PackedStringArray reported;
	for (const String &error : errors) {
		if (!error.is_empty()) {
			reported.push_back(error);
		}
	}
	if (!reported.is_empty()) {
		return String("\n").join(reported);
	}
	files.push_back("register.cpp");
	contents.push_back(GeneratedText(gdnc::Emitter::emit_register(project)));

	if (DirAccess::make_dir_recursive_absolute(p_out_dir) != OK) {
		return vformat("gdnc: cannot create %s", p_out_dir);
	}
	// Remove files from an earlier emit, which a build would otherwise
	// compile. Any other file is the folder's owner's: it stays, and none is
	// written over.
	Vector<String> earlier;
	for (const String &file : DirAccess::get_files_at(p_out_dir)) {
		const String path = p_out_dir.path_join(file);
		if (!file.ends_with(".cpp") && !file.ends_with(".h")) {
			continue;
		}
		if (FileAccess::get_file_as_string(path).begins_with("// Generated by gdnc")) {
			earlier.push_back(path);
		} else if (files.has(file) || file == "build_key.cpp") {
			return vformat("gdnc: %s is not a file gdnc wrote; give an output folder of its own", path);
		}
	}
	for (const String &path : earlier) {
		DirAccess::remove_absolute(path);
	}
	for (int i = 0; i < files.size(); i++) {
		const String file = p_out_dir.path_join(files[i]);
		Ref<FileAccess> out = FileAccess::open(file, FileAccess::WRITE);
		if (out.is_null()) {
			return vformat("gdnc: cannot write %s", file);
		}
		const Vector<uint8_t> text = contents[i].unpack();
		out->store_buffer(text.ptr(), text.size());
		out.unref();
		// Written out at the close, which reports nothing: a full disk leaves
		// the file short, and code cut short may still compile.
		if (FileAccess::get_file_as_bytes(file).size() != contents[i].size) {
			return vformat("gdnc: cannot write %s", file);
		}
	}
	return write_builtin_overlay(paths);
}
