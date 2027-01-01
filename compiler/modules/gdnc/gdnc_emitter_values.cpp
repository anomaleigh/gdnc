// ScriptEmitter: constants (embedded and built), interned names and strings,
// other scripts and their classes, static and member variables, and reading
// and writing IR addresses. See gdnc_emitter_internal.h.

#include "gdnc_emitter_internal.h"

namespace gdnc::emitter_internal {

// A double other than NaN as a C++ literal: 17 significant digits
// round-trip every finite double exactly (-0.0 included). <cmath>'s
// INFINITY is a float, which converts to the same double.
static String number_literal(double p_value) {
	if (Math::is_inf(p_value)) {
		return p_value > 0 ? "double(INFINITY)" : "-double(INFINITY)";
	}
	char buffer[64];
	snprintf(buffer, sizeof(buffer), "%.17g", p_value);
	String text = buffer;
	if (!text.contains(".") && !text.contains("e")) {
		text += ".0";
	}
	return text;
}

// A constant of a math value type (Vector2, Color, Transform3D...) as a C++
// value: godot-cpp's constructors are constexpr, so the compiler folds it,
// where a Variant constant needs godot-cpp's conversion, an engine call, at
// each use. Empty for other types, and for a NaN component
// (embedded_constant() keeps its bits).
String ScriptEmitter::value_literal(const Variant &p_value) {
	Vector<double> components;
	bool integers = false;
	switch (p_value.get_type()) {
		case Variant::VECTOR2: {
			const Vector2 v = p_value;
			components = { v.x, v.y };
		} break;
		case Variant::VECTOR3: {
			const Vector3 v = p_value;
			components = { v.x, v.y, v.z };
		} break;
		case Variant::VECTOR4: {
			const Vector4 v = p_value;
			components = { v.x, v.y, v.z, v.w };
		} break;
		case Variant::RECT2: {
			const Rect2 r = p_value;
			components = { r.position.x, r.position.y, r.size.x, r.size.y };
		} break;
		case Variant::PLANE: {
			const Plane p = p_value;
			components = { p.normal.x, p.normal.y, p.normal.z, p.d };
		} break;
		case Variant::QUATERNION: {
			const Quaternion q = p_value;
			components = { q.x, q.y, q.z, q.w };
		} break;
		case Variant::COLOR: {
			const Color c = p_value;
			components = { c.r, c.g, c.b, c.a };
		} break;
		// The heap-stored types, by their constructors from every component
		// in memory order (Basis's rows, Transform2D's and Projection's columns).
		case Variant::TRANSFORM2D: {
			const Transform2D t = p_value;
			components = { t.columns[0].x, t.columns[0].y, t.columns[1].x, t.columns[1].y, t.columns[2].x, t.columns[2].y };
		} break;
		case Variant::AABB: {
			const AABB b = p_value;
			components = { b.position.x, b.position.y, b.position.z, b.size.x, b.size.y, b.size.z };
		} break;
		case Variant::BASIS:
		case Variant::TRANSFORM3D: {
			const bool transform = p_value.get_type() == Variant::TRANSFORM3D;
			const Basis b = transform ? Transform3D(p_value).basis : Basis(p_value);
			for (int row = 0; row < 3; row++) {
				components.append_array({ b.rows[row].x, b.rows[row].y, b.rows[row].z });
			}
			if (transform) {
				const Vector3 o = Transform3D(p_value).origin;
				components.append_array({ o.x, o.y, o.z });
			}
		} break;
		case Variant::PROJECTION: {
			const Projection p = p_value;
			for (int column = 0; column < 4; column++) {
				components.append_array({ p.columns[column].x, p.columns[column].y, p.columns[column].z, p.columns[column].w });
			}
		} break;
		case Variant::VECTOR2I: {
			const Vector2i v = p_value;
			components = { double(v.x), double(v.y) };
			integers = true;
		} break;
		case Variant::VECTOR3I: {
			const Vector3i v = p_value;
			components = { double(v.x), double(v.y), double(v.z) };
			integers = true;
		} break;
		case Variant::VECTOR4I: {
			const Vector4i v = p_value;
			components = { double(v.x), double(v.y), double(v.z), double(v.w) };
			integers = true;
		} break;
		case Variant::RECT2I: {
			const Rect2i r = p_value;
			components = { double(r.position.x), double(r.position.y), double(r.size.x), double(r.size.y) };
			integers = true;
		} break;
		default:
			return String();
	}
	Vector<String> texts;
	for (const double component : components) {
		if (Math::is_nan(component)) {
			return String();
		}
		// An int32 component as a double is exact; so is a float or real_t one.
		texts.push_back(integers ? itos(int64_t(component)) : number_literal(component));
	}
	return vformat("%s(%s)", Variant::get_type_name(p_value.get_type()), String(", ").join(texts));
}

// value_literal() for constant `p_address` read as a value of its own type
// (not a fold, which can differ by target), or empty.
String ScriptEmitter::own_literal(const IRAddress &p_address) {
	const Kind kind = kind_of(p_address.type);
	if (p_address.mode != Address::CONSTANT || p_address.fold.is_valid() || !is_value(kind) || kind != kind_of_builtin(p_address.constant.get_type())) {
		return String();
	}
	return value_literal(p_address.constant);
}

// Whether read() gives `p_address` as own_literal(): a value a Variant
// stores inline. A Transform3D, Basis... stays a Variant constant there, as
// one made where a Variant is wanted would be an allocation; read_native()
// gives it where its value is wanted.
bool ScriptEmitter::is_value_literal(const IRAddress &p_address) {
	return is_trivial_type(p_address.constant.get_type()) && !own_literal(p_address).is_empty();
}

// A C++ expression for a constant, or an empty string if unsupported.
String ScriptEmitter::constant_expr(const Variant &p_value) {
	note_constant(p_value);
	switch (p_value.get_type()) {
		case Variant::NIL:
			return NIL_CONSTANT;
		case Variant::BOOL:
			return bool(p_value) ? "true" : "false";
		case Variant::INT: {
			const int64_t value = p_value;
			return value == INT64_MIN ? String("INT64_MIN") : vformat("INT64_C(%s)", itos(value));
		}
		case Variant::FLOAT: {
			const double value = p_value;
			// NAN, and what Godot folds to it, with its bits; INF and -INF
			// (linear_to_db(0.0) is -INF) in number_literal().
			if (Math::is_nan(value)) {
				uint64_t bits;
				memcpy(&bits, &value, sizeof(bits));
				return bits == 0x7ff8000000000000 ? String("double(NAN)") : vformat("gdnc::double_from_bits(UINT64_C(0x%s))", String::num_uint64(bits, 16));
			}
			return number_literal(value);
		}
		case Variant::STRING:
			return cached_string(p_value);
		case Variant::STRING_NAME:
			return cached_name(p_value);
		case Variant::NODE_PATH:
			return cached_node_path(String(NodePath(p_value)));
		case Variant::OBJECT: {
			// An inner class of the project.
			if (const Script *script = Object::cast_to<Script>(p_value.get_validated_object())) {
				const int *inner = project.index_of_path.getptr(script_name(script));
				if (inner != nullptr && project.classes[*inner].is_inner) {
					return inner_script_expr(*inner);
				}
			}
			const Resource *resource = Object::cast_to<Resource>(p_value.get_validated_object());
			if (resource != nullptr && resource->get_path().begins_with("res://")) {
				const String path = resource->get_path();
				const bool cyclic = loads_script(project, path.get_slice("::", 0), ir.script_path);
				return first_use("resource", "resource:" + path, path, vformat("return gdnc::intern_resource(%s%s);", c_string(path), cyclic ? ", true" : "")) + "()";
			}
			// An engine class as a value (`var c = JSON`).
			if (const GDScriptNativeClass *native = Object::cast_to<GDScriptNativeClass>(p_value.get_validated_object())) {
				return intern("native_class", "Variant", "gdnc::intern_native_class", native->get_name());
			}
			// An engine singleton, e.g. `OS` in `OS.get_name()`.
			List<Engine::Singleton> singletons;
			Engine::get_singleton()->get_singletons(&singletons);
			for (const Engine::Singleton &singleton : singletons) {
				if (singleton.ptr != nullptr && singleton.ptr == p_value.get_validated_object()) {
					// Looked up once, as the interpreter holds it among its constants.
					return intern("singleton", "Variant", "gdnc::intern_singleton", singleton.name);
				}
			}
			return String();
		}
		case Variant::RID:
			// Others come from the engine at runtime: a resource's is a Fold.
			return RID(p_value).is_valid() ? String() : String("Variant(RID())");
		case Variant::CALLABLE: {
			const Callable callable = p_value;
			if (callable.is_null()) {
				return "Variant(Callable())";
			}
			// A utility function held as a value (`print.bind("done")`,
			// `len`), as the interpreter's GDScriptUtilityCallable.
			const StringName name = callable.get_method();
			if (callable.is_custom() && callable.get_object() == nullptr && (Variant::has_utility_function(name) || GDScriptUtilityFunctions::function_exists(name))) {
				return utility_callable(name);
			}
			// A method of a constant object, which the analyser folds
			// `Callable(Inner, &"compare")` into: built once, as its
			// constructor builds it (gdnc::method_callable()).
			if (callable.is_standard() && callable.get_object() != nullptr) {
				const String object = constant_expr(Variant(callable.get_object()));
				if (!object.is_empty()) {
					return cached_method_callable(object, name);
				}
			}
			return String();
		}
		case Variant::SIGNAL: {
			const Signal signal = p_value;
			if (signal.is_null()) {
				return "Variant(Signal())";
			}
			// Of a constant object, folded as Callable() above.
			const String object = signal.get_object() != nullptr ? constant_expr(Variant(signal.get_object())) : String();
			return object.is_empty() ? String() : cached_signal(object, signal.get_name());
		}
		default: {
			return container_identity(p_value) != nullptr ? container_constant(p_value) : embedded_constant(p_value);
		}
	}
}

// A constant Array or Dictionary: one object per container Godot holds, so
// that is_same() answers as it does interpreted. Equal constants that are
// not one object there are not merged.
String ScriptEmitter::container_constant(const Variant &p_value) {
	const void *identity = container_identity(p_value);
	if (const Pair<Variant, String> *known = container_exprs.getptr(identity)) {
		return known->second;
	}
	String expr;
	const SharedConstant *shared = project.shared_constants.getptr(identity);
	if (shared != nullptr && shared->users.has(index)) {
		if (!supported_elements(p_value)) {
			return String();
		}
		const String accessor = vformat("gdnc_script_%d", project.ids[shared->owner]);
		shared_declarations.push_back(vformat("namespace %s {\nconst godot::Variant &shared_constant_%d(); // %s\n}\n", accessor, shared->accessor, class_key(shared->owner)));
		const String owner = vformat("%s::shared_constant_%d()", accessor, shared->accessor);
		expr = first_use("owned", "owned:" + owner, String(), vformat("return &%s;", owner)) + "()";
	} else {
		expr = holds_shared_element(p_value) ? String() : embedded_constant(p_value);
		if (expr.is_empty()) {
			expr = built_constant(p_value);
		}
	}
	if (!expr.is_empty()) {
		container_exprs.insert(identity, { p_value, expr });
	}
	return expr;
}

// Whether built_constant() can build `p_value`: it holds no value only the
// running engine makes.
bool ScriptEmitter::supported_elements(const Variant &p_value) {
	if (p_value.get_type() == Variant::ARRAY) {
		const Array array = p_value;
		for (const Variant &element : array) {
			if (!supported_elements(element)) {
				return false;
			}
		}
		return !container_script(array.get_typed_script()).is_empty();
	}
	if (p_value.get_type() == Variant::DICTIONARY) {
		const Dictionary dictionary = p_value;
		for (const KeyValue<Variant, Variant> &entry : dictionary) {
			if (!supported_elements(entry.key) || !supported_elements(entry.value)) {
				return false;
			}
		}
		return !container_script(dictionary.get_typed_key_script()).is_empty() && !container_script(dictionary.get_typed_value_script()).is_empty();
	}
	const Variant::Type type = p_value.get_type();
	return (type != Variant::OBJECT && type != Variant::RID && type != Variant::CALLABLE && type != Variant::SIGNAL) || !constant_expr(p_value).is_empty();
}

// Whether a container inside `p_value`, at any depth, is an object other
// constants hold too (SharedConstant::is_element()).
bool ScriptEmitter::holds_shared_element(const Variant &p_value) const {
	const auto shared = [&](const Variant &p_element) {
		const void *identity = container_identity(p_element);
		if (identity == nullptr) {
			return false;
		}
		const SharedConstant *found = project.shared_constants.getptr(identity);
		return (found != nullptr && found->is_element()) || holds_shared_element(p_element);
	};
	if (p_value.get_type() == Variant::ARRAY) {
		for (const Variant &element : Array(p_value)) {
			if (shared(element)) {
				return true;
			}
		}
	} else {
		for (const KeyValue<Variant, Variant> &entry : Dictionary(p_value)) {
			if (shared(entry.key) || shared(entry.value)) {
				return true;
			}
		}
	}
	return false;
}

// Whether `p_value` is, or holds, a container typed with a class, an engine's
// or a script's, which var_to_bytes() data cannot keep (it names every class
// EncodedObjectAsID).
static bool has_class_typed_container(const Variant &p_value) {
	if (p_value.get_type() == Variant::ARRAY) {
		const Array array = p_value;
		if (array.get_typed_builtin() == Variant::OBJECT) {
			return true;
		}
		for (const Variant &element : array) {
			if (has_class_typed_container(element)) {
				return true;
			}
		}
	} else if (p_value.get_type() == Variant::DICTIONARY) {
		const Dictionary dictionary = p_value;
		if (dictionary.get_typed_key_builtin() == Variant::OBJECT || dictionary.get_typed_value_builtin() == Variant::OBJECT) {
			return true;
		}
		for (const KeyValue<Variant, Variant> &entry : dictionary) {
			if (has_class_typed_container(entry.key) || has_class_typed_container(entry.value)) {
				return true;
			}
		}
	}
	return false;
}

// The script a typed container's elements have, as the third argument of
// its typed constructor: nil, or the script's expression (empty if it is
// not one the build can name).
String ScriptEmitter::container_script(const Variant &p_script) {
	return p_script.get_type() == Variant::NIL || Ref<Script>(p_script).is_null() ? String("Variant()") : constant_expr(p_script);
}

// A constant Array or Dictionary that cannot be embedded as bytes,
// because it holds resources (`const ALL := [preload("a.tres"), ...]`),
// other values only code can make, or is typed with a script class
// (`const ITEMS: Array[Item] = []`): built element by element, once, on
// first use, with its element types. Unsupported elements or element
// scripts make it unsupported (empty string).
String ScriptEmitter::built_constant(const Variant &p_value) {
	const bool is_array = p_value.get_type() == Variant::ARRAY;
	Vector<String> body;
	if (is_array) {
		const Array array = p_value;
		const String script = container_script(array.get_typed_script());
		if (script.is_empty()) {
			return String();
		}
		body.push_back(array.is_typed() ? vformat("Array value(Array(), %d, StringName(%s), %s);", array.get_typed_builtin(), c_string(container_class(array.get_typed_class_name())), script) : String("Array value;"));
		for (int i = 0; i < array.size(); i++) {
			const String expr = constant_expr(array[i]);
			if (expr.is_empty()) {
				return String();
			}
			// An Array Godot left among packed arrays (may_hold_array()) stays
			// one: push_back() would convert it.
			const bool as_is = array[i].get_type() == Variant::ARRAY && array.is_typed() && array.get_typed_builtin() != Variant::ARRAY;
			body.push_back(as_is ? vformat("value.resize(%d); value[%d] = %s;", i + 1, i, expr) : vformat("value.push_back(%s);", expr));
		}
		if (array.is_read_only()) {
			body.push_back("value.make_read_only();");
		}
	} else {
		const Dictionary dictionary = p_value;
		const String key_script = container_script(dictionary.get_typed_key_script());
		const String value_script = container_script(dictionary.get_typed_value_script());
		if (key_script.is_empty() || value_script.is_empty()) {
			return String();
		}
		body.push_back(dictionary.is_typed() ? vformat("Dictionary value(Dictionary(), %d, StringName(%s), %s, %d, StringName(%s), %s);", dictionary.get_typed_key_builtin(), c_string(container_class(dictionary.get_typed_key_class_name())), key_script, dictionary.get_typed_value_builtin(), c_string(container_class(dictionary.get_typed_value_class_name())), value_script) : String("Dictionary value;"));
		for (const KeyValue<Variant, Variant> &entry : dictionary) {
			const String key = constant_expr(entry.key);
			const String element = constant_expr(entry.value);
			if (key.is_empty() || element.is_empty()) {
				return String();
			}
			body.push_back(vformat("value[%s] = %s;", key, element));
		}
		if (dictionary.is_read_only()) {
			body.push_back("value.make_read_only();");
		}
	}
	// Elements are interned before this, so their functions come first.
	const String code = String("\n\t\t").join(body);
	const String key = vformat("built:%d:%s", interned.size(), code); // Never another's: container_constant().
	return first_use("built", key, constant_to_text(p_value), code + "\n\t\treturn gdnc::intern_value(value);") + "()";
}

// Whether a Fold holds an object (a resource, a class, a singleton) or a
// container typed with a script, which may not be loaded or registered yet
// when the library registers its scripts.
static bool holds_object(const Ref<Fold> &p_fold) {
	if (p_fold->value.get_type() == Variant::OBJECT || has_class_typed_container(p_fold->value)) {
		return true;
	}
	for (const Ref<Fold> &arg : p_fold->args) {
		if (holds_object(arg)) {
			return true;
		}
	}
	return false;
}

// Whether loading a resource `p_fold` holds may load this class's script.
bool ScriptEmitter::loads_this_script(const Ref<Fold> &p_fold) const {
	if (const Resource *resource = Object::cast_to<Resource>(p_fold->value.get_validated_object())) {
		const String file = resource->get_path().get_slice("::", 0);
		if (file.is_empty() || loads_script(project, file, ir.script_path)) {
			return true;
		}
	}
	for (const Ref<Fold> &arg : p_fold->args) {
		if (loads_this_script(arg)) {
			return true;
		}
	}
	return false;
}

// An expression for a constant Godot folded to `p_value` on this machine,
// whose value depends on the machine (gdnc_fold.h): computed on the device
// through the engine calls the analyser made, once, and held as the
// interpreter holds its constants. Its C++ type is constant_expr()'s for
// `p_value`: a double, int64_t or bool, else a Variant. An int, float or
// bool is a global computed when the script registers (ClassInfo::
// init_folded), before any of its code runs, so reading it costs a load,
// unless its recipe holds an object (holds_object()); anything else is
// computed on first use, as an embedded constant is decoded on first use. One
// that reads a preloaded resource's script (Fold::runs_code) is first used as
// the script loads (ClassInfo::load_folded), when the interpreter folds it:
// the game may change the resource later. Where that would load the resource
// while it loads this script itself, it waits for its first use, as the
// preload does (mark_cyclic_preloads()).
String ScriptEmitter::folded_value(const Ref<Fold> &p_fold, const Variant &p_value) {
	const String expr = fold_expr(p_fold);
	if (expr.is_empty()) {
		return String();
	}
	const Variant::Type type = p_value.get_type();
	const bool scalar = type == Variant::BOOL || type == Variant::INT || type == Variant::FLOAT;
	const char *convert = type == Variant::BOOL ? "to_bool" : type == Variant::INT ? "to_int" : "to_float";
	if (scalar && !holds_object(p_fold)) {
		const char *cpp = type == Variant::BOOL ? "bool" : type == Variant::INT ? "int64_t" : "double";
		const String key = vformat("folded:%s:%s", cpp, expr);
		if (!interned_index.has(key)) {
			const int n = interned.size();
			interned_index[key] = n;
			String text = comment_text(fold_to_text(p_fold));
			if (text.length() > 100) {
				text = text.substr(0, 100) + "...";
			}
			interned.push_back(vformat("%s folded_%d = {}; // %s\n", cpp, n, text));
			folded_inits.push_back(vformat("folded_%d = gdnc::%s(%s);", n, convert, expr));
		}
		return vformat("folded_%d", interned_index[key]);
	}
	// A container is one object, as in container_constant().
	const void *identity = container_identity(p_value);
	if (const Pair<Variant, String> *known = identity != nullptr ? container_exprs.getptr(identity) : nullptr) {
		return known->second;
	}
	const String key = identity != nullptr ? vformat("folded:%d:%s", interned.size(), expr) : "folded:" + expr;
	if (identity != nullptr) {
		container_exprs.insert(identity, { p_value, vformat("folded_%d()", interned.size()) });
	}
	const bool made = interned_index.has(key);
	const String read = first_use("folded", key, fold_to_text(p_fold), vformat("return gdnc::intern_value(%s);", expr), 100) + "()";
	if (!made && fold_runs_code(p_fold) && !loads_this_script(p_fold)) {
		folded_loads.push_back(read + ";");
	}
	// A scalar out of a recipe holding an object: computed on first use,
	// then converted at each read.
	return scalar ? vformat("gdnc::%s(%s)", convert, read) : read;
}

// A Variant expression computing `p_fold` as replay_fold() does, or an
// empty string (with the emit failed) if unsupported.
String ScriptEmitter::fold_expr(const Ref<Fold> &p_fold) {
	Vector<String> args;
	for (const Ref<Fold> &arg : p_fold->args) {
		const String expr = fold_expr(arg);
		if (expr.is_empty()) {
			return String();
		}
		args.push_back(expr);
	}
	const String list = String(", ").join(args);
	String expr;
	switch (p_fold->kind) {
		case Fold::VALUE: {
			const String value = constant_expr(p_fold->value);
			if (value.is_empty()) {
				fail(op_line, unsupported_constant(p_fold->value));
				return String();
			}
			return vformat("Variant(%s)", value); // As it is: the analyser's own value.
		}
		case Fold::UTILITY: {
			// Each argument as the function's pointer call takes it, converted
			// as Variant::call_utility_function() converts it (VariantCaster).
			const StringName &name = p_fold->name;
			if (rounds_to_int(name)) {
				expr = vformat("Variant(gdnc::utility::%s(%s))", name, list);
				break;
			}
			const bool vararg = Variant::is_utility_function_vararg(name);
			for (int i = 0; i < args.size(); i++) {
				const Variant::Type type = vararg ? Variant::NIL : Variant::get_utility_function_argument_type(name, i);
				if (type == Variant::FLOAT) {
					args.write[i] = vformat("gdnc::fold_float(%s)", args[i]);
				} else if (type == Variant::INT) {
					args.write[i] = vformat("gdnc::fold_int(%s)", args[i]);
				} else if (type != Variant::NIL) {
					fail(op_line, vformat("folded call of %s() with a %s argument", name, Variant::get_type_name(type)));
					return String();
				}
			}
			expr = vformat("Variant(UtilityFunctions::%s(%s))", godot_cpp_identifier(name), String(", ").join(args));
		} break;
		case Fold::GDSCRIPT_UTILITY:
			expr = vformat("gdnc::fold_gdscript_utility(%s, { %s })", c_string(p_fold->name), list);
			break;
		case Fold::CONSTRUCT:
			expr = vformat("gdnc::fold_construct(%s, { %s })", type_enum(p_fold->type), list);
			break;
		case Fold::OPERATOR:
			expr = vformat("gdnc::fold_operator(Variant::Operator(%d), %s, %s)", (int)p_fold->op, args[0], args.size() > 1 ? args[1] : String(NIL_CONSTANT));
			break;
		case Fold::GET_NAMED:
			expr = vformat("gdnc::fold_get_named(%s, %s)", args[0], cached_name(p_fold->name));
			break;
		case Fold::GET_INDEXED:
			expr = vformat("gdnc::fold_get_indexed(%s, %s)", args[0], args[1]);
			break;
		case Fold::TERNARY:
			expr = vformat("(%s.booleanize() ? %s : %s)", args[0], args[1], args[2]);
			break;
		case Fold::MERGED:
			expr = vformat("gdnc::fold_merged(%s, { %s })", args[0], String(", ").join(args.slice(1)));
			break;
		case Fold::ARRAY:
		case Fold::DICTIONARY: {
			const String empty = constant_expr(p_fold->value);
			if (empty.is_empty()) {
				fail(op_line, unsupported_constant(p_fold->value));
				return String();
			}
			expr = vformat("gdnc::fold_%s(%s, { %s })", p_fold->kind == Fold::ARRAY ? "array" : "dictionary", empty, list);
		} break;
	}
	if (p_fold->debug_check) {
		// The engine's debug builds refuse this step (Fold::debug_check).
		const String debug_value = constant_expr(p_fold->debug_value);
		if (debug_value.is_empty()) {
			fail(op_line, unsupported_constant(p_fold->debug_value));
			return String();
		}
		expr = vformat("(gdnc::DEBUG_BUILD ? Variant(%s) : %s)", debug_value, expr);
	}
	return p_fold->read_only ? vformat("gdnc::fold_read_only(%s)", expr) : expr;
}

// Records `p_text` in `used_names` (see Emitter::emit_script()), with
// `p_how` and the current source line; the first use is kept.
void ScriptEmitter::note_used(const String &p_text, const char *p_how) {
	if (used_names != nullptr && !used_names->has(p_text)) {
		used_names->insert(p_text, vformat("%s at %s:%d", p_how, ir.script_path, current_line));
	}
}

// Records the names inside a constant: a StringName or String itself, a
// NodePath's names and property path ("position:x"), and those inside
// arrays and dictionaries.
void ScriptEmitter::note_constant(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::STRING:
		case Variant::STRING_NAME:
			note_used(p_value, "constant");
			break;
		case Variant::NODE_PATH: {
			const NodePath path = p_value;
			for (int i = 0; i < path.get_name_count(); i++) {
				note_used(path.get_name(i), "node path constant");
			}
			for (int i = 0; i < path.get_subname_count(); i++) {
				note_used(path.get_subname(i), "node path constant");
			}
			break;
		}
		case Variant::ARRAY:
			for (const Variant &element : Array(p_value)) {
				note_constant(element);
			}
			break;
		case Variant::DICTIONARY:
			for (const KeyValue<Variant, Variant> &entry : Dictionary(p_value)) {
				note_constant(entry.key);
				note_constant(entry.value);
			}
			break;
		default:
			break;
	}
}

