// ScriptEmitter: members and properties (of compiled scripts directly, of
// engine objects through their getters and setters, by name otherwise),
// and signals. See gdnc_emitter_internal.h.

#include "gdnc_emitter_internal.h"
#include "gdnc_self_members.h"

namespace gdnc::emitter_internal {

// Opens the direct path of an access to engine property `p_name` of an
// object of engine class `p_class`, which reads it into `p_value` or
// writes `p_value` to it: a ptrcall of its getter or setter, as
// hand-written C++ would make, instead of the lookup by name the
// interpreter makes (Object::get()/set(), which end in that same
// getter or setter). The runtime takes it only where it is exact
// (gdnc::get_native_property()); otherwise it runs the lookup by name,
// which the caller emits next, before close_native_property(). Returns
// false, having emitted nothing, where no direct path applies: values
// property_storage() cannot hold. An indexed property's accessor takes its
// index first (gdnc::get_indexed_property()).
// The getter or setter of engine property `p_name` of class `p_class`
// when open_native_property() can call it directly, or null.
const MethodBind *ScriptEmitter::native_property_bind(const StringName &p_class, const StringName &p_name, bool p_set, const IRAddress &p_value) {
	if (p_class == StringName() || !ClassDB::class_exists(p_class)) {
		return nullptr;
	}
	bool exists = false;
	const bool indexed = ClassDB::get_property_index(p_class, p_name, &exists) >= 0;
	if (!exists) {
		return nullptr;
	}
	const StringName accessor = p_set ? ClassDB::get_property_setter(p_class, p_name) : ClassDB::get_property_getter(p_class, p_name);
	const MethodBind *bind = accessor == StringName() ? nullptr : ClassDB::get_method(p_class, accessor);
	if (bind == nullptr || bind->is_vararg() || bind->is_static() || bind->get_argument_count() != (p_set ? 1 : 0) + (indexed ? 1 : 0) || bind->has_return() == p_set) {
		return nullptr;
	}
	if (indexed && bind->get_argument_type(0) != Variant::INT) {
		return nullptr;
	}
	return property_storage(bind, p_set, p_value).is_empty() ? nullptr : bind;
}

bool ScriptEmitter::open_native_property(const StringName &p_class, const StringName &p_name, bool p_set, const IRAddress &p_value, const String &p_object, bool p_own) {
	const MethodBind *bind = native_property_bind(p_class, p_name, p_set, p_value);
	if (bind == nullptr) {
		return false;
	}
	const StringName accessor = bind->get_name();
	const String storage = property_storage(bind, p_set, p_value);
	const int index = ClassDB::get_property_index(p_class, p_name);
	// The accessor's call: gdnc::get/set_native_property(cache, object, ...),
	// or the indexed one with the index first. `p_own`: `p_object` is the
	// function's own object, or null (gdnc::own_property()).
	const String verb = String(p_set ? "set" : "get") + (p_own ? "_own" : "");
	const String call = index >= 0 ? vformat("%s_indexed_property(cache, %s, INT64_C(%d), ", verb, p_object, index) : vformat("%s_native_property(cache, %s, ", verb, p_object);
	line("{");
	depth++;
	line(vformat("static gdnc::PropertyCache cache = { { %s, %s, INT64_C(%d), nullptr }, -1 };", c_string(p_class), c_string(accessor), (int64_t)bind->get_hash()));
	if (p_set) {
		const Kind kind = setter_kind(bind);
		const String argument = property_argument(p_value, storage, kind);
		const String set = vformat("gdnc::%s%s)", call, argument);
		if (storage == "GDExtensionObjectPtr") {
			line(vformat("if (!(%s && %s)) {", object_value_argument(p_value, bind), set));
		} else if (is_native(kind) && kind_of(p_value.type) == Kind::VARIANT && !p_value.type.has_type()) {
			line(vformat("if (!(property_typed && %s)) {", set));
		} else if (may_hold_array(p_value)) {
			line(vformat("if (!(%s && %s)) {", holds_packed(p_value), set));
		} else {
			line(vformat("if (!%s) {", set));
		}
	} else {
		const String moved = declare_property_result(bind, storage);
		line(vformat("if (gdnc::%s&direct)) {", call));
		depth++;
		store_property_result(bind, storage, moved, p_value);
		depth--;
		line("} else {");
	}
	depth++;
	return true;
}

// `direct`, where the getter `p_bind` of C++ type `p_storage` writes its result, as a
// method's result (declare_heap_result()); returns what the store moves
// for a heap-stored builtin, else an empty String.
String ScriptEmitter::declare_property_result(const MethodBind *p_bind, const String &p_storage) {
	const String moved = declare_heap_result(p_storage, "direct", p_bind);
	if (moved.is_empty()) {
		line(vformat("%s direct = %s();", p_storage, p_storage));
	}
	return moved;
}

// Stores the getter result `direct` (declare_property_result(), which
// gave `p_moved`) in `p_target`: an object as the interpreter's lookup
// stores it (gdnc::object_result(); a Ref<T> result's reference passes
// to it).
void ScriptEmitter::store_property_result(const MethodBind *p_bind, const String &p_storage, const String &p_moved, const IRAddress &p_target) {
	if (p_storage == "GDExtensionObjectPtr") {
		line("gdnc::LocalVariant object;");
		line(vformat("gdnc::object_result(direct, %s, object.get());", returns_reference(p_bind) ? "true" : "false"));
		line(store_variant(p_target, "object.get()"));
	} else {
		line(store(p_target, p_moved.is_empty() ? String("direct") : p_moved));
	}
}

void ScriptEmitter::close_native_property() {
	depth--;
	line("}");
	depth--;
	line("}");
}

// The engine class of an object value of type `p_type` (an engine class,
// or a script's engine base), or an empty name.
StringName ScriptEmitter::engine_class_of(const GDScriptDataType &p_type) {
	const bool object = p_type.kind == GDScriptDataType::NATIVE || p_type.kind == GDScriptDataType::SCRIPT || p_type.kind == GDScriptDataType::GDSCRIPT;
	return object ? p_type.native_type : StringName();
}

// A member variable of a value of a project script's type (`e.square`
// with `var e: Piece`) read or set in its instance's storage when the
// object is an instance of that script or a subclass (every subclass's
// storage begins with its base's), as GDScriptInstance::get()/set() find
// members before anything else. Anything else (null, freed, another
// script, a set with a setter, a read with a getter) goes by name, as the
// interpreter's GET_NAMED/SET_NAMED: a GDExtension's lookup by name
// crosses into the engine and back, which made such code slower than
// interpreted. A set is direct only for a value of the member's exact
// builtin type or typed container type, which needs no conversion or check
// (GDScriptInstance::set() converts any other), or an
// object passing the check the set by name makes (object_value_check()).
// Returns false, emitting nothing, where it does not apply.
bool ScriptEmitter::emit_compiled_member(const IROp &p_op, bool p_set) {
	const IRAddress &base = address(p_op, p_set ? "target" : "source");
	const StringName name = text(p_op, "name");
	int declared = -1;
	const IRMember *member = compiled_member(base, name, p_set, declared);
	if (member == nullptr) {
		return false;
	}
	const Kind member_kind = kind_of(member->type);
	const IRAddress &value = address(p_op, p_set ? "source" : "target");
	String check;
	if (p_set && !sets_member_directly(*member, value, check)) {
		return false;
	}
	Vector<String> classes;
	for (int candidate = 0; candidate < project.classes.size(); candidate++) {
		if (candidate == declared || inherits(candidate, declared)) {
			classes.push_back(vformat("object_class == %d", project.ids[candidate]));
		}
	}
	if (declared != index && !extra_includes.has(declared)) {
		extra_includes.push_back(declared);
	}
	// The lookup, reused from an earlier access of the same variable
	// (self_cache), or made and kept for the next one. Declared without
	// an initialiser: a loop's `continue` may jump past it.
	const String variable = read(base);
	const int *cached = self_cache.getptr(variable);
	int slot = cached != nullptr ? *cached : -1;
	if (slot < 0 && !coroutine) {
		slot = next_self_cache++;
		line(vformat("void *self%d;", slot));
		line(vformat("int32_t class%d;", slot));
		line(read_self_cache(slot, variable));
		self_cache[variable] = slot;
	}
	// The value lent to the next op (lends_member()), the temporary emptied
	// first where that runs no code, else (it holds the last reference to an
	// earlier value of the line) the value copied into it, as GDScript reads
	// it.
	const bool lending = !p_set && slot >= 0 && member_kind == Kind::VARIANT && lends_member(value);
	const String lent = vformat("lent%d", current_op);
	if (lending) {
		line(vformat("const Variant *%s;", lent));
	}
	line("{");
	depth++;
	String object_self = vformat("self%d", slot);
	String object_class = vformat("class%d", slot);
	if (slot < 0) {
		line(vformat("void *object_self = gdnc::compiled_self(gdnc::as_variant(%s));", variable));
		line("const int32_t object_class = object_self != nullptr ? static_cast<gdnc::InstanceHeader *>(object_self)->gdnc_class : -1;");
		object_self = "object_self";
		object_class = "object_class";
	}
	for (String &test : classes) {
		test = test.replace("object_class", object_class);
	}
	line(check.is_empty() ? vformat("if (%s) {", String(" || ").join(classes)) : vformat("if ((%s) && %s) {", String(" || ").join(classes), check));
	depth++;
	const String field = member_field(vformat("static_cast<gdnc_script_%d::Instance *>(%s)", project.ids[declared], object_self), *member);
	if (p_set) {
		// gdnc::assign() takes a plain value as it is (no godot-cpp Variant to make and destroy).
		line(member_kind == Kind::VARIANT ? vformat("gdnc::assign(%s, %s);", field, read(value)) : vformat("%s = %s;", field, read(value)));
	} else if (lending) {
		if (nil_temporaries.has(value.slot)) {
			line(vformat("%s = &%s;", lent, field));
		} else {
			line(vformat("if (gdnc::release_quietly(%s)) {", write(value)));
			line(vformat("\t%s = &%s;", lent, field));
			line("} else {");
			depth++;
			line(store(value, through_variant(field, member_kind, kind_of(value.type))));
			line(vformat("%s = &gdnc::as_variant(%s);", lent, write(value)));
			depth--;
			line("}");
		}
	} else {
		line(store(value, through_variant(field, member_kind, kind_of(value.type))));
	}
	depth--;
	line("} else {");
	depth++;
	// Through a lent value: owned first, as the lookup by name may run code
	// that replaces it.
	if (const String *through = base.mode == Address::TEMPORARY ? lent_temporaries.getptr(base.slot) : nullptr) {
		const String own = vformat("t%d_%s", base.slot, kind_suffix(kind_of(base.type)));
		line(vformat("if (%s != &gdnc::as_variant(%s)) {", *through, own));
		line(vformat("\tgdnc::assign(%s, *%s);", own, *through));
		line(vformat("\t%s = &gdnc::as_variant(%s);", *through, own));
		line("}");
	}
	emit_named_lookup(p_op, p_set);
	if (lending) {
		line(vformat("%s = &gdnc::as_variant(%s);", lent, write(value)));
	}
	// The lookup by name may have run code (a getter, _get()): read
	// every kept lookup again.
	for (const KeyValue<String, int> &kept : self_cache) {
		line(read_self_cache(kept.value, kept.key));
	}
	depth--;
	line("}");
	depth--;
	line("}");
	if (lending) {
		lent_temporaries[value.slot] = lent;
		lent_op = current_op;
	}
	// Kept unless this access stored a Variant (releasing the old value
	// may free an object, running its code), except into a temporary known
	// to be nil, or changed the variable.
	const bool into_nil = !p_set && value.mode == Address::TEMPORARY && nil_temporaries.has(value.slot);
	const bool variant_store = p_set ? member_kind == Kind::VARIANT : kind_of(value.type) == Kind::VARIANT && !into_nil;
	op_keeps_self_cache = !variant_store && !(value.mode == base.mode && value.slot == base.slot);
	if (op_keeps_self_cache && into_nil) {
		self_cache.erase(read(value));
	}
	return true;
}

// The member `p_name` of a project script's type that `p_base` is typed
// with, read and set in place by emit_compiled_member() (none with a getter
// to read or a setter to set), and in `r_declared` the script declaring the type.
const IRMember *ScriptEmitter::compiled_member(const IRAddress &p_base, const StringName &p_name, bool p_set, int &r_declared) const {
	GDScriptDataType type = object_type(p_base);
	if (!type.has_type() && p_base.mode == Address::LOCAL_VARIABLE && member_hints.has(p_base.slot)) {
		type = member_hints[p_base.slot];
	}
	if (p_base.mode == Address::SELF || (type.kind != GDScriptDataType::SCRIPT && type.kind != GDScriptDataType::GDSCRIPT)) {
		return nullptr;
	}
	r_declared = script_type_index(type);
	if (r_declared < 0) {
		return nullptr;
	}
	const IRMember *member = nullptr;
	for (const IRMember &candidate : project.classes[r_declared].members) {
		if (candidate.name == p_name) {
			member = &candidate;
		}
	}
	return member != nullptr && (p_set ? member->setter : member->getter) == StringName() ? member : nullptr;
}

// Whether the Variant member (or Array element) read into temporary
// `p_temporary` by the current op can be lent to the next one instead
// (`e.def.x`, `pieces[i].x`): a pointer to the member, not a copy (a
// reference count up and down, and a call).
// The next op reads a member of it in place into a plain value, with no
// code run (its lookup by name copies the value first); then up to the
// temporary's clearing, on the same line, only arithmetic and copies of
// plain values, which run no code either. So nothing can change the
// member while it is lent, and the temporary is released when GDScript
// releases it: emptied where the read would have stored into it, and
// never holding the last reference where GDScript clears it. The
// temporary is emptied first only where that runs no code (it is empty, or
// its value is not the last reference to an object or container:
// gdnc::release_quietly()); else the value is copied into it, as GDScript
// does: emptying it before the read could free an earlier value of the
// line whose predelete changes the member, where GDScript reads the member
// first and releases the earlier value after.
bool ScriptEmitter::lends_member(const IRAddress &p_temporary) const {
	if (p_temporary.mode != Address::TEMPORARY || kind_of(p_temporary.type) != Kind::VARIANT || coroutine) {
		return false;
	}
	// Held by a variable, which keeps the member's value alive until the
	// clearing: there GDScript's release of the temporary frees nothing.
	if (address(function->ops[current_op], "source").mode == Address::TEMPORARY) {
		return false;
	}
	const Vector<IROp> &ops = function->ops;
	const int next = current_op + 1;
	if (next >= ops.size() || ops[next].op != StringName("get_named") || ops[next].line != ops[current_op].line) {
		return false;
	}
	const IRAddress &source = address(ops[next], "source");
	const IRAddress &target = address(ops[next], "target");
	int declared = -1;
	if (source.mode != Address::TEMPORARY || source.slot != p_temporary.slot || !is_native(kind_of(target.type)) || (target.mode == Address::TEMPORARY && target.slot == p_temporary.slot)) {
		return false;
	}
	const IRMember *member = compiled_member(source, text(ops[next], "name"), false, declared);
	if (member == nullptr || script_index(source) >= 0) {
		return false;
	}
	for (int i = next + 1; i < ops.size(); i++) {
		const IROp &op = ops[i];
		if (op.line != ops[current_op].line) {
			return false;
		}
		const String name = op.op;
		if (name == "clear_temporaries" || name == "clear_address") {
			bool cleared = false;
			for (const IRField &field : op.fields) {
				field.for_each_address([&](const IRAddress &address) {
					cleared = cleared || (address.mode == Address::TEMPORARY && address.slot == p_temporary.slot);
				});
			}
			return cleared;
		}
		if (name != "binary_operator" && name != "unary_operator" && name != "assign") {
			return false;
		}
		for (const IRField &field : op.fields) {
			if (field.kind == IRField::ADDRESS_LIST || (field.kind == IRField::ADDRESS && field.address.mode != Address::NIL && (field.address.mode == Address::SELF || !is_native(kind_of(field.address.type))))) {
				return false;
			}
		}
	}
	return false;
}

// Reads compiled_self() of `p_variable` into self<n> and class<n>.
String ScriptEmitter::read_self_cache(int p_slot, const String &p_variable) {
	return vformat("self%d = gdnc::compiled_self(gdnc::as_variant(%s)); class%d = self%d != nullptr ? static_cast<gdnc::InstanceHeader *>(self%d)->gdnc_class : -1;", p_slot, p_variable, p_slot, p_slot, p_slot);
}

// Whether a set by name stores `p_value` in `p_member` as it is, needing
// no conversion or check but `r_check`, if any (emit_compiled_member()).
bool ScriptEmitter::sets_member_directly(const IRMember &p_member, const IRAddress &p_value, String &r_check) {
	const bool untyped = !p_member.type.has_type();
	const bool exact = p_member.type.kind == GDScriptDataType::BUILTIN && !is_typed_container(p_member.type) && p_value.type.kind == GDScriptDataType::BUILTIN && p_value.type.builtin_type == p_member.type.builtin_type;
	const bool container = is_typed_container(p_member.type) && same_builtin_type(p_value.type, p_member.type);
	if (exact && may_hold_array(p_value)) {
		r_check = holds_packed(p_value);
	}
	return untyped || exact || container || (kind_of(p_value.type) == Kind::VARIANT && object_value_check(p_value, p_member.type, r_check));
}

// The test that `self` is still the object the function began with and has
// its script: neither was undone by code run since (gdnc::is_running_self()).
String ScriptEmitter::running_self() const {
	return vformat("gdnc::is_running_self(self_variant, self%s)", and_subclasses(index));
}

// Whether this script, one it extends or one extending it has a function
// `p_name`: what its object may answer to that name.
bool ScriptEmitter::family_has_function(const StringName &p_name) const {
	int function = -1;
	if (find_function(index, p_name, function) >= 0) {
		return true;
	}
	for (int candidate = 0; candidate < project.classes.size(); candidate++) {
		if (inherits(candidate, index) && find_function(candidate, p_name, function) >= 0) {
			return true;
		}
	}
	return false;
}

// Whether a script between the object's own and `p_declared`, which this one
// is or extends, may have a _get(): GDScriptInstance::get() goes through the
// scripts one by one, and asks it before the names of the ones extended.
bool ScriptEmitter::asks_get_first(int p_declared) const {
	const auto has_get = [&](int p_script) {
		int function = -1;
		return find_function(p_script, StringName("_get"), function) == p_script;
	};
	for (int level = index; level >= 0 && level != p_declared; level = base_script(level)) {
		if (has_get(level)) {
			return true;
		}
	}
	for (int candidate = 0; candidate < project.classes.size(); candidate++) {
		if (candidate != index && inherits(candidate, index) && has_get(candidate)) {
			return true;
		}
	}
	return false;
}

// `self.x = v` and the read of `self.x += v`, for a variable of the script,
// where use_own_members() could not make it a plain one: the variable in
// place while `self` is still the object the function began with and has its
// script, else the lookup by name. Returns false, emitting nothing, where
// it does not apply.
bool ScriptEmitter::emit_own_member(const IROp &p_op, bool p_set) {
	const IRMember *member = own_member(ir, p_op);
	const IRAddress &value = address(p_op, p_set ? "source" : "target");
	String check;
	if (member == nullptr || (p_set && !sets_member_directly(*member, value, check))) {
		return false;
	}
	const Kind member_kind = kind_of(member->type);
	const String field = member_field("self", *member);
	const String same = running_self();
	const auto by_name_or_copied = [&]() {
		line(vformat("if (%s) {", same));
		line("\t" + store(value, through_variant(field, member_kind, kind_of(value.type))));
		line("} else {");
		depth++;
		emit_named_lookup(p_op, false);
		depth--;
		line("}");
	};
	if (!p_set) {
		if (!emit_in_place(value, *member, same, by_name_or_copied)) {
			by_name_or_copied();
		}
		return true;
	}
	line(check.is_empty() ? vformat("if (%s) {", same) : vformat("if (%s && %s) {", same, check));
	line(vformat(member_kind == Kind::VARIANT ? "\tgdnc::assign(%s, %s);" : "\t%s = %s;", field, read(value)));
	line("} else {");
	depth++;
	emit_named_lookup(p_op, p_set);
	depth--;
	line("}");
	return true;
}

// `self.x = v` and a read of `self.x` for a variable with a setter or getter:
// the function called directly, as for `x`, where GDScriptInstance::set() and
// get() would call it by name with the value as it is. Else as
// emit_own_member(); false, emitting nothing, where it does not apply.
bool ScriptEmitter::emit_own_accessor(const IROp &p_op, bool p_set) {
	const StringName name = text(p_op, "name");
	const IRMember *member = nullptr;
	for (const IRMember &candidate : ir.members) {
		member = candidate.name == name ? &candidate : member;
	}
	const IRAddress &value = address(p_op, p_set ? "source" : "target");
	const StringName accessor = member == nullptr ? StringName() : p_set ? member->setter : member->getter;
	String check;
	int unused_function;
	if (address(p_op, p_set ? "target" : "source").mode != Address::SELF || accessor == StringName() || find_function(index, accessor, unused_function) < 0 ||
			(p_set ? !sets_member_directly(*member, value, check) : type_to_text(value.type) != type_to_text(member->type))) {
		return false;
	}
	const auto field = [](const char *p_key, IRField::Kind p_kind) {
		IRField made;
		made.key = p_key;
		made.kind = p_kind;
		return made;
	};
	IROp call;
	call.op = "call_self";
	call.line = p_op.line;
	IRField target = field("target", IRField::ADDRESS);
	IRField function_name = field("function", IRField::TEXT);
	function_name.text = accessor;
	IRField args = field("args", IRField::ADDRESS_LIST);
	if (p_set) {
		args.list.push_back(value);
	} else {
		target.address = value;
	}
	call.fields = { target, function_name, args };
	line(vformat("if (%s%s) {", running_self(), check.is_empty() ? String() : " && " + check));
	depth++;
	const bool emitted = emit_resolved_call(call, index, "p_self", true);
	depth--;
	line("} else {");
	depth++;
	emit_named_lookup(p_op, p_set);
	depth--;
	line("}");
	return emitted;
}

// The last op that uses temporary `p_temporary`, which the current op reads
// a packed array or an Array of plain values into (`p_type`; or untyped, which
// may hold one), where nothing up to it runs other code: the variable itself
// serves as well as a copy, which would only count one more reference to the
// same elements. In `r_checks`, what must hold as it runs: the temporaries it
// writes are empty or hold a plain value (releasing another may run code), or
// hold what no object is in when written again (`self.a[i] += self.b[i] * c`
// reads both elements into one: the untyped b must hold a packed array), and
// an untyped variable it reads an element of holds no object, whose script
// would give it (_get()).
// -1 where that is not so.
int ScriptEmitter::in_place_end(const IRAddress &p_temporary, const GDScriptDataType &p_type, Vector<String> &r_checks) {
	if (coroutine || p_temporary.mode != Address::TEMPORARY || kind_of(p_temporary.type) != Kind::VARIANT || type_to_text(p_temporary.type) != type_to_text(p_type) ||
			(p_type.has_type() && (!is_inert_type(p_type) || p_type.builtin_type < Variant::ARRAY))) {
		return -1;
	}
	const auto is_it = [&](const IRAddress &p_address) { return p_address.mode == Address::TEMPORARY && p_address.slot == p_temporary.slot; };
	// Not only nil: an `if` not taken leaves its condition in its temporary.
	const auto releases_nothing = [&](const IRAddress &p_address) {
		if (!nil_temporaries.has(p_address.slot)) {
			r_checks.push_back(vformat("gdnc::is_trivial(gdnc::type_of(gdnc::as_variant(%s)))", read(p_address)));
		}
	};
	releases_nothing(p_temporary);
	// The temporaries written, and what must hold as it runs for the value to
	// hold no object, if anything can be tested for that.
	struct Written {
		bool testable = false;
		String check;
	};
	HashMap<uint32_t, Written> written;
	const auto value_written = [&](const IROp &p_op) -> Written {
		if (p_op.op == StringName("unary_operator")) {
			return { true, String() };
		}
		if (p_op.op == StringName("get")) {
			const IRAddress &base = address(p_op, "source");
			if (is_it(base) || is_inert_type(base.type)) {
				return { true, String() }; // emit_in_place() tests an untyped variable.
			}
			return base.type.has_type() ? Written() : Written{ true, vformat("gdnc::is_packed_array(gdnc::type_of(gdnc::as_variant(%s)))", read(base)) };
		}
		// Of the operators only Array + Array gives a value that may hold an
		// object: not with an operand that is neither.
		for (const char *side : { "left", "right" }) {
			const IRAddress &value = address(p_op, side);
			if (const Written *before = value.mode == Address::TEMPORARY ? written.getptr(value.slot) : nullptr) {
				if (before->testable) {
					return *before;
				}
				continue;
			}
			GDScriptDataType type; // Without its elements' type: no Array passes.
			type.kind = GDScriptDataType::BUILTIN;
			type.builtin_type = value.mode == Address::CONSTANT ? value.constant.get_type() : value.type.kind == GDScriptDataType::BUILTIN ? value.type.builtin_type : Variant::NIL;
			if (is_inert_type(type)) {
				return { true, String() };
			}
		}
		return Written();
	};
	int last = -1;
	for (int i = current_op + 1; i < function->ops.size() && function->ops[i].line == op_line; i++) {
		const IROp &op = function->ops[i];
		const String name = op.op;
		if (name == "clear_temporaries") {
			return last;
		}
		bool used = false;
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &p_address) { used = used || is_it(p_address); });
		}
		const bool shared_test = name == "jump_if_shared" || name == "end_jump_if_shared";
		const bool writes_it = name == "set" && is_it(address(op, "target"));
		// Only where the value is a copy, so never here: written back.
		const bool writes_back = name == "set_named" && address(op, "target").mode == Address::SELF && is_it(address(op, "source"));
		const bool reads = name == "get" || name == "binary_operator" || name == "unary_operator";
		if (!(shared_test || writes_it || writes_back || reads) || (name == "jump_if_shared" && !used)) {
			return -1;
		}
		if (reads) {
			// Into a temporary that is empty or holds no object, so nothing
			// is released that runs code.
			const IRAddress &target = address(op, "target");
			if (target.mode != Address::TEMPORARY || is_it(target)) {
				return -1;
			}
			const Written *before = written.getptr(target.slot);
			if (before == nullptr) {
				if (kind_of(target.type) == Kind::VARIANT) {
					releases_nothing(target);
				}
			} else if (!before->testable) {
				return -1;
			} else if (!before->check.is_empty() && !r_checks.has(before->check)) {
				r_checks.push_back(before->check);
			}
			const Written value = value_written(op);
			written[target.slot] = value;
			if (name == "binary_operator" && operator_runs_script(op)) {
				return -1;
			}
		}
		if (name == "get" && !is_it(address(op, "source"))) {
			const IRAddress &base = address(op, "source");
			if (!base.type.has_type() && (base.mode == Address::MEMBER || base.mode == Address::LOCAL_VARIABLE || base.mode == Address::FUNCTION_PARAMETER)) {
				r_checks.push_back(vformat("gdnc::type_of(gdnc::as_variant(%s)) != Variant::OBJECT", read(base)));
			} else if (base.type.kind != GDScriptDataType::BUILTIN || base.type.builtin_type == Variant::OBJECT) {
				return -1;
			}
		}
		if (used) {
			last = i;
		}
	}
	return -1;
}

