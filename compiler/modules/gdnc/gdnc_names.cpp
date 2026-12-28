// GDNC name stripping. See gdnc_names.h.

#include "gdnc_names.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/file_access_compressed.h"
#include "core/object/class_db.h"

namespace gdnc {

namespace {

using Address = GDScriptCodeGenerator::Address;

// Script functions the bridge finds by name (bridge/src/class_info.cpp,
// gdnc_instance.cpp), besides the engine class's virtual methods.
const char *const BRIDGE_HOOKS[] = { "_init", "_notification", "_get", "_set", "_get_property_list", "_to_string", "_static_init", "_validate_property", "_property_can_revert", "_property_get_revert" };

// Methods the engine calls by name on an object of any class, where its own
// classes bind them: Variant::operator RID(), Viewport::_push_text_input()
// (the Control with the focus), VoxelGI::_find_meshes() (each Node3D baked).
const char *const ENGINE_CALLS[] = { "get_rid", "_set_text", "get_meshes" };

// Engine methods that take a member, method or signal name, by the index of
// that argument: a computed name there cannot be followed. `min_args` tells
// Object's method from Signal's of the same name on an untyped value:
// Object.connect("signal", callable) takes two, Signal.connect(callable) one.
const struct NameTaking {
	const char *method;
	int name_arg;
	int min_args = 0;
} NAME_TAKING[] = {
	{ "call", 0 },
	{ "callv", 0 },
	{ "call_deferred", 0 },
	{ "get", 0 },
	{ "set", 0 },
	{ "set_deferred", 0 },
	{ "get_indexed", 0 },
	{ "set_indexed", 0 },
	{ "has_method", 0 },
	{ "has_signal", 0 },
	{ "emit_signal", 0 },
	{ "connect", 0, 2 },
	{ "disconnect", 0, 2 },
	{ "is_connected", 0, 2 },
	{ "get_method_argument_count", 0 },
	{ "property_can_revert", 0 },
	{ "property_get_revert", 0 },
	{ "tween_property", 1 },
	{ "call_group", 1 },
	{ "call_group_flags", 2 },
	{ "set_group", 1 },
	{ "set_group_flags", 2 },
	{ "propagate_call", 0 },
	{ "call_deferred_thread_group", 0 },
	{ "call_thread_safe", 0 },
	{ "set_thread_safe", 0 },
	{ "set_deferred_thread_group", 0 },
	{ "add_do_property", 1 },
	{ "add_undo_property", 1 },
	{ "rpc_config", 0 }, // rpc() itself calls only functions configured by name.
	{ "get_node_and_resource", 0 }, // The path's subnames are properties.
	{ "has_node_and_resource", 0 },
	{ "track_set_path", 1 },
	{ "track_insert_key", 2 }, // A method track's key: { "method": name, "args": [] }.
	{ "track_set_key_value", 2 }, // The same.
	{ "add_property", 0 }, // SceneReplicationConfig.
	{ "set_advance_expression", 0 }, // Names members of the tree's base node.
	{ "call_recursive", 0 }, // TreeItem.
	{ "set_custom_draw", 2 }, // TreeItem.
	{ "get_property_default_value", 0 }, // Script.
	{ "has_script_method", 0 }, // Script.
};

// Engine methods and utility functions that list or convert a script's
// names at run time.
const char *const REFLECTION[] = { "get_method_list", "get_property_list", "get_signal_list", "get_script_method_list", "get_script_property_list", "get_script_signal_list", "get_script_constant_map", "inst_to_dict", "dict_to_inst" };

// The method name an op calls, without its class ("Object.call" -> "call"),
// or "" for an op that calls nothing.
String called_method(const IROp &p_op) {
	for (const char *key : { "function", "method" }) {
		if (const IRField *field = find_field(p_op, key)) {
			return field->text.get_slicec('.', field->text.get_slice_count(".") - 1);
		}
	}
	return String();
}

// Whether `p_address` may hold an object, whose members are found by name.
bool may_be_object(const IRAddress &p_address) {
	return p_address.type.kind != GDScriptDataType::BUILTIN || p_address.type.builtin_type == Variant::OBJECT;
}

// Whether `p_address` may hold a member name (or a path or method track key
// with one in it) that is computed at run time.
bool may_be_computed_name(const IRAddress &p_address) {
	if (p_address.mode == Address::CONSTANT) {
		return false;
	}
	if (p_address.type.kind != GDScriptDataType::BUILTIN) {
		return p_address.type.kind == GDScriptDataType::VARIANT;
	}
	const Variant::Type type = p_address.type.builtin_type;
	return type == Variant::STRING || type == Variant::STRING_NAME || type == Variant::NODE_PATH || type == Variant::DICTIONARY;
}

// Adds every identifier-like word of `p_text` that is in `p_names` to
// `r_kept`, with `p_reason`.
void keep_words(const String &p_text, const HashSet<String> &p_names, const String &p_reason, HashMap<String, String> &r_kept) {
	int start = -1;
	for (int i = 0; i <= p_text.length(); i++) {
		const char32_t c = i < p_text.length() ? p_text[i] : 0;
		const bool word = is_ascii_identifier_char(c) || c > 127;
		if (word && start < 0) {
			start = i;
		} else if (!word && start >= 0) {
			const String token = p_text.substr(start, i - start);
			if (p_names.has(token) && !r_kept.has(token)) {
				r_kept.insert(token, p_reason);
			}
			start = -1;
		}
	}
}

const NameTaking *find_name_taking(const String &p_method) {
	for (const NameTaking &taking : NAME_TAKING) {
		if (p_method == taking.method) {
			return &taking;
		}
	}
	return nullptr;
}

// Whether a call of `p_taking` with `p_args`, from index `p_first` on, may
// find a member by a name computed at run time: its own name argument, or
// that of the method it calls by a written name (`call("get", name)`).
bool may_compute_name(const NameTaking &p_taking, const Vector<IRAddress> &p_args, int p_first = 0) {
	const int at = p_first + p_taking.name_arg;
	if (at >= p_args.size() || p_args.size() - p_first < p_taking.min_args) {
		return false;
	}
	if (may_be_computed_name(p_args[at])) {
		return true;
	}
	const String method = p_taking.method;
	const NameTaking *called = p_args[at].mode == Address::CONSTANT ? find_name_taking(p_args[at].constant) : nullptr;
	if (called == nullptr || !(method.begins_with("call") || method == "propagate_call")) {
		return false;
	}
	// These take its arguments in an array.
	return method == "callv" || method == "propagate_call" || may_compute_name(*called, p_args, at + 1);
}

// Whether the Callable of the engine method `p_method` that `p_function`'s
// op `p_index` makes may be called with a name computed at run time. Not
// where the next op calls it with a written name, or binds all a setter
// takes (`node.set.bind("visible", false)`).
bool callable_may_compute_name(const IRFunction &p_function, int p_index, const String &p_method) {
	const NameTaking *taking = find_name_taking(p_method);
	// Signals keep their names.
	if (taking == nullptr || p_method.ends_with("signal") || p_method.contains("connect")) {
		return false;
	}
	if (p_index + 1 < p_function.ops.size()) {
		const IROp &next = p_function.ops[p_index + 1];
		const IRField *base = find_field(next, "base");
		const IRField *args = find_field(next, "args");
		const IRAddress &target = find_field(p_function.ops[p_index], "target")->address;
		if (base != nullptr && args != nullptr && base->address.mode == target.mode && base->address.slot == target.slot) {
			const String method = called_method(next);
			const int given = args->list.size() - taking->name_arg;
			if (((method == "call" || method == "call_deferred") && given > 0) || (method == "bind" && p_method.begins_with("set") && given > 1)) {
				return may_compute_name(*taking, args->list);
			}
		}
	}
	return true;
}

// Whether `p_value` is or holds one of REFLECTION's functions as a Callable.
bool holds_reflection(const Variant &p_value) {
	if (p_value.get_type() == Variant::CALLABLE) {
		const StringName method = Callable(p_value).get_method();
		for (const char *reflection : REFLECTION) {
			if (method == StringName(reflection)) {
				return true;
			}
		}
	} else if (p_value.get_type() == Variant::ARRAY) {
		for (const Variant &element : Array(p_value)) {
			if (holds_reflection(element)) {
				return true;
			}
		}
	} else if (p_value.get_type() == Variant::DICTIONARY) {
		return holds_reflection(Dictionary(p_value).values());
	}
	return false;
}

// Adds to `r_dynamic` each place in `p_class` that names members at run time.
void find_dynamic_names(const IRClass &p_class, Vector<String> &r_dynamic) {
	for (const IRFunction &function : p_class.functions) {
		for (int i = 0; i < function.ops.size(); i++) {
			const IROp &op = function.ops[i];
			const String where = vformat("%s:%d", p_class.script_path, op.line);
			const IRField *args = find_field(op, "args");
			for (const IRField &field : op.fields) {
				bool reflects = field.kind == IRField::ADDRESS && field.address.mode == Address::CONSTANT && holds_reflection(field.address.constant);
				for (const IRAddress &address : field.list) {
					reflects = reflects || (address.mode == Address::CONSTANT && holds_reflection(address.constant));
				}
				if (reflects) {
					r_dynamic.push_back(where + ": a Callable that lists or converts names at run time");
				}
			}
			if (op.op == StringName("construct") && find_field(op, "type")->text == "Callable") {
				if (args != nullptr && args->list.size() == 2 && (args->list[1].mode != Address::CONSTANT || callable_may_compute_name(function, i, args->list[1].constant))) {
					r_dynamic.push_back(where + ": Callable() with a method name computed at run time");
				}
				continue;
			}
			if (op.op == StringName("call_builtin_type_static") && find_field(op, "type")->text == "Callable" && find_field(op, "method")->text == "create") {
				if (args != nullptr && args->list.size() == 2 && (args->list[1].mode != Address::CONSTANT || callable_may_compute_name(function, i, args->list[1].constant))) {
					r_dynamic.push_back(where + ": Callable.create() with a method name computed at run time");
				}
				continue;
			}
			// An engine method as a value: `names.map(object.get)`.
			if (op.op == StringName("get_named")) {
				const String name = find_field(op, "name")->text;
				if (may_be_object(find_field(op, "source")->address) && callable_may_compute_name(function, i, name)) {
					r_dynamic.push_back(vformat("%s: %s as a Callable, which may be given a name computed at run time", where, name));
				}
				continue;
			}
			// `object[name]`, read or written, and `name in object`.
			if (op.op == StringName("get") || op.op == StringName("set")) {
				if (may_be_object(find_field(op, op.op == StringName("get") ? "source" : "target")->address) && may_be_computed_name(find_field(op, "index")->address)) {
					r_dynamic.push_back(where + ": [] with a name that may be computed at run time, on what may be an object");
				}
				continue;
			}
			if (op.op == StringName("binary_operator") && find_field(op, "operator")->text == Variant::get_operator_name(Variant::OP_IN)) {
				if (may_be_object(find_field(op, "right")->address) && may_be_computed_name(find_field(op, "left")->address)) {
					r_dynamic.push_back(where + ": `in` with a name that may be computed at run time, on what may be an object");
				}
				continue;
			}
			if (op.op == StringName("set_named") && find_field(op, "name")->text == "advance_expression" && may_be_computed_name(find_field(op, "source")->address)) {
				r_dynamic.push_back(where + ": advance_expression set to text computed at run time");
				continue;
			}
			const String method = called_method(op);
			if (method.is_empty()) {
				continue;
			}
			// An Expression calls the methods its text names on its base instance.
			const IRField *method_field = find_field(op, "method");
			if (method_field != nullptr && method_field->text == "Expression.parse" && args != nullptr && !args->list.is_empty()) {
				if (args->list[0].mode != Address::CONSTANT) {
					r_dynamic.push_back(where + ": Expression.parse() of text computed at run time");
				} else {
					HashSet<String> takers;
					for (const NameTaking &taking : NAME_TAKING) {
						takers.insert(taking.method);
					}
					HashMap<String, String> named;
					keep_words(args->list[0].constant, takers, String(), named);
					if (!named.is_empty()) {
						r_dynamic.push_back(where + ": Expression.parse() of text that may find a name computed at run time");
					}
				}
			}
			for (const char *reflection : REFLECTION) {
				if (method == reflection) {
					r_dynamic.push_back(vformat("%s: %s() lists or converts names at run time", where, method));
				}
			}
			// On a built-in value (Signal.connect(callable), Dictionary.get(key))
			// these take no member name; on an object or untyped value they may.
			const IRField *base = find_field(op, "base");
			if (op.op == StringName("call_builtin_type") || (base != nullptr && base->address.type.kind == GDScriptDataType::BUILTIN && base->address.type.builtin_type != Variant::OBJECT)) {
				continue;
			}
			const NameTaking *taking = find_name_taking(method);
			if (taking != nullptr && args != nullptr && may_compute_name(*taking, args->list)) {
				r_dynamic.push_back(vformat("%s: %s() with a name computed at run time", where, method));
			}
		}
	}
}

// The text of a binary scene or resource, for keep_words(): its valid UTF-8
// as characters, every other byte (and NUL) as a space (String::utf8()
// would make them U+FFFD, which keep_words() counts as part of a word). Names, paths and string values
// are stored as UTF-8, each after a 32-bit length whose high byte is 0 and
// before a NUL, so no word joins one of them to its neighbours.
String binary_text(const Vector<uint8_t> &p_data) {
	Vector<char32_t> text;
	text.resize(p_data.size());
	char32_t *out = text.ptrw();
	int count = 0;
	const uint8_t *data = p_data.ptr();
	for (int i = 0; i < p_data.size();) {
		const uint8_t c = data[i];
		int length = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2
				: (c & 0xF0) == 0xE0				   ? 3
				: (c & 0xF8) == 0xF0				   ? 4
													   : 0;
		char32_t code = length == 1 ? c : length == 2 ? (c & 0x1F)
				: length == 3						  ? (c & 0x0F)
													  : (c & 0x07);
		bool valid = length > 0 && i + length <= p_data.size();
		for (int k = 1; valid && k < length; k++) {
			valid = (data[i + k] & 0xC0) == 0x80;
			code = (code << 6) | (data[i + k] & 0x3F);
		}
		// NUL too: String would end there.
		out[count++] = valid && code != 0 ? code : U' ';
		i += valid ? length : 1;
	}
	return String::utf32(Span<char32_t>(text.ptr(), count));
}

// Scans the project's scenes, resources and project.godot under `p_dir`
// (skipping .godot/ and folders with a .gdignore, as the editor does). A
// resource is recognised by its header, whatever its extension (.tscn,
// .tres, .scn, .res, .material, .anim...), and read word by word: text ones
// as they are, binary ones (compressed or not) by their strings.
void scan_resources(const String &p_dir, const HashSet<String> &p_names, HashMap<String, String> &r_kept) {
	if (FileAccess::exists(p_dir.path_join(".gdignore"))) {
		return;
	}
	for (const String &file : DirAccess::get_files_at(p_dir)) {
		const String path = p_dir.path_join(file);
		if (path == "res://project.godot") {
			keep_words(FileAccess::get_file_as_string(path), p_names, "project settings " + path, r_kept);
			continue;
		}
		Ref<FileAccess> data = FileAccess::open(path, FileAccess::READ);
		if (data.is_null()) {
			continue;
		}
		// Compared as bytes: most files (images, audio) are not text at all.
		const PackedByteArray head = data->get_buffer(12);
		const auto starts = [&head](const char *p_magic) {
			const int length = strlen(p_magic);
			return head.size() >= length && memcmp(head.ptr(), p_magic, length) == 0;
		};
		if (starts("[gd_scene") || starts("[gd_resource")) {
			keep_words(FileAccess::get_file_as_string(path), p_names, "scene or resource " + path, r_kept);
		} else if (starts("RSRC")) {
			data->seek(0);
			keep_words(binary_text(data->get_buffer(data->get_length())), p_names, "scene or resource " + path, r_kept);
		} else if (starts("RSCC")) {
			// As ResourceFormatLoaderBinary opens it.
			data->seek(4);
			Ref<FileAccessCompressed> compressed;
			compressed.instantiate();
			if (compressed->open_after_magic(data) == OK) {
				const Ref<FileAccess> decompressed = compressed;
				keep_words(binary_text(decompressed->get_buffer(decompressed->get_length())), p_names, "scene or resource " + path, r_kept);
			}
		}
	}
	for (const String &sub : DirAccess::get_directories_at(p_dir)) {
		if (!sub.begins_with(".")) {
			scan_resources(p_dir.path_join(sub), p_names, r_kept);
		}
	}
}

} // namespace

NameAnalysis analyse_names(const Project &p_project, const HashMap<String, String> &p_used, const NameOptions &p_options) {
	NameAnalysis analysis;
	HashMap<String, String> &kept = analysis.kept;
	// The names stripping can leave out: functions (not lambdas or the
	// compiler's own "@" ones), members, static variables and constants.
	HashSet<String> names;
	for (const IRClass &ir_class : p_project.classes) {
		for (const IRFunction &function : ir_class.functions) {
			if (!String(function.name).begins_with("@") && !String(function.name).begins_with("<")) {
				names.insert(function.name);
			}
		}
		for (const Vector<IRMember> *list : { &ir_class.members, &ir_class.statics }) {
			for (const IRMember &member : *list) {
				if (!String(member.name).begins_with("@")) {
					names.insert(member.name);
				}
			}
		}
		for (const IRConstant &constant : ir_class.constants) {
			names.insert(constant.name);
		}
	}

	const auto keep = [&](const String &p_name, const String &p_reason) {
		if (!p_name.is_empty() && !kept.has(p_name)) {
			kept.insert(p_name, p_reason);
		}
	};
	for (const IRClass &ir_class : p_project.classes) {
		for (const MethodInfo &signal : ir_class.signals) {
			keep(signal.name, "signal in " + ir_class.script_path);
		}
		keep(ir_class.global_name, "class_name in " + ir_class.script_path);
		if (ir_class.is_inner) {
			keep(ir_class.path.get_slicec(':', ir_class.path.get_slice_count(":") - 1), "inner class in " + ir_class.script_path);
		}
		for (const IRMember &member : ir_class.members) {
			// Stored members (@export, @export_storage) are saved, loaded and
			// duplicated by name.
			if (member.exported || (member.info.usage & PROPERTY_USAGE_STORAGE)) {
				keep(member.name, "export in " + ir_class.script_path);
			}
		}
		List<MethodInfo> virtuals;
		ClassDB::get_virtual_methods(ir_class.native_base, &virtuals);
		for (const IRFunction &function : ir_class.functions) {
			bool callback = ClassDB::has_method(ir_class.native_base, function.name);
			for (const MethodInfo &method : virtuals) {
				callback = callback || method.name == function.name;
			}
			for (const char *hook : BRIDGE_HOOKS) {
				callback = callback || function.name == StringName(hook);
			}
			for (const char *call : ENGINE_CALLS) {
				callback = callback || function.name == StringName(call);
			}
			if (callback) {
				keep(function.name, vformat("engine callback (%s)", ir_class.native_base));
			}
		}
		find_dynamic_names(ir_class, analysis.dynamic);
	}
	// Word by word: a constant may be a property path ("stats:hp") or an
	// expression ("heal(10)").
	for (const KeyValue<String, String> &use : p_used) {
		keep_words(use.key, names, use.value, kept);
	}
	// A method that lists names, however the scripts name it: call()'s,
	// Callable()'s or an Expression's text, or a Callable. The calls written
	// as such are found above.
	HashSet<String> reflection;
	for (const char *method : REFLECTION) {
		reflection.insert(method);
	}
	for (const KeyValue<String, String> &use : p_used) {
		HashMap<String, String> named;
		keep_words(use.key, reflection, String(), named);
		const String where = use.value.substr(use.value.find(" at ") + 4);
		for (const KeyValue<String, String> &method : named) {
			bool found = false;
			for (const String &reason : analysis.dynamic) {
				found = found || reason.begins_with(where + ": ");
			}
			if (!found) {
				analysis.dynamic.push_back(vformat("%s: names %s(), which lists or converts names at run time", where, method.key));
			}
		}
	}
	scan_resources("res://", names, kept);
	for (const String &name : names) {
		if (p_options.keep_public && !name.begins_with("_")) {
			keep(name, "public API");
		}
	}
	// A build that keeps call stacks names each function in its frames
	// (Project::track_call_stacks): every function's name is in the library.
	if (p_project.track_call_stacks) {
		for (const IRClass &ir_class : p_project.classes) {
			for (const IRFunction &function : ir_class.functions) {
				if (names.has(function.name)) {
					keep(function.name, "call stacks (always_track_call_stacks)");
				}
			}
		}
	}
	for (const String &name : names) {
		if (!kept.has(name)) {
			analysis.stripped.push_back(name);
		}
	}
	analysis.stripped.sort();
	if (p_options.aggressive) {
		// The report still lists them, as warnings.
		for (String &reason : analysis.dynamic) {
			reason = "ignored (Strip Names Aggressively): " + reason;
		}
	}
	return analysis;
}

String format_names(const NameAnalysis &p_analysis) {
	Vector<String> lines;
	for (const KeyValue<String, String> &name : p_analysis.kept) {
		lines.push_back(vformat("%s: %s", name.key, name.value));
	}
	lines.sort();
	String text = "kept names:\n";
	for (const String &line : lines) {
		text += "  " + line + "\n";
	}
	text += "stripped names:\n";
	for (const String &name : p_analysis.stripped) {
		text += "  " + name + "\n";
	}
	if (!p_analysis.dynamic.is_empty()) {
		text += "names found at run time (every name is kept unless \"Strip Names Aggressively\" is on):\n";
		for (const String &reason : p_analysis.dynamic) {
			text += "  " + reason + "\n";
		}
	}
	return text + vformat("kept: %d, stripped: %d\n", p_analysis.kept.size(), p_analysis.stripped.size());
}

} // namespace gdnc