// `p_name` as error messages show it: a stripped name is not shown (the
// message still gives the .gd file and line).
String ScriptEmitter::message_name(const String &p_name) const {
	return kept(p_name) ? p_name : String("<stripped name>");
}

// Whether `p_name` gets a descriptor and may appear in messages: unless
// it is one of the project's stripped names.
bool ScriptEmitter::kept(const StringName &p_name) const {
	return !project.strip_names || !project.stripped_names.has(p_name);
}

// An expression for the StringName `p_text`, interned once.
String ScriptEmitter::cached_name(const String &p_text) {
	return intern("name", "gdnc::NameConstant", "gdnc::intern_name", p_text);
}

// An expression for the String constant `p_text`, interned once.
String ScriptEmitter::cached_string(const String &p_text) {
	return intern("string", "gdnc::StringConstant", "gdnc::intern_string", p_text);
}

// An expression for the constant Callable of method `p_method` of the
// constant object `p_object` (an expression), built once.
String ScriptEmitter::cached_method_callable(const String &p_object, const StringName &p_method) {
	const String method = cached_name(p_method);
	const String key = "method_callable:" + p_object + ":" + method;
	return first_use("method_callable", key, String(), vformat("return gdnc::intern_value(gdnc::method_callable(%s, %s));", p_object, method)) + "()";
}