// Reads `p_member` of `self` into `p_temporary` as a pointer to the variable
// (in_place_end()), where `p_check` holds (none if empty) and the values are
// of the types that needs; else as `p_copy` emits it. Returns false, emitting
// nothing, where it does not apply.
bool ScriptEmitter::emit_in_place(const IRAddress &p_temporary, const IRMember &p_member, const String &p_check, const std::function<void()> &p_copy) {
	Vector<String> values;
	const int last = in_place_end(p_temporary, p_member.type, values);
	if (last < 0) {
		return false;
	}
	const String pointer = vformat("in_place%d", current_op);
	const String field = member_field("self", p_member);
	Vector<String> checks;
	if (!p_check.is_empty()) {
		checks.push_back(p_check);
	}
	if (!p_member.type.has_type()) {
		checks.push_back(vformat("gdnc::is_packed_array(gdnc::type_of(%s))", field));
	}
	checks.append_array(values);
	// Declared, then set: a loop's `continue` may jump past it.
	line(vformat("Variant *%s;", pointer));
	if (checks.is_empty()) {
		line(vformat("%s = &%s;", pointer, field));
	} else {
		line(vformat("if (%s) {", String(" && ").join(checks)));
		line(vformat("\t%s = &%s;", pointer, field));
		line("} else {");
		depth++;
		p_copy();
		line(vformat("%s = &%s;", pointer, write(p_temporary)));
		depth--;
		line("}");
	}
	in_place[p_temporary.slot] = { pointer, last };
	return true;
}