// The same for a signal of it.
String ScriptEmitter::cached_signal(const String &p_object, const StringName &p_signal) {
	const String signal = cached_name(p_signal);
	const String key = "signal:" + p_object + ":" + signal;
	return first_use("signal", key, String(), vformat("return gdnc::intern_value(Signal((Object *)(%s), %s));", p_object, signal)) + "()";
}

// An expression for the NodePath constant `p_text` (`$Label`, `^"a/b"`),
// built once from its interned String, so the text is protected with
// the other strings when that is on.
String ScriptEmitter::cached_node_path(const String &p_text) {
	const String key = "node_path:" + p_text;
	if (!interned_index.has(key)) {
		const String string = cached_string(p_text);
		const int n = interned.size();
		interned_index[key] = n;
		interned.push_back(vformat("const Variant &node_path_%d() {\n\tstatic const Variant *value = gdnc::intern_value(NodePath(%s));\n\treturn *value;\n}\n", n, string));
	}
	return vformat("node_path_%d()", interned_index[key]);
}

// The name of the accessor of a constant whose making may run the project's
// code (gdnc::FirstUse), one per `p_key`: `p_make` is the C++ body returning
// it, `p_text` what it is, for a comment of at most `p_length` characters.
String ScriptEmitter::first_use(const char *p_prefix, const String &p_key, const String &p_text, const String &p_make, int p_length) {
	if (!interned_index.has(p_key)) {
		const int n = interned.size();
		interned_index[p_key] = n;
		String text = comment_text(p_text);
		if (text.length() > p_length) {
			text = text.substr(0, p_length) + "...";
		}
		interned.push_back(vformat("const Variant &%s_%d() {%s\n\tstatic gdnc::FirstUse held;\n\treturn held.get([]() -> const Variant * {\n\t\t%s\n\t});\n}\n", p_prefix, n, text.is_empty() ? String() : " // " + text, p_make));
	}
	return vformat("%s_%d", p_prefix, interned_index[p_key]);
}

String ScriptEmitter::intern(const char *p_prefix, const char *p_type, const char *p_function, const String &p_text) {
	if (String(p_prefix) == "name") {
		note_used(p_text, "used by name");
	} else if (String(p_prefix) == "string") {
		note_used(p_text, "string constant");
	}
	const String key = String(p_prefix) + ":" + p_text;
	if (!interned_index.has(key)) {
		const int n = interned.size();
		interned_index[key] = n;
		String text = comment_text(p_text);
		if (text.length() > 60) {
			text = text.substr(0, 60) + "...";
		}
		const bool name_or_string = String(p_prefix) == "name" || String(p_prefix) == "string";
		if (name_or_string && project.protect_key.size() == 32) {
			// Stored XOR-ed, and without the text in the comment. The
			// nonce is unique per constant within the build, and from the
			// script's ID, so adding a script changes no other's code.
			const CharString utf8 = p_text.utf8();
			Vector<uint8_t> bytes;
			bytes.resize(utf8.length());
			memcpy(bytes.ptrw(), utf8.get_data(), utf8.length());
			const uint64_t nonce = (uint64_t(project.ids[index]) << 32) | uint64_t(n);
			protect_bytes(bytes, project.protect_key, nonce);
			Vector<String> values;
			for (uint8_t byte : bytes) {
				values.push_back(itos(byte));
			}
			values.push_back("0"); // Never an empty array.
			interned.push_back(vformat("const %s &%s_%d() { // (protected)\n\tstatic const unsigned char data[] = { %s };\n\tstatic const %s *value = gdnc::intern_protected_%s(data, %d, UINT64_C(%s));\n\treturn *value;\n}\n",
					p_type, p_prefix, n, String(", ").join(values), p_type, p_prefix, bytes.size(), String::num_uint64(nonce)));
		} else {
			interned.push_back(vformat("const %s &%s_%d() { // %s\n\tstatic const %s *value = %s(%s);\n\treturn *value;\n}\n", p_type, p_prefix, n, text, p_type, p_function, c_string(p_text)));
		}
	}
	return vformat("%s_%d()", p_prefix, interned_index[key]);
}

// Any other builtin value (Vector2, Color, Array, Dictionary, packed
// arrays...): embedded as var_to_bytes() data, decoded once at runtime.
// Values that do not survive the round trip (containers holding objects)
// are unsupported.
String ScriptEmitter::embedded_constant(const Variant &p_value) {
	if (has_class_typed_container(p_value)) {
		return String(); // Built instead (built_constant()), with its classes.
	}
	int size = 0;
	if (encode_variant(p_value, nullptr, size) != OK) {
		return String();
	}
	Vector<uint8_t> bytes;
	bytes.resize(size);
	encode_variant(p_value, bytes.ptrw(), size);
	Variant decoded;
	if (decode_variant(decoded, bytes.ptr(), size) != OK || !p_value.hash_compare(decoded)) {
		return String();
	}
	bool read_only = false;
	if (p_value.get_type() == Variant::ARRAY) {
		read_only = Array(p_value).is_read_only();
	} else if (p_value.get_type() == Variant::DICTIONARY) {
		read_only = Dictionary(p_value).is_read_only();
	}
	Vector<String> numbers;
	for (uint8_t byte : bytes) {
		numbers.push_back(itos(byte));
	}
	const String data = String(", ").join(numbers);
	// A container is never another's, however equal: container_constant().
	const String key = container_identity(p_value) != nullptr ? vformat("container %d", constant_data.size()) : data;
	if (!constant_index.has(key)) {
		constant_index[key] = constant_data.size();
		String text = comment_text(constant_to_text(p_value));
		if (text.length() > 100) {
			text = text.substr(0, 100) + "...";
		}
		// Decoded on first use, then held by the accessor, as the
		// other constants are: no lookup per use.
		const int n = constant_data.size();
		constant_data.push_back(vformat("// %s\nconst uint8_t CONSTANT_%d[] = { %s };\nconst Variant &constant_%d() {\n\tstatic const Variant *value = &gdnc::constant(CONSTANT_%d, %d, %s);\n\treturn *value;\n}\n",
				text, n, data, n, n, size, read_only ? "true" : "false"));
	}
	return vformat("constant_%d()", constant_index[key]);
}

// The engine class an address holds as a constant (`Node` in
// `Node.new()`), or an empty name.
StringName ScriptEmitter::native_class_name(const IRAddress &p_address) const {
	if (p_address.mode != Address::CONSTANT) {
		return StringName();
	}
	const GDScriptNativeClass *native = Object::cast_to<GDScriptNativeClass>(p_address.constant.get_validated_object());
	return native != nullptr ? native->get_name() : StringName();
}

// The project class `p_script` extends, or -1 for an engine class.
int ScriptEmitter::base_script(int p_script) const {
	const IRClass &ir_class = project.classes[p_script];
	const int *found = ir_class.base_is_script ? project.index_of_path.getptr(ir_class.base) : nullptr;
	return found != nullptr ? *found : -1;
}