bool ScriptEmitter::emit_named(const IROp &p_op, bool p_set) {
	if (const int script = script_index(address(p_op, p_set ? "target" : "source")); script >= 0) {
		return emit_script_named(p_op, script, p_set);
	}
	return emit_object_named(p_op, p_set);
}

// get_named/set_named on anything but a project script's own names: a
// compiled instance's member, a value's, or an object's property.
bool ScriptEmitter::emit_object_named(const IROp &p_op, bool p_set) {
	if (emit_compiled_member(p_op, p_set) || emit_own_member(p_op, p_set) || emit_own_accessor(p_op, p_set)) {
		return true;
	}
	if (!p_set && (emit_own_signal(p_op) || emit_own_method_callable(p_op))) {
		return true;
	}
	if (emit_value_member(p_op, p_set) || (!p_set && emit_untyped_field(p_op))) {
		return true;
	}
	const String name = text(p_op, "name");
	const IRAddress &object = address(p_op, p_set ? "target" : "source");
	// The script's own object: no script it can have (other than one set
	// since the function began) answers for its engine properties.
	const bool own = object.mode == Address::SELF && !family_has_function(p_set ? "_set" : "_get");
	const StringName class_name = own ? StringName(ir.native_base) : engine_class_of(object_type(object));
	// A held RefCounted cannot have been freed. Keep validation for
	// Nodes and for receivers without a statically known lifetime.
	const bool held = class_name != StringName() && ClassDB::is_parent_class(class_name, StringName("RefCounted"));
	String object_pointer = vformat("gdnc::%s(gdnc::as_variant(%s))", held ? "held_object" : "validated_object", read(object));
	if (own) {
		object_pointer = vformat("(%s ? self->owner.object() : nullptr)", running_self());
	}
	// A get and then a set of the same object on one line (`node.position
	// += v`), with only native arithmetic between: the set reuses the
	// object the get validated (an engine call), as nothing in between can
	// free it. A get by name (which can run script code) clears it.
	// Only a native value pairs: storing an object or a heap value
	// releases the target's old one, which can run script code (a
	// predelete notification) that frees the object.
	String paired;
	const MethodBind *get_bind = p_set ? nullptr : native_property_bind(class_name, StringName(name), false, address(p_op, "target"));
	if (get_bind != nullptr && get_bind->get_return_info().type != Variant::NIL && is_native(kind_of_builtin(get_bind->get_return_info().type))) {
		const int set = property_set_after(current_op, object);
		if (set >= 0) {
			const IROp &set_op = function->ops[set];
			if (native_property_bind(class_name, StringName(text(set_op, "name")), true, address(set_op, "source")) != nullptr) {
				paired = vformat("gdnc_object%d", current_op);
				// Declared without an initialiser: a `continue` (a goto) may
				// jump past it, which C++ refuses for an initialised one.
				line(vformat("GDExtensionObjectPtr %s;", paired));
				line(vformat("%s = nullptr;", paired));
				object_pointer = vformat("(%s = %s)", paired, object_pointer);
				paired_property_set = set;
				paired_object = paired;
			}
		}
	} else if (p_set && paired_property_set == current_op) {
		object_pointer = vformat("(%s != nullptr ? %s : %s)", paired_object, paired_object, object_pointer);
		paired_property_set = -1;
	}
	const bool direct = open_native_property(class_name, StringName(name), p_set, address(p_op, p_set ? "source" : "target"), object_pointer, own);
	if (!paired.is_empty()) {
		line(paired + " = nullptr;");
	}
	emit_named_lookup(p_op, p_set);
	if (direct) {
		close_native_property();
	}
	return true;
}