// Whether `p_script` is `p_ancestor` or extends it, at any depth.
bool ScriptEmitter::inherits(int p_script, int p_ancestor) const {
	for (int s = p_script; s >= 0; s = base_script(s)) {
		if (s == p_ancestor) {
			return true;
		}
	}
	return false;
}

// Member `p_member` of the instance storage `p_object` points to, as a C++
// lvalue of its type: Variant members are stored as gdnc::LocalVariant
// (member_storage()) and read through get().
String ScriptEmitter::member_field(const String &p_object, const IRMember &p_member) {
	return vformat("%s->m%d%s", p_object, p_member.index, kind_of(p_member.type) == Kind::VARIANT ? ".get()" : "");
}

// The members `p_script` declares itself: GDScript numbers members
// across the hierarchy, a base's first.
int ScriptEmitter::first_own_member(int p_script) const {
	const int base = base_script(p_script);
	return base >= 0 ? project.classes[base].members.size() : 0;
}

// The function `p_name` as `p_script` sees it: its own, or the nearest
// base's. Returns the defining class (or -1) and the function's index.
int ScriptEmitter::find_function(int p_script, const StringName &p_name, int &r_function) const {
	for (int s = p_script; s >= 0; s = base_script(s)) {
		const Vector<IRFunction> &functions = project.classes[s].functions;
		for (int i = 0; i < functions.size(); i++) {
			if (functions[i].name == p_name) {
				r_function = i;
				return s;
			}
		}
	}
	r_function = -1;
	return -1;
}

// `gdnc_script_<s>::fn<k>_<name>` for function `p_function` of class `p_script`.
String ScriptEmitter::qualified_symbol(int p_script, int p_function) const {
	return vformat("gdnc_script_%d::%s", project.ids[p_script], function_symbol(p_script, p_function));
}

// The name the bridge registers project class `p_script` under
// (ClassInfo::path): a script's file, or an inner class's fully
// qualified name.
String ScriptEmitter::class_key(int p_script) const {
	const IRClass &ir_class = project.classes[p_script];
	return ir_class.is_inner ? ir_class.path : ir_class.script_path;
}

// Whether project class `p_script` is an inner class of this one, at any depth.
bool ScriptEmitter::is_own_inner_class(int p_script) const {
	return project.classes[p_script].path.begins_with(ir.path + "::");
}

// An expression for the GDNCScript of project class `p_script`: the
// loaded resource for a script file, and for an inner class, which has
// no file, one the bridge creates once (gdnc::intern_compiled_script()).
String ScriptEmitter::inner_script_expr(int p_script) {
	// Its header, for its class_info: a class named only inside a constant
	// Array or Dictionary (`const ALL = [Sword]`) is not otherwise included.
	if (p_script != index && !extra_includes.has(p_script)) {
		extra_includes.push_back(p_script);
	}
	return first_use("inner_script", vformat("inner:%d", p_script), project.classes[p_script].path, vformat("return gdnc::intern_compiled_script(&gdnc_script_%d::class_info);", project.ids[p_script])) + "()";
}

// An ArgDesc initialiser (class_info.h) for a parameter, return value or
// signal argument.
// Stripped builds leave parameter names out: only reflection shows them.
String ScriptEmitter::arg_desc(const PropertyInfo &p_info) const {
	return vformat("{ %s, Variant::Type(%d), %s, %d, %s, %d }", c_string(project.strip_names ? String() : p_info.name), (int)p_info.type, c_string(p_info.class_name), (int)p_info.hint, c_string(p_info.hint_string), (int64_t)p_info.usage);
}

// The signature part of a MethodDesc initialiser: args, default_args,
// return_value, flags, from the function's MethodInfo.
String ScriptEmitter::method_signature(const MethodInfo *p_info) {
	if (p_info == nullptr) {
		return "{}, {}, {}, 0";
	}
	Vector<String> args;
	for (const PropertyInfo &arg : p_info->arguments) {
		args.push_back(arg_desc(arg));
	}
	// shortcut: if a default value cannot be generated (an object
	// without a file), none are listed; the call itself is unaffected.
	Vector<String> defaults;
	for (const Variant &value : p_info->default_arguments) {
		const String expr = constant_expr(value);
		if (expr.is_empty()) {
			defaults.clear();
			break;
		}
		defaults.push_back(vformat("[]() -> Variant { return %s; }", expr));
	}
	return vformat("{ %s }, { %s }, %s, %d", String(", ").join(args), String(", ").join(defaults), arg_desc(p_info->return_val), (int64_t)p_info->flags);
}

// The C++ name of function `p_function` of project script `p_script`:
// fn<n>_<GDScript name> (fn3_implicit_new for @implicit_new), so native
// debuggers and profilers show the GDScript function; just fn<n> for a
// name that is not ASCII.
String ScriptEmitter::function_symbol(int p_script, int p_function) const {
	const String name = String(project.classes[p_script].functions[p_function].name).trim_prefix("@");
	return name.is_valid_ascii_identifier() ? vformat("fn%d_%s", p_function, name) : vformat("fn%d", p_function);
}

// The index of the project script `p_address` refers to: this script for
// the `class` address, the script held by a constant of type GDScript, or
// -1 for anything else.
int ScriptEmitter::script_index(const IRAddress &p_address) const {
	if (p_address.mode == Address::CLASS) {
		return index;
	}
	if (p_address.mode != Address::CONSTANT) {
		return -1;
	}
	const Script *script = Object::cast_to<Script>(p_address.constant.get_validated_object());
	const int *found = script != nullptr ? project.index_of_path.getptr(script_name(script)) : nullptr;
	return found != nullptr ? *found : -1;
}

// Emits `p_direct`, an access straight to a member of the project script
// `p_script`. If that script's file fails to load where its engine lacks a
// class it names (template_load_failures()), it has no members there: then
// `p_by_name`, which finds none on the script object, runs instead.
bool ScriptEmitter::emit_unless_failed(int p_script, const std::function<bool()> &p_by_name, const std::function<bool()> &p_direct) {
	const String &file = project.classes[p_script].script_path;
	const int *file_class = project.index_of_path.getptr(file);
	bool may_fail = false;
	if (file != ir.script_path && file_class != nullptr) {
		for (const String &entry : project.classes[*file_class].load_errors) {
			may_fail = may_fail || entry.begins_with("P");
		}
	}
	if (!may_fail) {
		return p_direct();
	}
	if (!extra_includes.has(p_script)) {
		extra_includes.push_back(p_script);
	}
	line("{");
	depth++;
	line(vformat("static const bool failed = gdnc::script_failed(&gdnc_script_%d::class_info);", project.ids[p_script]));
	line("if (failed) {");
	depth++;
	const bool by_name = p_by_name();
	depth--;
	line("} else {");
	depth++;
	const bool direct = p_direct();
	depth--;
	line("}");
	depth--;
	line("}");
	return by_name && direct;
}

// The project script a type names (`var x: Helper`), or -1.
int ScriptEmitter::script_type_index(const GDScriptDataType &p_type) const {
	if ((p_type.kind != GDScriptDataType::SCRIPT && p_type.kind != GDScriptDataType::GDSCRIPT) || p_type.script_type == nullptr) {
		return -1;
	}
	const int *found = project.index_of_path.getptr(script_name(p_type.script_type));
	return found != nullptr ? *found : -1;
}

// `&gdnc_script_<n>::class_info` for a type naming a project script,
// for the runtime's script checks; fails (and returns an empty string)
// for any other script type.
String ScriptEmitter::script_class(const GDScriptDataType &p_type) {
	const int script = script_type_index(p_type);
	if (script < 0) {
		fail(op_line, vformat("type %s, which is not a script of the project", type_to_text(p_type)));
		return String();
	}
	// Its header, for its class_info: a script named only in a type
	// (`Dictionary[ObstacleDef, Node3D]`) is not otherwise included.
	if (script != index && !extra_includes.has(script)) {
		extra_includes.push_back(script);
	}
	return vformat("&gdnc_script_%d::class_info", project.ids[script]);
}

bool ScriptEmitter::is_script_type(const GDScriptDataType &p_type) {
	return p_type.kind == GDScriptDataType::SCRIPT || p_type.kind == GDScriptDataType::GDSCRIPT;
}

// The static variable `p_name` as `p_script` sees it (its own or a
// base's), with the class that declares it in `r_script`.
const IRMember *ScriptEmitter::find_static(int p_script, const String &p_name, int &r_script) const {
	for (int s = p_script; s >= 0; s = base_script(s)) {
		for (const IRMember &member : project.classes[s].statics) {
			if (String(member.name) == p_name) {
				r_script = s;
				return &member;
			}
		}
	}
	return nullptr;
}

// The C++ lvalue of static variable `p_static` of project script `p_script`.
String ScriptEmitter::static_variable(int p_script, uint32_t p_static) const {
	return vformat("gdnc_script_%d::statics->s%d", project.ids[p_script], p_static);
}