// A field of an untyped value (`v.x`, `c.a`, `r.position`): read in place,
// as emit_value_member() reads it from a typed one, where the value holds
// a type with that plain field (Variant::get_named() reads the same
// member); anything else goes by name. Returns false, emitting nothing,
// where no type has that field.
bool ScriptEmitter::emit_untyped_field(const IROp &p_op) {
	const IRAddress &base = address(p_op, "source");
	const IRAddress &target = address(p_op, "target");
	const StringName name = text(p_op, "name");
	if (base.mode == Address::SELF || object_type(base).has_type()) {
		return false; // A typed value's fields and properties have their own paths, an object's too.
	}
	const Kind target_kind = kind_of(target.type);
	Vector<Variant::Type> types;
	for (int type = Variant::NIL + 1; type < Variant::VARIANT_MAX; type++) {
		// Not a transform's or Projection's: to_value() would copy the whole
		// value through godot-cpp, where the getter by name reads its member
		// (measured: untyped Transform3D.basis 1.14x the interpreter's time).
		if (type == Variant::TRANSFORM2D || type == Variant::TRANSFORM3D || type == Variant::PROJECTION) {
			continue;
		}
		if (!is_value(value_kind(Variant::Type(type))) || !Variant::has_member(Variant::Type(type), name) || plain_field(Variant::Type(type), name).is_empty()) {
			continue;
		}
		const Kind member_kind = kind_of_builtin(Variant::get_member_type(Variant::Type(type), name));
		if (is_native(member_kind) && (target_kind == Kind::VARIANT || target_kind == member_kind)) {
			types.push_back(Variant::Type(type));
		}
	}
	if (types.is_empty()) {
		return false;
	}
	line("{");
	depth++;
	line(vformat("const Variant &field_base = gdnc::as_variant(%s);", read(base)));
	line("switch (gdnc::type_of(field_base)) {");
	for (const Variant::Type type : types) {
		const Kind member_kind = kind_of_builtin(Variant::get_member_type(type, name));
		line(vformat("\tcase %s: {", type_enum(type)));
		depth += 2;
		line(vformat("const %s value = static_cast<%s>(gdnc::to_value<%s>(field_base).%s);", cpp_type(member_kind), cpp_type(member_kind), Variant::get_type_name(type), plain_field(type, name)));
		line(store(target, through_variant("value", member_kind, target_kind)));
		line("break;");
		depth -= 2;
		line("\t}");
	}
	line("\tdefault: {");
	depth += 2;
	emit_named_lookup(p_op, false);
	line("break;");
	depth -= 2;
	line("\t}");
	line("}");
	depth--;
	line("}");
	return true;
}

// Whether a variable of some script of the project is named `p_name`.
bool ScriptEmitter::is_any_member(const StringName &p_name) const {
	for (const IRClass &ir_class : project.classes) {
		for (const IRMember &member : ir_class.members) {
			if (member.name == p_name) {
				return true;
			}
		}
	}
	return false;
}

// A property by name (Variant::get_named()/set_named()), as the
// interpreter's GET_NAMED/SET_NAMED.
void ScriptEmitter::emit_named_lookup(const IROp &p_op, bool p_set) {
	const String name = text(p_op, "name");
	// The runtime first looks for a variable of a compiled script; where no
	// script of the project has one of this name (`node.position`), that
	// lookup could only miss, and costs an object lookup of its own.
	const bool member = is_any_member(StringName(name));
	line("{");
	depth++;
	line("bool valid = false;");
	if (p_set) {
		const IRAddress &base = address(p_op, "target");
		String receiver = variable_receiver(base);
		if (receiver.is_empty()) {
			line(vformat("Variant receiver = %s;", read(base)));
			receiver = "receiver";
		}
		line(vformat("gdnc::set_named%s(%s, %s, %s, valid);", member ? "" : "_not_member", receiver, cached_name(name), variant_operand(address(p_op, "source"))));
	} else {
		declare_storage("Variant", "value");
		line(vformat("valid = gdnc::get_named%s(gdnc::as_variant(%s), %s, value);", member ? "" : "_not_member", read(address(p_op, "source")), cached_name(name)));
	}
	line("if (!valid) {");
	depth++;
	// Release: SET_NAMED and GET_NAMED go on, the latter with the
	// engine's failure value (nil, or a message such as "Instance base
	// is null.").
	if (p_set) {
		line(fail_runtime_or(vformat("gdnc::set_named_error(%s, %s, gdnc::as_variant(%s))", read(address(p_op, "target")), string_expr(message_name(name)), read(address(p_op, "source"))), ""));
	} else {
		line(fail_runtime_or(vformat("gdnc::get_named_error(gdnc::as_variant(%s), %s)", read(address(p_op, "source")), string_expr(message_name(name))), failed_result(address(p_op, "target"), "value")));
	}
	depth--;
	line("}");
	if (p_set) {
		write_back(address(p_op, "target"));
	} else {
		line(store_variant(address(p_op, "target"), "value"));
	}
	depth--;
	line("}");
}