// Stores `p_value` (held as `p_value_kind`) in static variable `p_static`
// of project script `p_script`, as store() does for a variable.
String ScriptEmitter::store_static(int p_script, uint32_t p_static, const String &p_value, Kind p_value_kind) const {
	const String target = static_variable(p_script, p_static);
	const Kind kind = kind_of(project.classes[p_script].statics[p_static].type);
	if (kind == Kind::VARIANT) {
		return is_nil_value(p_value) ? vformat("gdnc::clear(%s);", target) : vformat("gdnc::assign(%s, %s);", target, p_value);
	}
	return vformat("%s = %s;", target, through_variant(p_value, p_value_kind, kind));
}

// A global of the project (an autoload singleton such as `GameState`):
// write_store_global() refers to it by its index in the compiler's
// global array, which only the compiling engine knows, so the index is
// turned back into the name here and the value read by name at runtime.
bool ScriptEmitter::emit_store_global(const IROp &p_op, bool p_by_index) {
	StringName name = text(p_op, "global");
	if (p_by_index) {
		const int global_index = text(p_op, "global").to_int();
		name = StringName();
		for (const KeyValue<StringName, int> &global : GDScriptLanguage::get_singleton()->get_global_map()) {
			if (global.value == global_index) {
				name = global.key;
			}
		}
		if (name == StringName()) {
			return fail(p_op.line, vformat("global #%d, which the compiler does not know", global_index));
		}
	}
	line("{");
	depth++;
	line(vformat("static const Variant *const global = gdnc::global_slot(%s);", cached_name(name)));
	line(store(address(p_op, "target"), "*global"));
	depth--;
	line("}");
	return true;
}

// get_static_variable / set_static_variable: this script's or another
// project script's static variable, by index, in place.
bool ScriptEmitter::emit_static_variable(const IROp &p_op, bool p_set) {
	const int script = script_index(address(p_op, "class"));
	const int64_t static_index = text(p_op, "index").to_int();
	if (script < 0 || static_index < 0 || static_index >= project.classes[script].statics.size()) {
		return fail(p_op.line, "static variable of a script outside the project");
	}
	if (p_set) {
		const IRAddress &value = address(p_op, "value");
		line(store_static(script, static_index, read(value), kind_of(value.type)));
	} else {
		line(store(address(p_op, "target"), static_variable(script, static_index)));
	}
	return true;
}

// get_named/set_named on a project script (`Helper.count`): its static
// variable, read in place. A set converts the value as GDScript::_set()
// does, through the script's set_static_<n>(), unless the value already
// has the variable's type.
// Constants are already folded to values by Godot's compiler; any other
// name is the Script object's property (emit_object_named()).
bool ScriptEmitter::emit_script_named(const IROp &p_op, int p_script, bool p_set) {
	const String name = text(p_op, "name");
	if (!p_set) {
		// An inner class of that script (`Outer.Inner`), which a script that
		// failed to load has too, though without members.
		for (const String &inner_name : project.classes[p_script].inner_classes) {
			const int *inner = project.index_of_path.getptr(inner_name);
			if (inner != nullptr && inner_name.ends_with("::" + name)) {
				line(store(address(p_op, "target"), inner_script_expr(*inner)));
				return true;
			}
		}
	}
	return emit_unless_failed(p_script, [&]() { return emit_object_named(p_op, p_set); }, [&]() { return emit_script_member(p_op, p_script, p_set); });
}

// emit_script_named() of a script that loaded, but for its inner classes.
bool ScriptEmitter::emit_script_member(const IROp &p_op, int p_script, bool p_set) {
	const String name = text(p_op, "name");
	// A member of the engine's own class comes before the script's names
	// (Object::get() and set(), then GDScript::_get() and _set()).
	if (name != "new" && GDScript::get_gdtype_static().members().has(name)) {
		return emit_object_named(p_op, p_set);
	}
	if (!p_set) {
		// A static function, as a Callable (GDScript::_get()).
		int function = -1;
		const int function_owner = find_function(p_script, StringName(name), function);
		if (function_owner >= 0 && project.classes[function_owner].functions[function].is_static) {
			if (function_owner != index && !extra_includes.has(function_owner)) {
				extra_includes.push_back(function_owner);
			}
			note_used(name, "function used as a Callable");
			line(store(address(p_op, "target"), vformat("gdnc::make_static_callable(%s, &gdnc_script_%d::class_info, %s, %d)", qualified_symbol(function_owner, function), project.ids[function_owner], c_string(name), project.classes[function_owner].functions[function].params.size())));
			return true;
		}
	}
	if (!p_set && name == "new") {
		// The constructor as a Callable (`Inner.new`), as GDScript::_get()
		// answers it.
		line(store(address(p_op, "target"), vformat("gdnc::make_script_new_callable(gdnc::as_variant(%s))", read(address(p_op, "source")))));
		return true;
	}
	int owner = -1; // The class declaring the variable: this one or a base.
	const IRMember *variable = find_static(p_script, name, owner);
	if (variable == nullptr) {
		// Not the script's own: the Script resource's property
		// (`source_code`, `resource_path`), as GDScript::_get() and _set()
		// leave it to Object.
		return emit_object_named(p_op, p_set);
	}
	const Vector<IRFunction> &functions = project.classes[owner].functions;
	if (!p_set) {
		// Through the getter if it has one, as GDScript::_get().
		int getter = -1;
		for (int i = 0; variable->getter != StringName() && i < functions.size(); i++) {
			getter = functions[i].name == variable->getter ? i : getter;
		}
		if (getter >= 0) {
			line("{");
			depth++;
			line("GDExtensionCallError call_error = {};");
			line("gdnc::LocalVariant value;");
			line(vformat("%s(nullptr, nullptr, 0, &value.get(), call_error);", qualified_symbol(owner, getter)));
			const IRAddress &target = address(p_op, "target");
			line(store(target, read_local_variant("value", is_variable(target) ? kind_of(target.type) : Kind::VARIANT)));
			depth--;
			line("}");
		} else {
			line(store(address(p_op, "target"), static_variable(owner, variable->index)));
		}
		return true;
	}
	const IRAddress &source = address(p_op, "source");
	const Kind kind = kind_of(variable->type);
	// A setter always runs through set_static_<n>(), which calls it.
	const bool exact = variable->setter == StringName() && (variable->type.kind == GDScriptDataType::VARIANT || (kind != Kind::VARIANT && kind == kind_of(source.type)) || (variable->type.kind == GDScriptDataType::BUILTIN && !is_typed_container(variable->type) && source.type.kind == GDScriptDataType::BUILTIN && source.type.builtin_type == variable->type.builtin_type && !may_hold_array(source)));
	if (exact) {
		line(store_static(owner, variable->index, read(source), kind_of(source.type)));
		return true;
	}
	line(vformat("if (!gdnc_script_%d::set_static_%d(gdnc::as_variant(%s))) {", project.ids[owner], variable->index, read(source)));
	depth++;
	// OPCODE_SET_NAMED's message, the value's type as _get_var_type() names
	// it; release goes on without the assignment.
	line(fail_runtime_or(vformat("vformat(\"Invalid assignment of property or key '%%s' with value of type '%%s' on a base object of type 'GDScript'.\", %s, gdnc::debug_type_name(gdnc::as_variant(%s)))", string_expr(message_name(name)), read(source)), ""));
	depth--;
	line("}");
	return true;
}