// `self.signal_name` (and a bare `signal_name`) for a signal this script
// or a base script declares: the Signal itself, which is what the
// engine's lookup by name returns for it (the script instance answers
// signals after properties and constants, and GDScript allows no member
// of a signal's name), without the lookup. Not where the engine class
// has a property of that name, which the lookup would find first.
bool ScriptEmitter::emit_own_signal(const IROp &p_op) {
	if (address(p_op, "source").mode != Address::SELF) {
		return false;
	}
	const StringName name = text(p_op, "name");
	int declared = -1; // The last that lists it: each script lists its base's signals too.
	for (int level = index; level >= 0; level = base_script(level)) {
		for (const MethodInfo &signal : project.classes[level].signals) {
			if (signal.name == name) {
				declared = level;
			}
		}
	}
	if (declared < 0 || ClassDB::has_property(StringName(ir.native_base), name)) {
		return false;
	}
	if (asks_get_first(declared)) {
		emit_self_and_name(p_op, "object_signal", name, declared);
		return true;
	}
	// An immediately awaited self signal needs only the owner and name.
	// Still release the previous temporary at the original write.
	const IRAddress &target = address(p_op, "target");
	if (coroutine && target.mode == Address::TEMPORARY && is_variant_variable(target) && current_op + 1 < function->ops.size()) {
		const IROp &next = function->ops[current_op + 1];
		if (next.op == StringName("await") && address(next, "operand").mode == Address::TEMPORARY &&
				address(next, "operand").slot == target.slot) {
			own_signal_awaits[current_op + 1] = current_op;
			line(vformat("gdnc::clear(%s);", write(target)));
			return true;
		}
	}
	// Read only to emit it: the call emits by name instead
	// (emit_own_signal_emit()), and the Signal is never built.
	const int emit = own_signal_emit_call(current_op);
	if (emit >= 0) {
		own_signal_emits[emit] = current_op;
		return true;
	}
	emit_self_and_name(p_op, "object_signal", name, declared);
	return true;
}