// A utility function as a Callable: an interned UtilityCallableInfo whose
// call function makes the call as Variant::call_utility_function() (an
// engine function) or GDScriptUtilityFunctions (one of GDScript's) does,
// with their checks and errors (gdnc::check_utility_call()).
String ScriptEmitter::utility_callable(const StringName &p_name) {
	const String key = "utility:" + String(p_name);
	if (!interned_index.has(key)) {
		const bool gdscript = GDScriptUtilityFunctions::function_exists(p_name);
		String body;
		int argc = 0;
		if (gdscript) {
			argc = GDScriptUtilityFunctions::get_function_argument_count(p_name);
			body = vformat("gdnc::call_gdscript_utility(gdnc::GDScriptUtility::%s, p_args, p_argc, r_ret, r_error);", String(p_name).to_upper());
		} else if (Variant::is_utility_function_vararg(p_name)) {
			// str() writes a String, not a Variant; the others a Variant or nothing.
			const bool gives_string = Variant::get_utility_function_return_type(p_name) == Variant::STRING;
			body = vformat("if (!gdnc::check_utility_call(%s, p_args, p_argc, nullptr, 0, r_ret, r_error)) { return; } static gdnc::UtilityCache cache = { %s, INT64_C(%d), nullptr }; %sgdnc::call_utility(cache, reinterpret_cast<const void *const *>(p_args), p_argc, &%s);%s",
					c_string(p_name), c_string(p_name), (int64_t)Variant::get_utility_function_hash(p_name), gives_string ? "String text; " : "", gives_string ? "text" : "r_ret", gives_string ? " r_ret = text;" : "");
		} else {
			argc = Variant::get_utility_function_argument_count(p_name);
			Vector<String> types;
			Vector<String> arguments;
			for (int i = 0; i < argc; i++) {
				types.push_back(type_enum(Variant::get_utility_function_argument_type(p_name, i)));
				arguments.push_back(vformat("*p_args[%d]", i));
			}
			const String call = p_name == StringName("is_instance_valid") ? String("gdnc::is_instance_valid(*p_args[0])")
					: rounds_to_int(p_name) ? vformat("gdnc::utility::%s(*p_args[0])", p_name)
					: vformat("UtilityFunctions::%s(%s)", godot_cpp_identifier(p_name), String(", ").join(arguments));
			body = vformat("static const Variant::Type types[] = { %s }; if (!gdnc::check_utility_call(%s, p_args, p_argc, types, %d, r_ret, r_error)) { return; } %s",
					types.is_empty() ? String("Variant::NIL") : String(", ").join(types), c_string(p_name), argc,
					Variant::has_utility_function_return_value(p_name) ? vformat("r_ret = %s;", call) : vformat("%s; r_ret = Variant();", call));
		}
		const int n = interned.size();
		interned_index[key] = n;
		interned.push_back(vformat("const Variant &utility_%d() { // %s\n\tstatic const gdnc::UtilityCallableInfo info = { %s, %s, %d, [](const Variant **p_args, int p_argc, Variant &r_ret, GDExtensionCallError &r_error) { %s } };\n\tstatic const Variant *value = gdnc::intern_value(gdnc::make_utility_callable(&info));\n\treturn *value;\n}\n",
				n, String(p_name), c_string(p_name), gdscript ? "true" : "false", argc, body));
	}
	return vformat("utility_%d()", interned_index[key]);
}

// What an unsupported constant is, for the error message.
String ScriptEmitter::unsupported_constant(const Variant &p_value) {
	return vformat("constant of type %s", Variant::get_type_name(p_value.get_type()));
}

// A C++ expression reading `p_address`, or an empty string if unsupported.
String ScriptEmitter::read(const IRAddress &p_address) {
	const Kind kind = kind_of(p_address.type);
	switch (p_address.mode) {
		case Address::SELF:
			return "self_variant.get()";
		case Address::MEMBER:
			for (const IRMember &member : ir.members) {
				if (member.index == p_address.slot) {
					return member_field("self", member);
				}
			}
			fail(op_line, vformat("member %d", p_address.slot));
			return String();
		case Address::CONSTANT: {
			if (is_value_literal(p_address)) {
				return value_literal(p_address.constant);
			}
			const String expr = p_address.fold.is_valid() ? folded_value(p_address.fold, p_address.constant) : constant_expr(p_address.constant);
			if (expr.is_empty()) {
				fail(op_line, unsupported_constant(p_address.constant));
			}
			return expr;
		}
		case Address::LOCAL_VARIABLE:
			return vformat("l%d_%s", p_address.slot, variable_suffix(Address::LOCAL_VARIABLE, p_address.slot, kind));
		case Address::FUNCTION_PARAMETER: {
			const int position = param_position(p_address.slot);
			if (position < 0) {
				fail(op_line, "parameter address");
				return String();
			}
			return vformat("p%d", position);
		}
		case Address::TEMPORARY:
			if (const InPlace *variable = in_place.getptr(p_address.slot)) {
				return vformat("(*%s)", variable->pointer);
			}
			if (const String *lent = lent_temporaries.getptr(p_address.slot)) {
				return vformat("(*%s)", *lent);
			}
			return vformat("t%d_%s", p_address.slot, kind_suffix(kind));
		case Address::NIL:
			return "Variant()";
		case Address::CLASS:
			// The script itself, as `new()` in a static function reaches it.
			return inner_script_expr(index);
	}
	fail(op_line, "address");
	return String();
}

// read(), where a value of the address's own kind is wanted: a constant
// of a value type as value_literal(), or read in place from its Variant
// (gdnc::to_value()).
String ScriptEmitter::read_native(const IRAddress &p_address) {
	const Kind kind = kind_of(p_address.type);
	if (p_address.mode != Address::CONSTANT || !is_value(kind)) {
		return read(p_address);
	}
	const String literal = own_literal(p_address);
	return !literal.is_empty() ? literal : vformat("gdnc::to_value<%s>(%s)", cpp_type(kind), read(p_address));
}

// A C++ lvalue for `p_address`; empty for NIL (the value is discarded).
String ScriptEmitter::write(const IRAddress &p_address) {
	switch (p_address.mode) {
		case Address::MEMBER:
		case Address::LOCAL_VARIABLE:
		case Address::FUNCTION_PARAMETER:
		case Address::TEMPORARY:
			return read(p_address);
		case Address::NIL:
			return String();
		default:
			fail(op_line, "assignment target");
			return String();
	}
}

// Whether `p_address` is a variable stored as a Variant.
bool ScriptEmitter::is_variant_variable(const IRAddress &p_address) {
	switch (p_address.mode) {
		case Address::MEMBER:
		case Address::LOCAL_VARIABLE:
		case Address::FUNCTION_PARAMETER:
		case Address::TEMPORARY:
			return kind_of(p_address.type) == Kind::VARIANT;
		default:
			return false;
	}
}

bool ScriptEmitter::is_counted_variable(const IRAddress &p_address) {
	const GDScriptDataType &type = p_address.type;
	return is_variant_variable(p_address) && type.has_type() && (type.kind != GDScriptDataType::BUILTIN || !is_trivial_type(type.builtin_type));
}

// `target = value;`, or just `value;` when the target is discarded.
// A Variant target goes through gdnc::assign/clear, which work in place
// for values without reference counts.
String ScriptEmitter::store(const IRAddress &p_target, const String &p_value) {
	const String target = write(p_target);
	if (target.is_empty()) {
		return p_value + ";";
	}
	if (is_variant_variable(p_target)) {
		if (is_nil_value(p_value)) {
			return vformat("gdnc::clear(%s);", target);
		}
		// Into a counted variable, the copy skips the inline test for values
		// without reference counts.
		return vformat(is_counted_variable(p_target) ? "gdnc::assign_to_counted(%s, %s);" : "gdnc::assign(%s, %s);", target, p_value);
	}
	return vformat("%s = %s;", target, p_value);
}

// store() of the Variant `p_variant` (a local, moved from): read as a
// native target's kind (read_local_variant_expr()), whose inline test
// takes a value of that type without godot-cpp's conversion.
String ScriptEmitter::store_variant(const IRAddress &p_target, const String &p_variant) {
	const Kind kind = kind_of(p_target.type);
	return store(p_target, is_native(kind) ? read_local_variant_expr(p_variant, kind) : vformat("std::move(%s)", p_variant));
}

// As the interpreter's OPCODE_CALL_RETURN in debug builds: the result of
// a call made by name must not be a coroutine's state, which must be
// awaited.
void ScriptEmitter::emit_function_state_check(const String &p_result) {
	line("#ifdef DEBUG_ENABLED");
	line(vformat("if (gdnc::is_function_state(%s)) {", p_result));
	depth++;
	line(fail_runtime("String(\"Trying to call an async function without \\\"await\\\".\")"));
	depth--;
	line("}");
	line("#endif");
}

// A `const Variant *` to argument `p_arg` (number `p_index`): a Variant
// variable itself; a plain value as a Variant `aN` built in place
// (gdnc::LocalVariant); anything else by reference, to a constant in
// place (String and StringName constants hold their Variant,
// gdnc::Constant) or to a converted value, which lives as long as it
// (the interpreter passes its operands' addresses too).
String ScriptEmitter::variant_argument(const IRAddress &p_arg, int p_index) {
	if (is_variant_variable(p_arg)) {
		return "&" + read(p_arg);
	}
	if (p_arg.mode == Address::SELF) {
		line(self_variant(vformat("a%d", p_index)));
		return vformat("&a%d.get()", p_index);
	}
	const Kind kind = kind_of(p_arg.type);
	if (is_scalar(kind)) {
		line(vformat("const gdnc::LocalVariant a%d{ %s(%s) };", p_index, cpp_type(kind), read(p_arg)));
		return vformat("&a%d.get()", p_index);
	}
	// A value literal too (other constants may be Variants already).
	if (is_value(kind) && is_trivial_type(builtin_type_of(kind)) && (is_variable(p_arg) || (p_arg.mode == Address::CONSTANT && is_value_literal(p_arg)))) {
		line(vformat("const gdnc::LocalVariant a%d{ %s, %s };", p_index, variant_type_enum(kind), read(p_arg)));
		return vformat("&a%d.get()", p_index);
	}
	line(vformat("const Variant &a%d = gdnc::as_variant(%s);", p_index, read(p_arg)));
	return vformat("&a%d", p_index);
}