// The set_named after get_named `p_index` of `p_object` on the same
// object, if every op between is arithmetic or an assignment of native
// values that leaves the object's variable alone; or -1.
int ScriptEmitter::property_set_after(int p_index, const IRAddress &p_object) {
	if (coroutine || p_object.mode == Address::NIL || p_object.mode == Address::SELF) {
		return -1;
	}
	const auto same = [&](const IRAddress &p_address) { return p_address.mode == p_object.mode && p_address.slot == p_object.slot; };
	for (int i = p_index + 1; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		if (op.op == StringName("set_named")) {
			return same(address(op, "target")) ? i : -1;
		}
		if (op.op != StringName("binary_operator") && op.op != StringName("assign")) {
			return -1;
		}
		for (const IRField &field : op.fields) {
			if (field.kind == IRField::ADDRESS && (same(field.address) || !is_native(kind_of(field.address.type)))) {
				return -1;
			}
		}
	}
	return -1;
}

// The op that calls `emit()`, its result unused, on the Signal that op
// `p_index` reads into a temporary, where nothing between them touches
// that temporary or branches; -1 otherwise, and in coroutines.
int ScriptEmitter::own_signal_emit_call(int p_index) {
	const IRAddress &signal = address(function->ops[p_index], "target");
	if (coroutine || signal.mode != Address::TEMPORARY) {
		return -1;
	}
	const auto same = [&](const IRAddress &p_address) {
		return p_address.mode == Address::TEMPORARY && p_address.slot == signal.slot;
	};
	const auto touches = [&](const IROp &p_op) {
		for (const IRField &field : p_op.fields) {
			if (field.kind == IRField::ADDRESS && same(field.address)) {
				return true;
			}
			for (const IRAddress &listed : field.list) {
				if (same(listed)) {
					return true;
				}
			}
		}
		return false;
	};
	static const char *const BRANCHING[] = { "if", "else", "for", "while", "break", "continue", "and_", "or_", "ternary", "return", "await", "jump", "block", "match", "assert" };
	for (int i = p_index + 1; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		// `self.told.emit()` is recorded as a method of a Signal, `told.emit()` as a call by name.
		const bool typed = op.op == StringName("call_builtin_type");
		if ((typed || op.op == StringName("call")) && same(address(op, "base")) && text(op, typed ? "method" : "function") == "emit" && address(op, "target").mode == Address::NIL) {
			for (const IRAddress &arg : list(op, "args")) {
				if (same(arg)) {
					return -1;
				}
			}
			return i;
		}
		const String name = op.op;
		for (const char *branching : BRANCHING) {
			if (name.contains(branching)) {
				return -1;
			}
		}
		if (touches(op)) {
			return -1;
		}
	}
	return -1;
}

// `signal_name.emit(args)` for a signal of this script, as
// own_signal_emit_call() found it: Object.emit_signal(name, args) on the
// owner, which, as Signal::emit() does, calls emit_signalp() with that
// name and those arguments.
// Freed, or with another script since the function began, the object is asked
// for the signal by name (op `p_read`, which read it), as the interpreter does.
bool ScriptEmitter::emit_own_signal_emit(const IROp &p_op, int p_read) {
	const MethodBind *bind = ClassDB::get_method(StringName("Object"), StringName("emit_signal"));
	if (bind == nullptr) {
		return fail(p_op.line, "call of Object.emit_signal");
	}
	const Vector<IRAddress> &args = list(p_op, "args");
	const IROp &read_op = function->ops[p_read];
	line(vformat("if (%s) {", running_self()));
	depth++;
	line(vformat("static gdnc::MethodBindCache cache = { \"Object\", \"emit_signal\", INT64_C(%d), nullptr };", (int64_t)bind->get_hash()));
	Vector<String> pointers;
	pointers.push_back(vformat("&gdnc::as_variant(%s)", cached_name(text(read_op, "name"))));
	for (int i = 0; i < args.size(); i++) {
		pointers.push_back(variant_argument(args[i], i));
	}
	line(vformat("const Variant *args[] = { %s };", String(", ").join(pointers)));
	declare_storage("String", "error");
	line(vformat("if (!gdnc::call_discarded(cache, self->owner.object(), args, %d, error)) {", pointers.size()));
	depth++;
	// Release: OPCODE_CALL_METHOD_BIND goes on.
	line(fail_runtime_or("error", ""));
	depth--;
	line("}");
	depth--;
	line("} else {");
	depth++;
	emit_named_lookup(read_op, false);
	emit_dynamic_call(p_op, "emit");
	depth--;
	line("}");
	return true;
}

// `self.method_name` (and a bare `method_name`) for a function of this
// script or a base script: Callable(owner, name), which is what the
// script instance answers for it (GDScriptInstance::get(), before the
// engine class's properties; GDScript allows no member of a function's
// name). Built directly, it also works in member initialisers
// (`var button := make_button(_on_press)`), which run before the
// instance is attached to its owner, so a lookup there finds nothing.
bool ScriptEmitter::emit_own_method_callable(const IROp &p_op) {
	if (address(p_op, "source").mode != Address::SELF) {
		return false;
	}
	const StringName name = text(p_op, "name");
	int function = -1;
	const int declared = find_function(index, name, function);
	if (declared < 0) {
		return false;
	}
	note_used(name, "function used as a Callable");
	emit_self_and_name(p_op, "object_callable", name, declared);
	return true;
}