// Declares `p_name` as a gdnc::LocalVariant holding `self`'s object, which
// the function may have freed: a copy of the Variant it began with.
String ScriptEmitter::self_variant(const String &p_name) {
	return vformat("gdnc::LocalVariant %s; %s = self_variant.get();", p_name, p_name);
}

// Declares `p_name` as a Variant holding `p_address`'s value, for reading:
// a gdnc::LocalVariant for int, float and bool (no engine calls).
String ScriptEmitter::value_variant(const String &p_name, const IRAddress &p_address) {
	if (p_address.mode == Address::SELF) {
		return self_variant(p_name);
	}
	const Kind kind = kind_of(p_address.type);
	if (is_scalar(kind)) {
		return vformat("const gdnc::LocalVariant %s{ %s(%s) };", p_name, cpp_type(kind), read(p_address));
	}
	// A vector, colour... written into the Variant in place, as
	// variant_argument() does, not made by godot-cpp (an engine call).
	if (is_value(kind) && is_trivial_type(builtin_type_of(kind)) && (is_variable(p_address) || (p_address.mode == Address::CONSTANT && is_value_literal(p_address)))) {
		return vformat("const gdnc::LocalVariant %s{ %s, %s };", p_name, variant_type_enum(kind), read(p_address));
	}
	return vformat("const Variant &%s = gdnc::as_variant(%s);", p_name, read(p_address));
}

// `p_address`'s value as a Variant for one expression (an operand): a
// plain value built in place in a gdnc::LocalVariant temporary, which
// lives to the end of the statement, not by godot-cpp (the copy and the
// destruction of its Variant are calls); anything else as as_variant().
String ScriptEmitter::variant_operand(const IRAddress &p_address) {
	const Kind kind = kind_of(p_address.type);
	if (!is_variant_variable(p_address) && is_scalar(kind)) {
		return vformat("gdnc::LocalVariant(%s(%s)).get()", cpp_type(kind), read(p_address));
	}
	if (is_value(kind) && is_trivial_type(builtin_type_of(kind)) && (is_variable(p_address) || (p_address.mode == Address::CONSTANT && is_value_literal(p_address)))) {
		return vformat("gdnc::LocalVariant(%s, %s).get()", variant_type_enum(kind), read(p_address));
	}
	return vformat("gdnc::as_variant(%s)", read(p_address));
}

// The value of a gdnc::LocalVariant named `p_name`, for a target of `p_kind`.
// `p_move`: the local is discarded next, so a Variant moves out of it
// (a swap: no engine call to copy it, or to destroy it twice).
String ScriptEmitter::read_local_variant(const String &p_name, Kind p_kind, bool p_move) {
	switch (p_kind) {
		case Kind::INT:
			return vformat("gdnc::to_int(%s.get())", p_name);
		case Kind::FLOAT:
			return vformat("gdnc::to_float(%s.get())", p_name);
		case Kind::BOOL:
			return vformat("gdnc::to_bool(%s.get())", p_name);
		default:
			if (is_value(p_kind)) {
				return vformat("gdnc::to_value<%s>(%s.get())", cpp_type(p_kind), p_name);
			}
			return p_move ? vformat("std::move(%s.get())", p_name) : p_name + ".get()";
	}
}

// Whether default value `p_value` of a parameter of type `p_parameter`
// (NIL: a Variant parameter) is one default_argument() passes: an int,
// float, bool, math value, String or StringName of the parameter's own
// type, null for an object parameter, or nil, an int, float or bool for a
// Variant parameter.
bool ScriptEmitter::can_pass_default(Variant::Type p_parameter, const Variant &p_value) {
	const Variant::Type type = p_value.get_type();
	const bool scalar = type == Variant::INT || type == Variant::FLOAT || type == Variant::BOOL;
	if (p_parameter == Variant::NIL) {
		return type == Variant::NIL || scalar;
	}
	if (p_parameter == Variant::OBJECT) {
		return type == Variant::NIL;
	}
	const bool plain = scalar || is_value(kind_of_builtin(type)) || type == Variant::STRING || type == Variant::STRING_NAME;
	return plain && type == p_parameter;
}

// Declares argument `aN` (`p_index`) holding default `p_value` for a
// parameter of type `p_parameter`, as can_pass_default() allows, and
// returns a pointer to it for the engine's pointer calls: the plain
// value, the interned String or StringName, a null object pointer, or a
// Variant for a Variant parameter.
String ScriptEmitter::default_argument(Variant::Type p_parameter, const Variant &p_value, int p_index) {
	if (p_parameter == Variant::NIL) {
		if (p_value.get_type() == Variant::NIL) {
			return "&gdnc::nil_variant.get()";
		}
		line(vformat("const gdnc::LocalVariant a%d{ %s(%s) };", p_index, cpp_type(kind_of_builtin(p_value.get_type())), constant_expr(p_value)));
		return vformat("&a%d.get()", p_index);
	}
	if (p_parameter == Variant::OBJECT) {
		line(vformat("const GDExtensionObjectPtr a%d = nullptr;", p_index));
	} else if (p_parameter == Variant::STRING || p_parameter == Variant::STRING_NAME) {
		line(vformat("const %s &a%d = %s;", Variant::get_type_name(p_parameter), p_index, constant_expr(p_value)));
	} else if (is_value(kind_of_builtin(p_parameter))) {
		// A value_literal(), or a Variant constant (embedded_constant()).
		const String literal = value_literal(p_value);
		line(vformat("const %s a%d = %s;", cpp_type(kind_of_builtin(p_parameter)), p_index, !literal.is_empty() ? literal : read_local_variant_expr(constant_expr(p_value), kind_of_builtin(p_parameter))));
	} else {
		line(vformat("const %s a%d = %s;", cpp_type(kind_of_builtin(p_parameter)), p_index, constant_expr(p_value)));
	}
	return vformat("&a%d", p_index);
}

// Emits a Variant `aN` for each argument that is not already a Variant
// variable and returns the expression for the `const Variant **` argument
// array. Variables are passed by address, as the interpreter passes its
// stack slots; plain values (int, float, bool, Vector2...) are built in
// place (gdnc::LocalVariant), where a godot-cpp Variant would cost an
// engine call to construct and another to destroy.
String ScriptEmitter::argument_array(const Vector<IRAddress> &p_args) {
	if (p_args.is_empty()) {
		return "nullptr";
	}
	Vector<String> pointers;
	for (int i = 0; i < p_args.size(); i++) {
		pointers.push_back(variant_argument(p_args[i], i));
	}
	line(vformat("const Variant *args[] = { %s };", String(", ").join(pointers)));
	return "args";
}

const IRAddress &ScriptEmitter::address(const IROp &p_op, const char *p_key) {
	static const IRAddress nil;
	const IRField *field = find_field(p_op, p_key);
	return field != nullptr ? field->address : nil;
}

const GDScriptDataType &ScriptEmitter::type_of(const IROp &p_op, const char *p_key) {
	static const GDScriptDataType none;
	const IRField *field = find_field(p_op, p_key);
	return field != nullptr ? field->type : none;
}

String ScriptEmitter::text(const IROp &p_op, const char *p_key) {
	const IRField *field = find_field(p_op, p_key);
	return field != nullptr ? field->text : String();
}

const Vector<IRAddress> &ScriptEmitter::list(const IROp &p_op, const char *p_key) {
	static const Vector<IRAddress> empty;
	const IRField *field = find_field(p_op, p_key);
	return field != nullptr ? field->list : empty;
}

// Whether `p_address` is a variable the generated code can take the
// address of and write to (not self, a constant or nil).
bool ScriptEmitter::is_variable(const IRAddress &p_address) {
	return p_address.mode == Address::MEMBER || p_address.mode == Address::LOCAL_VARIABLE || p_address.mode == Address::FUNCTION_PARAMETER || p_address.mode == Address::TEMPORARY;
}

// An lvalue holding `p_address` as native `p_kind`, for the engine's
// pointer functions: the variable itself, or a copy declared as `p_name`
// (constants, and values held as another kind).
String ScriptEmitter::native_lvalue(const IRAddress &p_address, Kind p_kind, const String &p_name) {
	if (is_variable(p_address) && kind_of(p_address.type) == p_kind) {
		return read(p_address);
	}
	const Kind kind = kind_of(p_address.type);
	line(vformat("%s %s = %s;", cpp_type(p_kind), p_name, is_scalar(kind) && is_scalar(p_kind) ? scalar_conversion(read(p_address), kind, p_kind) : read_native(p_address)));
	return p_name;
}

} // namespace gdnc::emitter_internal