// gdnc::object_signal() or object_callable() (`p_function`) of `self`'s
// object and `p_name`, built in the op's target where that is a Variant
// no script code can reach while its old value is destroyed (anything but
// a member); else built in a Variant of its own, then stored. Script
// `p_declared` declares the name: where a _get() is asked first, only an
// object still being made, which a lookup by name finds nothing in, takes it.
void ScriptEmitter::emit_self_and_name(const IROp &p_op, const char *p_function, const StringName &p_name, int p_declared) {
	const IRAddress &target = address(p_op, "target");
	const String call = vformat("gdnc::%s(self->owner.object(), %s, ", p_function, cached_name(p_name));
	line(vformat(asks_get_first(p_declared) ? "if (%s && gdnc::being_made(self_variant.get())) {" : "if (%s) {", running_self()));
	depth++;
	if (is_variant_variable(target) && target.mode != Address::MEMBER) {
		line(call + write(target) + ");");
	} else {
		line("gdnc::LocalVariant value;");
		line(call + "value.get());");
		line(store_variant(target, "value.get()"));
	}
	depth--;
	line("} else {");
	depth++;
	emit_named_lookup(p_op, false); // Freed, with another script, or asking a _get().
	depth--;
	line("}");
}

// After a set or method call on a copy (`receiver`) of a value-type
// variable, stores the copy back: the interpreter changes the variable
// itself.
void ScriptEmitter::write_back(const IRAddress &p_base) {
	if (is_variable(p_base) && is_value(kind_of(p_base.type))) {
		line(store(p_base, "receiver"));
	}
}

// A native property of `self` by name (e.g. `name = "x"` in a Node
// script): the interpreter's SET_MEMBER/GET_MEMBER, which go through the
// owner object exactly like set_named/get_named on it.
bool ScriptEmitter::emit_member(const IROp &p_op, bool p_set) {
	if (!emit_member_direct(p_op, p_set)) {
		emit_member_lookup(p_op, p_set);
	}
	return true;
}

// Sets `direct` to the object `p_value` for setter `p_bind`: the call that
// does, false where the setter cannot take it directly.
String ScriptEmitter::object_value_argument(const IRAddress &p_value, const MethodBind *p_bind) {
	line("static gdnc::ObjectClass value_class;");
	const StringName class_name = p_bind->get_argument_info(p_bind->get_argument_count() - 1).class_name;
	return vformat("gdnc::object_argument(gdnc::as_variant(%s), direct, value_class, %s)", read(p_value), c_string(class_name));
}

// emit_member() as a ptrcall of the property's getter or setter on the
// owner, which is exactly what ClassDB::get_property()/set_property() do
// for it. Returns false, having emitted nothing, where the property or
// value is not one a ptrcall can take (see open_native_property()).
bool ScriptEmitter::emit_member_direct(const IROp &p_op, bool p_set) {
	const StringName class_name = StringName(ir.native_base);
	const StringName name = text(p_op, "name");
	const IRAddress &value = address(p_op, p_set ? "value" : "target");
	const MethodBind *bind = native_property_bind(class_name, name, p_set, value);
	if (bind == nullptr) {
		return false;
	}
	const String storage = property_storage(bind, p_set, value);
	line("{");
	depth++;
	line(vformat("static gdnc::MethodBindCache cache = { %s, %s, INT64_C(%d), nullptr };", c_string(class_name), c_string(bind->get_name()), (int64_t)bind->get_hash()));
	// An indexed property's accessor takes the index first.
	const int index = ClassDB::get_property_index(class_name, name);
	String index_argument;
	if (index >= 0) {
		line(vformat("const int64_t index = INT64_C(%d);", index));
		index_argument = "&index, ";
	}
	const Kind kind = p_set ? setter_kind(bind) : Kind::VARIANT;
	if (p_set && storage == "GDExtensionObjectPtr") {
		// A freed object takes the lookup, which reports it.
		line(vformat("const void *args[] = { %s%s };", index_argument, property_argument(value, storage, kind)));
		line(vformat("if (%s) {", object_value_argument(value, bind)));
		depth++;
		line("gdnc::ptrcall_cached(cache, self->owner.object(), args, nullptr);");
		depth--;
		line("} else {");
		depth++;
		emit_member_lookup(p_op, true);
		depth--;
		line("}");
	} else if (p_set && is_native(kind) && kind_of(value.type) == Kind::VARIANT && !value.type.has_type()) {
		// An untyped value of another type takes the lookup, which
		// converts or reports it.
		line(vformat("const void *args[] = { %s%s };", index_argument, property_argument(value, storage, kind)));
		line("if (property_typed) {");
		depth++;
		line("gdnc::ptrcall_cached(cache, self->owner.object(), args, nullptr);");
		depth--;
		line("} else {");
		depth++;
		emit_member_lookup(p_op, true);
		depth--;
		line("}");
	} else if (p_set && may_hold_array(value)) {
		line(vformat("if (%s) {", holds_packed(value)));
		depth++;
		line(vformat("const void *args[] = { %s%s };", index_argument, property_argument(value, storage, kind)));
		line("gdnc::ptrcall_cached(cache, self->owner.object(), args, nullptr);");
		depth--;
		line("} else {");
		depth++;
		emit_member_lookup(p_op, true);
		depth--;
		line("}");
	} else if (p_set) {
		line(vformat("const void *args[] = { %s%s };", index_argument, property_argument(value, storage, kind)));
		line("gdnc::ptrcall_cached(cache, self->owner.object(), args, nullptr);");
	} else {
		const String moved = declare_property_result(bind, storage);
		if (index >= 0) {
			line("const void *args[] = { &index };");
		}
		line(vformat("gdnc::ptrcall_cached(cache, self->owner.object(), %s, &direct);", index >= 0 ? "args" : "nullptr"));
		store_property_result(bind, storage, moved, value);
	}
	depth--;
	line("}");
	return true;
}

// emit_member() through ClassDB, as the interpreter's SET_MEMBER and
// GET_MEMBER: the engine class's property, never the script's _get/_set.
void ScriptEmitter::emit_member_lookup(const IROp &p_op, bool p_set) {
	const String name = text(p_op, "name");
	line("{");
	depth++;
	if (p_set) {
		const String value = read(address(p_op, "value"));
		line(vformat("const Variant &value = gdnc::as_variant(%s);", value));
		line(vformat("const Error set = gdnc::class_set_property(self->owner.object(), %s, value);", cached_name(name)));
		line("if (set != OK) {");
		depth++;
		// Release: SET_MEMBER checks nothing and goes on.
		line(fail_runtime_or(vformat("set == ERR_UNAVAILABLE ? String(\"Internal error setting property: \") + %s : vformat(\"Error setting property '%%s' with value of type %%s.\", %s, Variant::get_type_name(value.get_type()))", string_expr(message_name(name)), string_expr(message_name(name))), ""));
		depth--;
		line("}");
	} else {
		line(store(address(p_op, "target"), vformat("gdnc::class_get_property(self->owner.object(), %s)", cached_name(name))));
	}
	depth--;
	line("}");
}

} // namespace gdnc::emitter_internal
