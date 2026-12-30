// ScriptEmitter: loops, `and`/`or`, ternaries, casts, assert, typed and
// untyped containers, and indexed and keyed access. See
// gdnc_emitter_internal.h.

#include "gdnc_emitter_internal.h"

namespace gdnc::emitter_internal {

// Loops (write_for() and friends in gdscript_byte_codegen.cpp). A `for`
// becomes a C++ `while` over Variant::iter_init/iter_next/iter_get, or an
// int64_t counter for `range()` loops and int containers, or an index
// into an Array container, as the interpreter's per-type opcodes.
// The size a counted loop's index runs to, read at every step as the
// interpreter does: the int, or the Array's or packed array's size.
static String loop_size(bool p_int_container, const char *p_packed_container, const String &p_v, const String &p_container) {
	if (p_int_container) {
		return p_v + "size";
	}
	return p_packed_container != nullptr ? vformat("gdnc::packed_size<%s>(%sarray)", p_packed_container, p_v) : vformat("gdnc::array_size(%s)", p_container);
}

// Splitting a loop (gdnc::Project::split_loops). A browser runs a
// function's first call in code compiled quickly, and moves to optimised
// code only at a later call, so a long loop in a function called once
// would run to its end unoptimised. The outermost loop's `while` becomes
// the body of a lambda that stops after a number of passes, which
// gdnc::run_loop() calls until the loop ends:
//
//     struct Loop0 { int64_t l4_i; int64_t for0_count; ... };
//     Loop0 gdnc_loop = { l4_i, for0_count, ... };
//     if (gdnc::run_loop<false, true>(gdnc_loop, [&, self](Loop0 &gdnc_state, int64_t gdnc_passes) ... {
//         int64_t l4_i = gdnc_state.l4_i; ...
//         while (...) { ... }
//         gdnc_state.l4_i = l4_i; ...
//     })) { return; }
//     l4_i = gdnc_loop.l4_i; ...
//
// The native variables it uses are carried in the struct, so each batch
// holds them in registers; all else is captured by reference, which is
// always right and only slower.

// A loop known to run at most this many passes is not split.
static constexpr int64_t SHORT_LOOP = 32;

// Whether the loop starting at the current op is split: the outermost of a
// function that does not await.
bool ScriptEmitter::splits_loop() const {
	return project.split_loops && !coroutine && loops.is_empty();
}

// Whether the loop of the current op, its list or range, goes over a
// container, or counts to a container's size: most are short, in functions
// called often, where a batch's call costs more than it can save (a real
// game ran 3 % slower with them split).
bool ScriptEmitter::loops_over_container() const {
	const IROp &source = function->ops[current_op];
	if (source.op == StringName("for_list_assignment")) {
		const GDScriptDataType &type = address(source, "list").type;
		if (type.kind != GDScriptDataType::BUILTIN || type.builtin_type != Variant::INT) {
			return true;
		}
	}
	for (int i = loops[loops.size() - 1].first_op + 1; i < current_op; i++) {
		const IROp &op = function->ops[i];
		const String called = op.op == StringName("call_builtin_type") ? text(op, "method") : op.op == StringName("call_gdscript_utility") || op.op == StringName("call") ? text(op, "function") : String();
		if (called == "size" || called == "len" || called == "length") {
			return true;
		}
	}
	return false;
}

// Only a single indexed access to a local, surrounded by plain scalar
// arithmetic. No calls, nested loops, other array uses or Variant
// destruction: the private storage checked on entry cannot change.
int ScriptEmitter::packed_loop_access(int p_start) const {
	int access = -1;
	for (int i = p_start + 1; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		const String name = op.op;
		if (name == "endwhile" || name == "endfor") {
			return access;
		}
		if (name == "start_block" || name == "end_block" || name == "endif" || (name == "clear_temporaries" && list(op, "addresses").is_empty())) {
			continue;
		}
		const IRAddress *base = nullptr;
		if (name == "get" || name == "set") {
			base = &address(op, name == "get" ? "source" : "target");
			bool numeric = false;
			if (access >= 0 || base->mode != Address::LOCAL_VARIABLE || kind_of(address(op, "index").type) != Kind::INT) {
				return -1;
			}
			if (!base->type.has_type()) {
				// Only a hint. The checked view is empty on a type mismatch.
				if (name != "set" || !packed_hints.has(base->slot) || kind_of(address(op, "source").type) != Kind::INT) {
					return -1;
				}
			} else if (base->type.kind != GDScriptDataType::BUILTIN || !packed_class(base->type.builtin_type, &numeric) || !numeric) {
				return -1;
			}
			access = i;
		} else if (name == "binary_operator") {
			const String symbol = text(op, "operator");
			if (symbol != "+" && symbol != "-" && symbol != "*" && symbol != "<=" && symbol != "<" && symbol != "==" && symbol != ">=" && symbol != ">") {
				return -1;
			}
		} else if (name != "while" && name != "if" && name != "assign") {
			return -1;
		}
		for (const IRField &field : op.fields) {
			if (field.kind == IRField::ADDRESS && &field.address != base) {
				const IRAddress &a = field.address;
				const Kind kind = kind_of(a.type);
				if ((a.mode != Address::LOCAL_VARIABLE && a.mode != Address::TEMPORARY && a.mode != Address::CONSTANT && a.mode != Address::FUNCTION_PARAMETER) ||
						(kind != Kind::INT && kind != Kind::FLOAT && kind != Kind::BOOL)) {
					return -1;
				}
			}
		}
	}
	return -1;
}

// packed_loop_access has already excluded calls, aliases and non-scalar
// work. Recognise a single induction variable and a constant store at i
// or i - origin. Keep the original loop for negative indices, sharing,
// overflow, split loops and debugging. The counter remains live on exit.
void ScriptEmitter::emit_strided_store(const Loop &p_loop) {
	if (p_loop.is_for || project.split_loops || releases_in_loop()) {
		return;
	}
	const Vector<IROp> &ops = function->ops;
	const IROp *body[6];
	int n = 0;
	for (int i = current_op + 1; i < ops.size(); i++) {
		const IROp &op = ops[i];
		if (op.op == StringName("endwhile")) {
			break;
		}
		if (op.op == StringName("start_block") || op.op == StringName("end_block") || op.op == StringName("clear_temporaries")) {
			continue;
		}
		if (n == 6) {
			return;
		}
		body[n++] = &op;
	}
	if ((n != 5 && n != 6) || body[0]->op != StringName("binary_operator") || body[1]->op != StringName("while") ||
			body[n - 3]->op != StringName("set") || body[n - 2]->op != StringName("binary_operator") || body[n - 1]->op != StringName("assign")) {
		return;
	}
	const IROp &test = *body[0];
	const IROp &set = *body[n - 3];
	const IROp &add = *body[n - 2];
	const String cmp = text(test, "operator");
	const IRAddress &counter = address(test, "left");
	const IRAddress &limit = address(test, "right");
	const IRAddress &step = address(add, "right");
	const IRAddress &value = address(set, "source");
	const IRAddress &at = address(set, "index");
	const auto induction = [&](const IRAddress &a) {
		return a.mode == Address::LOCAL_VARIABLE && a.slot == counter.slot && kind_of(a.type) == Kind::INT;
	};
	const auto invariant = [&](const IRAddress &a) {
		return kind_of(a.type) == Kind::INT && !a.fold.is_valid() && (a.mode == Address::CONSTANT || a.mode == Address::FUNCTION_PARAMETER ||
				(a.mode == Address::LOCAL_VARIABLE && a.slot != counter.slot));
	};
	const auto feeds = [](const IROp &op, const IRAddress &a) {
		const IRAddress &out = address(op, "target");
		return out.mode == Address::TEMPORARY && a.mode == out.mode && out.slot == a.slot && kind_of(out.type) == kind_of(a.type);
	};
	const IRAddress &base = address(set, "target");
	if ((cmp != "<=" && cmp != "<") || !induction(counter) || !invariant(limit) || !invariant(step) ||
			!feeds(test, address(*body[1], "condition")) || !induction(address(add, "left")) || text(add, "operator") != "+" ||
			!feeds(add, address(*body[n - 1], "source")) || !induction(address(*body[n - 1], "target")) ||
			value.mode != Address::CONSTANT || !invariant(value) ||
			(base.type.has_type() && Variant::get_indexed_element_type(base.type.builtin_type) != Variant::INT)) {
		return;
	}
	String first = read(counter);
	if (n == 6) {
		const IROp &sub = *body[2];
		if (sub.op != StringName("binary_operator") || text(sub, "operator") != "-" || !induction(address(sub, "left")) ||
				!invariant(address(sub, "right")) || !feeds(sub, at)) {
			return;
		}
		first = vformat("gdnc::wrap_sub(%s, %s)", first, read(address(sub, "right")));
	} else if (!induction(at)) {
		return;
	}
	line("#ifndef DEBUG_ENABLED");
	line(vformat("if (%s %s %s && %s > 0) {", read(counter), cmp, read(limit), read(step)));
	depth++;
	line(vformat("const int64_t first = %s;", first));
	line(vformat("const int64_t last = %s;", cmp == "<" ? vformat("gdnc::wrap_sub(%s, 1)", read(limit)) : read(limit)));
	line(vformat("const uint64_t distance = uint64_t(last) - uint64_t(%s);", read(counter)));
	line(vformat("if (last <= gdnc::wrap_sub(INT64_MAX, %s) && distance < INT64_MAX && packed%d.contains(first, distance + 1)) {", read(step), p_loop.id));
	depth++;
	line(vformat("const uint64_t stride = uint64_t(%s);", read(step)));
	line("uint64_t offset = 0;");
	line("if (stride <= distance / 3) {");
	depth++;
	line("for (; offset <= distance - 3 * stride; offset += 4 * stride) {");
	depth++;
	for (int k = 0; k < 4; k++) {
		line(vformat("packed%d.save(first + offset + %d * stride, %s);", p_loop.id, k, read(value)));
	}
	depth--;
	line("}");
	depth--;
	line("}");
	line("for (; offset <= distance; offset += stride) {");
	line(vformat("\tpacked%d.save(first + offset, %s);", p_loop.id, read(value)));
	line("}");
	line(vformat("%s = gdnc::wrap_add(%s, int64_t(offset));", read(counter), read(counter)));
	depth--;
	line("}");
	depth--;
	line("}");
	line("#endif");
}

// The start of a loop's C++ `while`.
void ScriptEmitter::open_loop(Loop &p_loop, const String &p_condition) {
	if (!coroutine && (!p_loop.is_for || (p_loop.range && kind_of(address(function->ops[current_op], "variable").type) == Kind::INT))) {
		p_loop.packed_access = packed_loop_access(current_op);
		if (p_loop.packed_access >= 0) {
			const IROp &op = function->ops[p_loop.packed_access];
			const IRAddress &base = address(op, op.op == StringName("get") ? "source" : "target");
			line("{");
			depth++;
			line(vformat("const gdnc::PackedLoop<%s> packed%d(%s);", packed_class(base.type.has_type() ? base.type.builtin_type : packed_hints[base.slot]), p_loop.id, read(base)));
			emit_strided_store(p_loop);
		}
	}
	if (p_loop.split) {
		p_loop.split_at = out.length();
		in_split_loop = true;
	}
	line(vformat("while (%s) {", p_condition));
	depth++;
	if (p_loop.split && p_loop.batch_bound.is_empty()) {
		line("if (gdnc_passes-- == 0) {");
		line("\tgdnc_end = gdnc::LOOP_PAUSED;");
		line("\tbreak;");
		line("}");
	}
}

// Whether generated code `p_code` names the variable `p_name`.
static bool mentions(const String &p_code, const String &p_name) {
	for (int at = p_code.find(p_name); at >= 0; at = p_code.find(p_name, at + 1)) {
		const int end = at + p_name.length();
		if ((at == 0 || !is_ascii_identifier_char(p_code[at - 1])) && (end >= p_code.length() || !is_ascii_identifier_char(p_code[end]))) {
			return true;
		}
	}
	return false;
}

// Whether every pass of the loop ending at the current op writes the local
// or temporary `p_name` before any read, and nothing after the loop uses
// it, so a batch need not carry it. Only writes that cannot fail count: a
// release build goes on after a failed read of an element, say, with the
// variable's old value.
bool ScriptEmitter::rewritten_each_pass(const Loop &p_loop, const String &p_name) const {
	const Vector<IROp> &ops = function->ops;
	const auto uses = [&](const IRField &p_field) {
		bool used = false;
		p_field.for_each_address([&](const IRAddress &a) {
			used = used || ((a.mode == Address::LOCAL_VARIABLE || a.mode == Address::TEMPORARY) && vformat("%s%d_%s", a.mode == Address::TEMPORARY ? "t" : "l", a.slot, variable_suffix(a.mode, a.slot, kind_of(a.type))) == p_name);
		});
		return used;
	};
	for (int i = current_op + 1; i < ops.size(); i++) {
		for (const IRField &field : ops[i].fields) {
			if (uses(field)) {
				return false;
			}
		}
	}
	int nesting = 0;
	for (int i = p_loop.first_op + 1; i < current_op; i++) {
		const IROp &op = ops[i];
		const uint32_t flags = op_flags(op.op);
		nesting += (flags & OP_OPENS) ? 1 : ((flags & OP_CLOSES) ? -1 : 0);
		const bool loop_variable = op.op == StringName("for");
		bool certain = loop_variable || op.op == StringName("assign") || op.op == StringName("binary_operator") || op.op == StringName("unary_operator");
		bool written = false;
		bool read = false;
		for (const IRField &field : op.fields) {
			if (uses(field)) {
				(strcmp(field.key, loop_variable ? "variable" : "target") == 0 ? written : read) = true;
			}
			certain = certain && (field.kind != IRField::ADDRESS || field.address.mode == Address::NIL || is_native(kind_of(field.address.type)));
		}
		if (read || written) {
			return written && !read && certain && nesting == 0;
		}
	}
	return false;
}

// The end of a loop's C++ `while`; of a split one, the lambda around it.
void ScriptEmitter::close_loop(const Loop &p_loop) {
	depth--;
	line("}");
	if (!p_loop.split) {
		return;
	}
	in_split_loop = false;
	const String body = out.substr(p_loop.split_at);
	out = out.substr(0, p_loop.split_at);

	Vector<Pair<String, String>> carried; // Type, name.
	Vector<Pair<String, String>> fresh;
	for (int i = 0; i < function->params.size(); i++) {
		const Kind kind = kind_of(function->params[i].type);
		const String name = vformat("p%d", i);
		bool used = false; // By an op: the debugger's snapshots name every parameter.
		for (int j = p_loop.first_op + 1; j < current_op; j++) {
			for (const IRField &field : function->ops[j].fields) {
				field.for_each_address([&](const IRAddress &a) {
					used = used || (a.mode == Address::FUNCTION_PARAMETER && a.slot == function->params[i].slot);
				});
			}
		}
		if (is_native(kind) && used) {
			carried.push_back(Pair<String, String>(cpp_type(kind), name));
		}
	}
	bool nested = false;
	HashSet<String> seen;
	for (int i = p_loop.first_op + 1; i < current_op; i++) {
		nested = nested || function->ops[i].op == StringName("start_for") || function->ops[i].op == StringName("start_while_condition");
		for (const IRField &field : function->ops[i].fields) {
			field.for_each_address([&](const IRAddress &a) {
				if (a.mode != Address::LOCAL_VARIABLE && a.mode != Address::TEMPORARY) {
					return;
				}
				const Kind kind = kind_of(a.type);
				const bool array = a.mode == Address::LOCAL_VARIABLE && native_arrays.has(a.slot);
				const String name = vformat("%s%d_%s", a.mode == Address::TEMPORARY ? "t" : "l", a.slot, variable_suffix(a.mode, a.slot, kind));
				if ((!array && !is_native(kind)) || seen.has(name) || !mentions(body, name)) {
					return;
				}
				seen.insert(name);
				const String type = array ? vformat("gdnc::NativeArray<%s>", cpp_type(native_arrays[a.slot])) : String(cpp_type(kind));
				(!array && rewritten_each_pass(p_loop, name) ? fresh : carried).push_back(Pair<String, String>(type, name));
			});
		}
	}
	for (const Pair<String, String> &control : p_loop.controls) {
		const bool constant_step = p_loop.range && !p_loop.variable_step && control.second.ends_with("_step");
		const bool computed = !p_loop.batch_bound.is_empty() && control.second.ends_with("_more"); // From the bound, below.
		if (!constant_step && !computed && (mentions(body, control.second) || control.second == p_loop.batch_bound)) {
			carried.push_back(control);
		}
	}

	const String type = vformat("Loop%d", p_loop.id);
	const auto each = [&](const char *p_format) { // %t: a value's type; %n: its name; %m, %e: around it, a move if it is an array.
		for (const Pair<String, String> &value : carried) {
			const bool array = value.first.begins_with("gdnc::NativeArray");
			line(String(p_format).replace("%t", value.first).replace("%m", array ? "std::move(" : "").replace("%e", array ? ")" : "").replace("%n", value.second));
		}
	};
	line("{");
	depth++;
	line(vformat("struct %s {", type));
	depth++;
	each("%t %n;");
	depth--;
	line("};");
	line(vformat("%s gdnc_loop = {", type));
	depth++;
	each("%m%n%e,");
	depth--;
	line("};");
	const bool small = !nested && current_op - p_loop.first_op <= 24; // Ops.
	line(vformat("if (gdnc::run_loop<%s, %s>(gdnc_loop, [&, self%s](%s &gdnc_state, int64_t gdnc_passes) __attribute__((always_inline)) -> gdnc::LoopEnd {", nested ? "true" : "false", small ? "true" : "false", mentions(body, "divisors_here") ? ", divisors_here" : "", type));
	depth++;
	each("%t %n = %mgdnc_state.%n%e;");
	for (const Pair<String, String> &value : fresh) {
		line(vformat("%s %s{};", value.first, value.second));
	}
	line("gdnc::LoopEnd gdnc_end = gdnc::LOOP_DONE;");
	const String v = vformat("for%d_", p_loop.id);
	const String bound = p_loop.batch_bound;
	if (p_loop.range && !p_loop.variable_step) {
		// Not carried, so the compiler still knows its value.
		line(vformat("const int64_t %sstep = %s;", v, p_loop.step));
	}
	if (!bound.is_empty()) {
		// The batch's passes as the loop's own bound, not a count of them:
		// nothing is added to a pass.
		line(vformat("const int64_t gdnc_bound = %s;", bound));
		line(vformat("if (%scount < %s && uint64_t(%s) - uint64_t(%scount) > uint64_t(gdnc_passes)) {", v, bound, bound, v));
		line(vformat("\t%s = %scount + gdnc_passes;", bound, v));
		line("}");
		// What the loop's own test says of these, where the compiler sees
		// it: it then knows the number of passes, and can unroll them.
		line(vformat("bool %smore = %scount < %s;", v, v, bound));
	}
	out += body;
	if (!bound.is_empty()) {
		line(vformat("if (!%smore && %s != gdnc_bound) {", v, bound));
		line("\tgdnc_end = gdnc::LOOP_PAUSED;");
		line("}");
		line(vformat("%s = gdnc_bound;", bound));
	}
	each("gdnc_state.%n = %m%n%e;");
	line("return gdnc_end;");
	depth--;
	line("})) {");
	line("\treturn;");
	line("}");
	each("%n = %mgdnc_loop.%n%e;");
	depth--;
	line("}");
}

// A fresh local PackedStringArray filled by a pure integer range loop
// and consumed only by a literal separator's join(). Keep normal loop
// control and arithmetic. Only the intermediate strings and array writes
// disappear. A later use, alias or callback must see the ordinary array.
int ScriptEmitter::decimal_join_end() const {
	const Vector<IROp> &ops = function->ops;
	const int start = current_op;
	if (coroutine || project.split_loops || !loops.is_empty() || releases_in_loop() || start < 4 || start + 9 >= ops.size() ||
			ops[start - 4].op != StringName("construct") || !list(ops[start - 4], "args").is_empty() ||
			ops[start - 3].op != StringName("assign") || ops[start - 2].op != StringName("clear_temporaries") || ops[start - 1].op != StringName("start_block") ||
			ops[start + 1].op != StringName("for_range_assignment") || ops[start + 2].op != StringName("for") ||
			ops[start + 3].op != StringName("start_block")) {
		return -1;
	}
	const IRAddress &parts = address(ops[start - 3], "target");
	const IRAddress &made = address(ops[start - 4], "target");
	const auto same = [](const IRAddress &a, const IRAddress &b) {
		return a.mode == b.mode && a.slot == b.slot && a.type == b.type && a.fold.is_null() && b.fold.is_null();
	};
	if (parts.mode != Address::LOCAL_VARIABLE || parts.type.builtin_type != Variant::PACKED_STRING_ARRAY ||
			made.mode != Address::TEMPORARY || made.type.builtin_type != Variant::PACKED_STRING_ARRAY ||
			!same(made, address(ops[start - 3], "source"))) {
		return -1;
	}
	int i = start + 4;
	while (i < ops.size() && ops[i].op == StringName("binary_operator")) {
		const String op = text(ops[i], "operator");
		if ((op != "+" && op != "-" && op != "*" && op != "&" && op != "|" && op != "^") ||
				address(ops[i], "target").mode != Address::TEMPORARY) {
			return -1;
		}
		i++;
	}
	if (i + 5 >= ops.size() || ops[i].op != StringName("call_utility") || text(ops[i], "function") != "str" ||
			list(ops[i], "args").size() != 1 || ops[i + 1].op != StringName("call_builtin_type") ||
			ops[i + 2].op != StringName("end_block") || ops[i + 3].op != StringName("endfor") ||
			ops[i + 4].op != StringName("end_block") || ops[i + 5].op != StringName("call_builtin_type")) {
		return -1;
	}
	const IROp &append = ops[i + 1];
	const IROp &join = ops[i + 5];
	const IRAddress &value = address(ops[i], "target");
	const IRAddress &separator = address(join, "base");
	if (text(append, "method") != "append" || address(append, "target").mode != Address::NIL ||
			!same(parts, address(append, "base")) || list(append, "args").size() != 1 ||
			value.mode != Address::TEMPORARY || value.type.builtin_type != Variant::STRING ||
			!same(value, list(append, "args")[0]) || text(join, "method") != "join" ||
			separator.mode != Address::CONSTANT || separator.fold.is_valid() || separator.constant.get_type() != Variant::STRING ||
			list(join, "args").size() != 1 || !same(parts, list(join, "args")[0]) || !same(value, address(join, "target"))) {
		return -1;
	}
	for (int j = start + 1; j < ops.size(); j++) {
		if (j == i + 1 || j == i + 5) {
			continue;
		}
		bool unsafe = false;
		for (const IRField &field : ops[j].fields) {
			field.for_each_address([&](const IRAddress &a) {
				if (a.mode == parts.mode && a.slot == parts.slot) {
					unsafe = true;
				}
				if (j <= i && !(j == i && same(value, a)) &&
						(kind_of(a.type) != Kind::INT || a.fold.is_valid() || (a.mode != Address::CONSTANT &&
								a.mode != Address::LOCAL_VARIABLE && a.mode != Address::FUNCTION_PARAMETER && a.mode != Address::TEMPORARY))) {
					unsafe = true;
				}
			});
		}
		if (unsafe) {
			return -1;
		}
	}
	return i + 5;
}

bool ScriptEmitter::emit_loop_op(const IROp &p_op, const String &p_op_name) {
	if (p_op_name == "start_for") {
		Loop loop;
		loop.id = next_loop_id++;
		loop.is_for = true;
		loop.range = text(p_op, "range") == "true";
		loop.first_op = current_op;
		loop.split = splits_loop();
		loops.push_back(loop);
		line("{");
		depth++;
		return true;
	}
	if (loops.is_empty()) {
		return fail(p_op.line, vformat("'%s' outside a loop", p_op_name));
	}
	Loop &loop = loops.write[loops.size() - 1];
	const String v = vformat("for%d_", loop.id);
	if (loop.split && (p_op_name == "for_list_assignment" || p_op_name == "for_range_assignment") && loops_over_container()) {
		loop.split = false;
	}
	if (p_op_name == "for_list_assignment") {
		const IRAddress &list = address(p_op, "list");
		const bool builtin = list.type.kind == GDScriptDataType::BUILTIN;
		loop.object_container = engine_class_of(list.type) != StringName();
		loop.int_container = builtin && list.type.builtin_type == Variant::INT && kind_of(list.type) == Kind::INT;
		loop.array_container = builtin && list.type.builtin_type == Variant::ARRAY;
		loop.packed_container = builtin && kind_of(list.type) == Kind::VARIANT ? packed_class(list.type.builtin_type) : nullptr;
		if (loop.packed_container != nullptr) {
			loop.packed_element = kind_of_builtin(Variant::get_indexed_element_type(list.type.builtin_type));
		} else if (builtin && list.type.builtin_type == Variant::PACKED_STRING_ARRAY) {
			// Its Strings copied from the array (gdnc::packed_string_get()).
			loop.packed_container = "PackedStringArray";
			loop.packed_element = Kind::VARIANT;
		}
		switch (builtin && !loop.int_container ? list.type.builtin_type : Variant::NIL) {
			case Variant::FLOAT:
			case Variant::VECTOR2:
			case Variant::VECTOR2I:
			case Variant::VECTOR3:
			case Variant::VECTOR3I:
			case Variant::STRING:
				loop.bounded = list.type.builtin_type;
				break;
			default:
				break;
		}
		if (loop.int_container) {
			declare_local("int64_t", v + "size", read(list));
			loop.batch_bound = v + "size";
			if (list.mode == Address::CONSTANT && int64_t(list.constant) <= SHORT_LOOP) {
				loop.split = false;
			}
		} else if (loop.bounded != Variant::NIL && loop.bounded != Variant::STRING) {
			// The bounds, as the opcodes read them from the loop's copy of
			// the container: a float counts from 0 to it; a Vector2 or
			// Vector2i from x to y; a Vector3 or Vector3i from x to y by z
			// (in double for the float vectors).
			const String list_value = read(list);
			const bool ints = loop.bounded == Variant::VECTOR2I || loop.bounded == Variant::VECTOR3I;
			const char *type = ints ? "int64_t" : "double";
			if (loop.bounded == Variant::FLOAT) {
				declare_local(type, v + "from", "0.0");
				declare_local(type, v + "to", list_value);
			} else {
				declare_local(type, v + "from", vformat("%s(%s.x)", type, list_value));
				declare_local(type, v + "to", vformat("%s(%s.y)", type, list_value));
				if (loop.bounded == Variant::VECTOR3 || loop.bounded == Variant::VECTOR3I) {
					declare_local(type, v + "step", vformat("%s(%s.z)", type, list_value));
				}
			}
		} else if (const uint32_t slot = loop_slots(current_op); slot != 0) {
			loop.counter = vformat("l%d_v", slot);
			loop.container = vformat("l%d_v", slot + 1);
			line(vformat("gdnc::assign(%s, gdnc::as_variant(%s));", loop.container, read(list)));
		} else if (loop.array_container || loop.packed_container || loop.bounded == Variant::STRING) {
			// A reference to the array, as the interpreter iterates it even if
			// the variable changes; read natively (gdnc::array_at(),
			// gdnc::packed_get()).
			if (coroutine) {
				declare_local("Variant", v + "array", vformat("gdnc::as_variant(%s)", read(list)));
			} else {
				line(vformat("gdnc::LocalVariant %sarray_storage;", v));
				line(vformat("%sarray_storage = gdnc::as_variant(%s);", v, read(list)));
				line(vformat("const Variant &%sarray = %sarray_storage.get();", v, v));
			}
		} else if (coroutine) {
			declare_local("Variant", v + "container", read(list));
		} else {
			// Over gdnc::LocalVariant, as the counter below: no engine call
			// to make or destroy a Variant that holds no reference count.
			line(vformat("gdnc::LocalVariant %scontainer_storage;", v));
			line(vformat("%scontainer_storage = gdnc::as_variant(%s);", v, read(list)));
			line(vformat("Variant &%scontainer = %scontainer_storage.get();", v, v));
		}
		return true;
	}
	if (p_op_name == "for_range_assignment") {
		GDScriptDataType int_type;
		int_type.kind = GDScriptDataType::BUILTIN;
		int_type.builtin_type = Variant::INT;
		for (const char *key : { "from", "to", "step" }) {
			const IRAddress &value = address(p_op, key);
			const String converted_value = converted(read(value), kind_of(value.type), int_type);
			if (converted_value.is_empty()) {
				return false;
			}
			declare_local("int64_t", v + key, converted_value);
			loop.step = converted_value; // The last of the three.
		}
		const IRAddress &step = address(p_op, "step");
		loop.variable_step = step.mode != Address::CONSTANT;
		if (!loop.variable_step && step.constant.get_type() == Variant::INT && int64_t(step.constant) == 1) {
			loop.batch_bound = v + "to";
			const IRAddress &from = address(p_op, "from");
			const IRAddress &to = address(p_op, "to");
			if (from.mode == Address::CONSTANT && to.mode == Address::CONSTANT && from.constant.get_type() == Variant::INT && to.constant.get_type() == Variant::INT && (int64_t(to.constant) <= int64_t(from.constant) || uint64_t(to.constant) - uint64_t(from.constant) <= uint64_t(SHORT_LOOP))) {
				loop.split = false;
			}
		}
		return true;
	}
	if (p_op_name == "for") {
		const IRAddress &variable = address(p_op, "variable");
		const bool conversion = text(p_op, "conversion") == "true";
		const bool loop_kept = !loop.counter.is_empty();
		if (!loop_kept) {
			loop.container = v + (loop.array_container ? "array" : "container");
			loop.counter = v + "counter";
		}
		// A coroutine's element is read in a block of its own, not kept in the
		// frame: that would hold an object after the loop's variable lets go.
		bool value_open = false;
		const auto open_value = [&]() {
			if (coroutine) {
				line("{");
				depth++;
				value_open = true;
			}
		};
		const auto close_value = [&]() {
			if (value_open) {
				depth--;
				line("}");
			}
		};
		String value;
		Kind value_kind;
		if (loop.range) {
			declare_local("int64_t", v + "count", v + "from");
			declare_local("bool", v + "more", vformat("%sfrom == %sto ? false : (%sfrom < %sto ? %sstep > 0 : %sstep < 0)", v, v, v, v, v, v));
			if (loop.variable_step) {
				// The interpreter's test after each step, `(step < 0 && count <=
				// to) || (step > 0 && count >= to)` ends the loop, is `count <
				// to` going up and `count > to` going down: the loop is entered
				// only with a step of its direction (never 0), which does not
				// change, and ~x reverses the order of ints exactly. So one
				// compare, with the step's sign tested once here.
				declare_local("int64_t", v + "flip", vformat("%sstep < 0 ? -1 : 0", v));
			}
			release_slots(current_op, v + "more");
			if (!conversion) {
				check_native_ranges(variable, v);
				if (!loop.batch_bound.is_empty() && !releases_in_loop() && !emit_parallel_range(loop, v)) {
					return false;
				}
			}
			open_loop(loop, v + "more");
			value = v + "count";
			value_kind = Kind::INT;
		} else if (loop.bounded == Variant::STRING) {
			// ITERATE_STRING: each character as a String (substr(i, 1)) of
			// the loop's copy, whose length does not change.
			declare_local("int64_t", v + "size", vformat("gdnc::string_length(%sarray)", v));
			declare_local("int64_t", v + "count", "0");
			declare_local("bool", v + "more", v + "size > 0");
			release_slots(current_op, v + "more");
			// Into the loop's variable itself where it takes the String as
			// it is, as ITERATE_STRING writes its iterator.
			const bool in_place = !conversion && is_variant_variable(variable);
			String character = write(variable);
			if (!in_place) {
				character = v + "character";
				if (coroutine) {
					declare_local("Variant", character, "Variant()");
				} else {
					line(vformat("gdnc::LocalVariant %scharacter_storage;", v));
					line(vformat("Variant &%scharacter = %scharacter_storage.get();", v, v));
				}
			}
			open_loop(loop, v + "more");
			// Made in the character's Variant, as ITERATE_STRING makes it in
			// its iterator.
			line(vformat("gdnc::string_character(%sarray, %scount, %s);", v, v, character));
			if (in_place) {
				return true;
			}
			value = character;
			value_kind = Kind::VARIANT;
		} else if (loop.bounded != Variant::NIL) {
			const bool ints = loop.bounded == Variant::VECTOR2I || loop.bounded == Variant::VECTOR3I;
			declare_local(ints ? "int64_t" : "double", v + "count", v + "from");
			const bool stepped = loop.bounded == Variant::VECTOR3 || loop.bounded == Variant::VECTOR3I;
			declare_local("bool", v + "more", stepped ? vformat("%sfrom == %sto ? false : (%sfrom < %sto ? %sstep > 0 : %sstep < 0)", v, v, v, v, v, v) : vformat("%sfrom < %sto", v, v));
			release_slots(current_op, v + "more");
			open_loop(loop, v + "more");
			value = v + "count";
			value_kind = ints ? Kind::INT : Kind::FLOAT;
		} else if (loop.int_container || loop.array_container || loop.packed_container) {
			declare_local("int64_t", v + "count", "0");
			declare_local("bool", v + "more", vformat("%s > 0", loop_size(loop.int_container, loop.packed_container, v, loop.container)));
			release_slots(current_op, v + "more");
			const bool string_storage = loop.packed_container && loop.packed_element == Kind::VARIANT && (conversion || !is_variant_variable(variable));
			if (string_storage) {
				if (coroutine) {
					declare_local("Variant", v + "element", "Variant()");
				} else {
					line(vformat("gdnc::LocalVariant %selement_storage;", v));
					line(vformat("Variant &%selement = %selement_storage.get();", v, v));
				}
			}
			if (loop.packed_container && !conversion && !releases_in_loop() && !emit_packed_range(loop, v)) {
				return false;
			}
			if (loop.int_container && !conversion && !releases_in_loop() && !emit_parallel_range(loop, v)) {
				return false;
			}
			open_loop(loop, v + "more");
			if (loop.int_container) {
				value = v + "count";
				value_kind = Kind::INT;
			} else if (loop.packed_container && loop.packed_element == Kind::VARIANT) {
				// ITERATE_PACKED_STRING_ARRAY: the String copied into the loop's
				// variable where it takes it as it is, as into its iterator.
				// Always in range: the copy is this loop's alone.
				if (!conversion && is_variant_variable(variable)) {
					line(vformat("gdnc::packed_string_get(%sarray, %scount, %s);", v, v, write(variable)));
					return true;
				}
				line(vformat("gdnc::packed_string_get(%sarray, %scount, %selement);", v, v, v));
				value = v + "element";
				value_kind = Kind::VARIANT;
			} else if (loop.packed_container) {
				// Always in range: the copy is this loop's alone.
				value_kind = loop.packed_element;
				declare_local(cpp_type(value_kind), v + "element", zero_value(value_kind));
				line(vformat("gdnc::packed_get<%s>(%sarray, %scount, %selement);", loop.packed_container, v, v, v));
				value = v + "element";
			} else {
				// A reference, used at once, saves a copy.
				open_value();
				line(vformat("const Variant &%svalue = gdnc::array_at(%s, %scount);", v, loop.container, v));
				value = v + "value";
				value_kind = Kind::VARIANT;
			}
		} else {
			// OPCODE_ITERATE_BEGIN_DICTIONARY leaves the counter if the Dictionary is
			// empty; the extension's iter_init() writes over it all the same,
			// without freeing what it holds.
			const bool kept_dictionary = loop_kept && over_dictionary(current_op);
			if (loop_kept) {
				if (!kept_dictionary) {
					line(vformat("gdnc::clear(%s);", loop.counter)); // OPCODE_ITERATE_BEGIN.
				}
			} else if (coroutine) {
				declare_local("Variant", v + "counter", "Variant()");
			} else {
				declare_storage("Variant", v + "counter");
			}
			declare_local("bool", v + "valid", kept_dictionary ? "true" : "false");
			const String begin = vformat("gdnc::iter_init(%s, %s, %svalid)", loop.container, loop.counter, v);
			declare_local("bool", v + "more", kept_dictionary ? vformat("gdnc::dictionary_size(%s) != 0 && (gdnc::clear(%s), %s)", loop.container, loop.counter, begin) : begin);
			line(vformat("if (!%smore && !%svalid) {", v, v));
			depth++;
			// Release: OPCODE_ITERATE_BEGIN skips the loop, OPCODE_ITERATE ends it, and
			// both go on with what iter_get() gave; the function carries on.
			line(fail_runtime_or(vformat("gdnc::iterate_error(%s, \"init\", %s)", loop.container, loop.object_container ? "true" : "false"), ""));
			depth--;
			line("}");
			if (over_dictionary(current_op)) {
				release_slots(current_op, v + "more"); // Else with the element, which an object's script gives.
			}
			// Into an untyped variable, the element made in it, as
			// OPCODE_ITERATE writes its iterator (gdnc::iter_get_into()).
			const bool into_variable = !coroutine && !conversion && !variable.type.has_type() && is_variant_variable(variable);
			if (!coroutine && !into_variable) {
				line(vformat("gdnc::LocalVariant %sstorage;", v));
			}
			open_loop(loop, v + "more");
			if (into_variable) {
				line(vformat("gdnc::iter_get_into(%s, %s, %s, %svalid);", loop.container, loop.counter, write(variable), v));
				line(vformat("if (!%svalid) {", v));
				depth++;
				line(fail_runtime_or(vformat("gdnc::iterate_error(%s, \"get\", %s)", loop.container, loop.object_container ? "true" : "false"), ""));
				depth--;
				line("}");
				return true;
			}
			// A reference, used at once (a Dictionary's key is read in
			// place, gdnc::iter_get()).
			open_value();
			if (coroutine) {
				line(vformat("gdnc::LocalVariant %sstorage;", v));
			}
			line(vformat("const Variant &%svalue = gdnc::iter_get(%s, %s, %sstorage, %svalid);", v, loop.container, loop.counter, v, v));
			line(vformat("if (!%svalid) {", v));
			depth++;
			line(fail_runtime_or(vformat("gdnc::iterate_error(%s, \"get\", %s)", loop.container, loop.object_container ? "true" : "false"), ""));
			depth--;
			line("}");
			value = v + "value";
			value_kind = Kind::VARIANT;
		}
		if (conversion) {
			const bool stored = store_converted(variable, value, value_kind);
			close_value();
			return stored;
		}
		if (value_kind == Kind::VARIANT) {
			// An element of a typed array into a variable of its type: read
			// in place (gdnc::to_value() and the others), not by
			// godot-cpp's conversion, an engine call per element.
			value = through_variant(value, value_kind, kind_of(variable.type));
		}
		line(store(variable, value));
		close_value();
		return true;
	}
	if (p_op_name == "endfor") {
		if (!loop.is_for) {
			return fail(p_op.line, "'endfor' closing a while loop");
		}
		if (loop.continued) {
			line(vformat("%snext:;", v));
		}
		if (loop.range) {
			line(vformat("%scount = gdnc::wrap_add(%scount, %sstep);", v, v, v));
			if (loop.variable_step) {
				line(vformat("%smore = (%scount ^ %sflip) < (%sto ^ %sflip);", v, v, v, v, v));
			} else {
				line(vformat("%smore = !((%sstep < 0 && %scount <= %sto) || (%sstep > 0 && %scount >= %sto));", v, v, v, v, v, v, v));
			}
		} else if (loop.bounded == Variant::STRING) {
			line(vformat("%scount++;", v));
			line(vformat("%smore = %scount < %ssize;", v, v, v));
		} else if (loop.bounded == Variant::VECTOR3 || loop.bounded == Variant::VECTOR3I) {
			line(vformat("%scount += %sstep;", v, v));
			line(vformat("%smore = !((%sstep < 0 && %scount <= %sto) || (%sstep > 0 && %scount >= %sto));", v, v, v, v, v, v, v));
		} else if (loop.bounded != Variant::NIL) {
			// ITERATE_FLOAT, ITERATE_VECTOR2, ITERATE_VECTOR2I: up by one
			// until the count reaches the bound (never, for a NaN).
			line(vformat("%scount++;", v));
			line(vformat("%smore = !(%scount >= %sto);", v, v, v));
		} else if (loop.int_container || loop.array_container || loop.packed_container) {
			line(vformat("%scount++;", v));
			line(vformat("%smore = %scount < %s;", v, v, loop_size(loop.int_container, loop.packed_container, v, loop.container)));
		} else {
			line(vformat("%smore = gdnc::iter_next(%s, %s, %svalid);", v, loop.container, loop.counter, v));
			line(vformat("if (!%smore && !%svalid) {", v, v));
			depth++;
			line(fail_runtime_or(vformat("gdnc::iterate_error(%s, \"next\", %s)", loop.container, loop.object_container ? "true" : "false"), ""));
			depth--;
			line("}");
		}
		close_loop(loop);
		if (loop.packed_access >= 0) {
			depth--;
			line("}");
		}
		depth--;
		line("}");
		loops.resize(loops.size() - 1);
		return true;
	}
	if (p_op_name == "while") {
		line(vformat("if (!(%s)) {", condition(address(p_op, "condition"))));
		line("\tbreak;");
		line("}");
		return true;
	}
	if (p_op_name == "endwhile") {
		if (loop.is_for) {
			return fail(p_op.line, "'endwhile' closing a for loop");
		}
		close_loop(loop);
		if (loop.packed_access >= 0) {
			depth--;
			line("}");
		}
		loops.resize(loops.size() - 1);
		return true;
	}
	if (p_op_name == "break") {
		line("break;");
		return true;
	}
	if (p_op_name == "continue") {
		if (loop.is_for) {
			loop.continued = true;
			line(vformat("goto %snext;", v));
		} else {
			line("continue;");
		}
		return true;
	}
	return fail(p_op.line, vformat("operation '%s'", p_op_name));
}

// The C++ condition for a value used as a boolean (JUMP_IF / JUMP_IF_NOT;
// Variant::booleanize()): an int or float is true when not zero, as C++
// has it; anything else through gdnc::booleanize().
String ScriptEmitter::condition(const IRAddress &p_address) {
	const String value = read(p_address);
	switch (kind_of(p_address.type)) {
		case Kind::BOOL:
			return value;
		case Kind::INT:
		case Kind::FLOAT:
			return vformat("(%s != 0)", value);
		default:
			return vformat("gdnc::booleanize(gdnc::as_variant(%s))", value);
	}
}

// `and`/`or` (write_and_left_operand() ... write_end_and()): the right
// operand's code runs only when the left operand does not decide.
bool ScriptEmitter::emit_logic_op(const IROp &p_op, const String &p_op_name) {
	const bool is_and = p_op_name.begins_with("and") || p_op_name == "end_and";
	if (p_op_name == "and_left_operand" || p_op_name == "or_left_operand") {
		const int id = next_logic_id++;
		logic_ops.push_back(id);
		line("{");
		depth++;
		declare_local("bool", vformat("logic%d", id), is_and ? "false" : "true");
	}
	if (logic_ops.is_empty()) {
		return fail(p_op.line, vformat("'%s' outside and/or", p_op_name));
	}
	const int id = logic_ops[logic_ops.size() - 1];
	if (p_op_name.ends_with("_operand")) {
		const String test = condition(address(p_op, "operand"));
		line(vformat(is_and ? "if (%s) {" : "if (!(%s)) {", test));
		depth++;
		return true;
	}
	// end_and / end_or: both operands passed (and) or failed (or).
	line(vformat("logic%d = %s;", id, is_and ? "true" : "false"));
	depth--;
	line("}");
	depth--;
	line("}");
	line(store(address(p_op, "target"), vformat("logic%d", id)));
	depth--;
	line("}");
	logic_ops.resize(logic_ops.size() - 1);
	return true;
}

// `a if cond else b` (write_start_ternary() ... write_end_ternary()).
bool ScriptEmitter::emit_ternary_op(const IROp &p_op, const String &p_op_name) {
	if (p_op_name == "start_ternary") {
		ternaries.push_back(address(p_op, "target"));
		return true;
	}
	if (ternaries.is_empty()) {
		return fail(p_op.line, vformat("'%s' outside a ternary", p_op_name));
	}
	const IRAddress target = ternaries[ternaries.size() - 1];
	const auto value = [&]() { return is_native(kind_of(target.type)) ? read_native(address(p_op, "value")) : read(address(p_op, "value")); };
	if (p_op_name == "ternary_condition") {
		line(vformat("if (%s) {", condition(address(p_op, "condition"))));
		depth++;
	} else if (p_op_name == "ternary_true_expr") {
		line(store(target, value()));
		depth--;
		line("} else {");
		depth++;
	} else if (p_op_name == "ternary_false_expr") {
		line(store(target, value()));
		depth--;
		line("}");
	} else { // end_ternary
		ternaries.resize(ternaries.size() - 1);
	}
	return true;
}

// GDScriptByteCodeGenerator::clear_address(): a typed builtin variable is
// reset to its type's empty value (typed containers stay typed), anything
// else to null. The bytecode generator writes these through its own
// write_* calls, which the IR does not show.
bool ScriptEmitter::emit_clear_address(const IRAddress &p_address) {
	const GDScriptDataType &type = p_address.type;
	const Kind kind = kind_of(type);
	if (is_native(kind) || type.kind != GDScriptDataType::BUILTIN || type.builtin_type == Variant::NIL || type.builtin_type == Variant::OBJECT) {
		line(store(p_address, zero_value(kind)));
		return true;
	}
	if (is_typed_container(type)) {
		// write_construct_typed_array() (or _dictionary()) with no elements.
		const String empty = empty_typed_container(write(p_address), type);
		if (empty.is_empty()) {
			return false;
		}
		line(empty);
		return true;
	}
	// Made by the engine inside the variable (one call), as the
	// interpreter's construct with no arguments, not built in godot-cpp
	// and copied there.
	if (is_variant_variable(p_address)) {
		line(vformat("gdnc::construct_empty(%s, %s);", write(p_address), type_enum(type.builtin_type)));
		return true;
	}
	line(store(p_address, vformat("Variant(%s())", Variant::get_type_name(type.builtin_type))));
	return true;
}

// `value as Type` (write_cast()).
bool ScriptEmitter::emit_cast(const IROp &p_op) {
	const GDScriptDataType &type = type_of(p_op, "type");
	const String value = read(address(p_op, "source"));
	String call;
	// A typed container casts as its plain type: write_cast() emits
	// OPCODE_CAST_TO_BUILTIN with the builtin type only.
	if (type.kind == GDScriptDataType::BUILTIN) {
		call = vformat("gdnc::cast_builtin(gdnc::as_variant(%s), %s, ret, error)", value, type_enum(type.builtin_type));
	} else if (type.kind == GDScriptDataType::NATIVE) {
		call = vformat("gdnc::cast_native(gdnc::as_variant(%s), %s, ret, error)", value, tested_class(type.native_type));
	} else if (is_script_type(type)) {
		const String script = script_class(type);
		if (script.is_empty()) {
			return false;
		}
		call = vformat("gdnc::cast_script(gdnc::as_variant(%s), %s, ret, error)", value, script);
	} else {
		return fail(p_op.line, vformat("cast to %s", type_to_text(type)));
	}
	line("{");
	depth++;
	declare_storage("Variant", "ret");
	declare_storage("String", "error");
	line(vformat("if (!%s) {", call));
	depth++;
	// Release: the opcodes check nothing and go on, with what the cast left
	// (nothing: a builtin type's empty value); a freed object crashes those
	// of an engine class or a script, so there the function is left.
	const bool builtin = type.kind == GDScriptDataType::BUILTIN;
	line(fail_runtime_or("error", builtin ? vformat("gdnc::construct_empty(ret, %s);", type_enum(type.builtin_type)) : vformat("if (gdnc::is_freed(gdnc::as_variant(%s))) { %s %s }", value, set_empty_result(), leave())));
	depth--;
	line("}");
	line(store_variant(address(p_op, "target"), "ret"));
	depth--;
	line("}");
	return true;
}

// assert(), in debug builds only, as all it evaluates (write_assert()).
bool ScriptEmitter::emit_assert(const IROp &p_op) {
	const IRAddress &message = address(p_op, "message");
	line(vformat("if (!(%s)) {", condition(address(p_op, "test"))));
	depth++;
	if (message.mode == Address::NIL) {
		line(fail_runtime("String(\"Assertion failed.\")"));
	} else {
		line(vformat("const String message = gdnc::as_variant(%s).get_type() == Variant::NIL ? String() : String(gdnc::as_variant(%s));", read(message), read(message)));
		line(fail_runtime("message.is_empty() ? String(\"Assertion failed.\") : String(\"Assertion failed: \") + message"));
	}
	depth--;
	line("}");
	return true;
}

// The engine class to type a container with for elements of engine
// class `p_class`. Compiled, project scripts are GDNCScripts, which the
// runtime counts as GDScripts (is_engine_class() in gdnc_runtime_calls.cpp)
// but the engine's own container checks do not; so Array[GDScript]
// holds Scripts. get_typed_class_name() then says Script.
String ScriptEmitter::container_class(const StringName &p_class) {
	return p_class == StringName("GDScript") ? String("Script") : String(p_class);
}

// The engine class name of a container's elements, interned once (a
// class, not a name the scripts use: no effect on name stripping).
String ScriptEmitter::element_class(const String &p_class) {
	return "&" + native_class_name(p_class);
}

// An engine class's name, as a StringName interned once per script.
String ScriptEmitter::native_class_name(const String &p_class) {
	return intern("class", "gdnc::NameConstant", "gdnc::intern_name", p_class);
}

// A typed container's element type as a gdnc::ElementType initialiser,
// or an empty string for script-typed elements (unsupported).
String ScriptEmitter::element_type(const GDScriptDataType &p_element) {
	switch (p_element.kind) {
		case GDScriptDataType::VARIANT:
			return vformat("gdnc::ElementType{ Variant::NIL, %s }", element_class(""));
		case GDScriptDataType::BUILTIN:
			return vformat("gdnc::ElementType{ %s, %s }", type_enum(p_element.builtin_type), element_class(""));
		case GDScriptDataType::NATIVE:
			return vformat("gdnc::ElementType{ Variant::OBJECT, %s }", element_class(container_class(p_element.native_type)));
		case GDScriptDataType::SCRIPT:
		case GDScriptDataType::GDSCRIPT: {
			const String script = script_class(p_element);
			return script.is_empty() ? String() : vformat("gdnc::ElementType{ Variant::OBJECT, %s, %s }", element_class(p_element.native_type), script);
		}
		default:
			fail(op_line, vformat("container element type %s", type_to_text(p_element)));
			return String();
	}
}

// An empty container of typed container type `p_type`, built once per
// script, which the tests compare with (gdnc::typed_example()): the name of
// the function that returns it, or an empty string where an Array's
// element type is untyped (which no example can stand for) or a script
// has no compiled class. `r_scripted` tells whether an element type is a
// script's: those tests also take the element types, and the function
// itself rather than its value (gdnc::TypedExample).
String ScriptEmitter::typed_example(const GDScriptDataType &p_type, bool &r_scripted) {
	r_scripted = false;
	const auto usable = [&](const GDScriptDataType &p_element, bool p_variant) {
		if (p_element.kind == GDScriptDataType::SCRIPT || p_element.kind == GDScriptDataType::GDSCRIPT) {
			r_scripted = true;
			return !script_class(p_element).is_empty();
		}
		return p_element.kind == GDScriptDataType::BUILTIN || p_element.kind == GDScriptDataType::NATIVE || (p_variant && p_element.kind == GDScriptDataType::VARIANT);
	};
	String make;
	if (p_type.builtin_type == Variant::ARRAY) {
		const GDScriptDataType element = p_type.get_container_element_type(0);
		if (!usable(element, false)) {
			return String();
		}
		make = vformat("gdnc::typed_example(%s)", element_type(element));
	} else {
		const GDScriptDataType key = p_type.get_container_element_type_or_variant(0);
		const GDScriptDataType value = p_type.get_container_element_type_or_variant(1);
		if (!usable(key, true) || !usable(value, true)) {
			return String();
		}
		make = vformat("gdnc::typed_example(%s, %s)", element_type(key), element_type(value));
	}
	return first_use("typed_example", "typed_example:" + make, String(), vformat("return gdnc::intern_value(%s);", make));
}

// The check that `p_value` is exactly the typed container `p_type`
// (Array[T] or Dictionary[K, V]), as a C++ boolean expression.
// `p_exact` is the rule of assignments and returns (ASSIGN_TYPED_*,
// RETURN_TYPED_*): key and value types equal. Otherwise GDScriptDataType::
// is_type(), which compares only a dictionary's typed parts.
String ScriptEmitter::typed_container_test(const String &p_value, const GDScriptDataType &p_type, bool p_exact) {
	bool scripted = false;
	const String example = typed_example(p_type, scripted);
	const char *test = p_type.builtin_type == Variant::ARRAY ? "is_typed_array" : p_exact ? "is_exactly_typed_dictionary" : "is_typed_dictionary";
	if (!example.is_empty() && !scripted) {
		return vformat("gdnc::%s(gdnc::as_variant(%s), %s())", test, p_value, example);
	}
	// By element types (no example), or by both (a script's).
	const String example_argument = example.is_empty() ? String() : example + ", ";
	if (p_type.builtin_type == Variant::ARRAY) {
		const String element = element_type(p_type.get_container_element_type(0));
		return element.is_empty() ? String() : vformat("gdnc::%s(gdnc::as_variant(%s), %s%s)", test, p_value, example_argument, element);
	}
	const String key = element_type(p_type.get_container_element_type_or_variant(0));
	const String value = element_type(p_type.get_container_element_type_or_variant(1));
	return key.is_empty() || value.is_empty() ? String() : vformat("gdnc::%s(gdnc::as_variant(%s), %s%s, %s)", test, p_value, example_argument, key, value);
}

// `[a, b]` and `{k: v}`, typed or not (write_construct_array() and friends).
// Whether `p_op` runs with no control flow of its own: what may run
// between a temporary's value and its one use in lazy_default_use().
bool ScriptEmitter::is_straight_line(const IROp &p_op) {
	return op_flags(p_op.op) & OP_VALUE;
}

// Whether the empty container about to be built in temporary `p_target`
// is only the default of a Dictionary.get() (`d.get(key, {})`), reached
// without leaving straight-line code (only the ops below run before it,
// none reading the temporary), and cleared after it: returns the get's op
// index, or -1. The get then builds the default only if the key is
// missing (gdnc::dictionary_get_or_empty()).
int ScriptEmitter::lazy_default_use(const IRAddress &p_target) const {
	if (p_target.mode != Address::TEMPORARY) {
		return -1;
	}
	const auto reads_target = [&](const IROp &p_op) {
		for (const IRField &field : p_op.fields) {
			if (field.kind == IRField::ADDRESS && field.address.mode == Address::TEMPORARY && field.address.slot == p_target.slot) {
				return true;
			}
			for (const IRAddress &listed : field.list) {
				if (listed.mode == Address::TEMPORARY && listed.slot == p_target.slot) {
					return true;
				}
			}
		}
		return false;
	};
	// After the get: cleared before anything else names it.
	const auto cleared_after = [&](int p_get) {
		for (int i = p_get + 1; i < function->ops.size(); i++) {
			const IROp &op = function->ops[i];
			if (op.op == StringName("clear_temporaries")) {
				if (reads_target(op)) {
					return true;
				}
			} else if (!is_straight_line(op) || reads_target(op)) {
				return false;
			}
		}
		return false;
	};
	for (int i = current_op + 1; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		if (op.op == StringName("call_builtin_type") && reads_target(op)) {
			const IRAddress &base = address(op, "base");
			const IRAddress &target = address(op, "target");
			const Vector<IRAddress> &args = list(op, "args");
			const bool only_default = args.size() == 2 && args[1].mode == Address::TEMPORARY && args[1].slot == p_target.slot && !(args[0].mode == Address::TEMPORARY && args[0].slot == p_target.slot) &&
					!(base.mode == Address::TEMPORARY && base.slot == p_target.slot) && !(target.mode == Address::TEMPORARY && target.slot == p_target.slot);
			const bool dictionary_get = text(op, "method") == "get" && base.type.kind == GDScriptDataType::BUILTIN && base.type.builtin_type == Variant::DICTIONARY && target.mode != Address::NIL;
			return only_default && dictionary_get && cleared_after(i) ? i : -1;
		}
		if (!is_straight_line(op) || reads_target(op)) {
			return -1;
		}
	}
	return -1;
}

bool ScriptEmitter::emit_construct_container(const IROp &p_op, const String &p_op_name) {
	const Vector<IRAddress> &args = list(p_op, "args");
	const bool dictionary = p_op_name.contains("dictionary");
	if (formats_array(current_op)) {
		formatted_array = current_op;
		return true; // Made by gdnc::format_text(), only if a value needs it.
	}
	if (args.is_empty() && (p_op_name == "construct_array" || p_op_name == "construct_dictionary") && is_variant_variable(address(p_op, "target"))) {
		const IRAddress &target = address(p_op, "target");
		const int get_op = lazy_default_use(target);
		if (get_op >= 0) {
			lazy_defaults[target.slot] = LazyDefault{ dictionary ? Variant::DICTIONARY : Variant::ARRAY, get_op };
			return true;
		}
		// `[]` or `{}`: made by the engine inside the target, not built in
		// godot-cpp and copied there.
		line(vformat("gdnc::construct_empty(%s, Variant::%s);", write(target), dictionary ? "DICTIONARY" : "ARRAY"));
		return true;
	}
	if (p_op_name == "construct_dictionary" && is_variant_variable(address(p_op, "target"))) {
		// `{k: v}`: made in the target and filled with Dictionary::set()
		// (one engine call an entry), unless an entry reads the target.
		const String target = write(address(p_op, "target"));
		bool aliased = false;
		for (const IRAddress &arg : args) {
			aliased = aliased || read(arg) == target;
		}
		if (!aliased) {
			line("{");
			depth++;
			line(vformat("gdnc::construct_empty(%s, Variant::DICTIONARY);", target));
			line(vformat("Dictionary *dictionary = gdnc::internal_value<Dictionary>(%s);", target));
			for (int i = 0; i + 1 < args.size(); i += 2) {
				const String key = variant_argument(args[i], i);
				const String value = variant_argument(args[i + 1], i + 1);
				line(vformat("dictionary->set(*%s, *%s);", key, value));
			}
			depth--;
			line("}");
			return true;
		}
	}
	if (p_op_name == "construct_array" && is_variant_variable(address(p_op, "target"))) {
		// `[a, b]`: made in the target, sized once, and filled through
		// set_indexed() (in the engine's memory where it can be), unless
		// an element reads the target itself (`x = [x]`).
		const String target = write(address(p_op, "target"));
		bool aliased = false;
		for (const IRAddress &arg : args) {
			aliased = aliased || read(arg) == target;
		}
		if (!aliased) {
			line("{");
			depth++;
			line(vformat("gdnc::construct_empty(%s, Variant::ARRAY);", target));
			line(vformat("gdnc::internal_value<Array>(%s)->resize(%d);", target, args.size()));
			for (int i = 0; i < args.size(); i++) {
				line(vformat("gdnc::set_indexed(%s, %d, *%s);", target, i, variant_argument(args[i], i)));
			}
			depth--;
			line("}");
			return true;
		}
	}
	const bool typed_array = p_op_name == "construct_typed_array";
	// native_array_use() checked the literal and the assignment that
	// immediately follows. Fill the private storage directly. Overwrite
	// the old temporary here too: releasing it can run script code.
	if (typed_array && !args.is_empty() && current_op + 1 < function->ops.size()) {
		const IROp &next = function->ops[current_op + 1];
		const IRAddress &local = address(next, "target");
		if (next.op == StringName("assign") && local.mode == Address::LOCAL_VARIABLE && native_arrays.has(local.slot)) {
			const String array = read(local);
			line(vformat("%s.clear();", array));
			for (const IRAddress &arg : args) {
				line(vformat("%s.append(%s);", array, read_native(arg)));
			}
			line(vformat("gdnc::clear(%s);", write(address(p_op, "target"))));
			return true;
		}
	}
	if ((typed_array || p_op_name == "construct_typed_dictionary") && is_variant_variable(address(p_op, "target"))) {
		// One typed container, built as the opcode builds it and then
		// stored (gdnc::construct_typed_array() and _dictionary()).
		const String first = element_type(type_of(p_op, typed_array ? "element" : "key"));
		const String second = typed_array ? String() : element_type(type_of(p_op, "value"));
		if (first.is_empty() || (!typed_array && second.is_empty())) {
			return false;
		}
		line("{");
		depth++;
		Vector<String> elements;
		for (int i = 0; i < args.size(); i++) {
			elements.push_back(variant_argument(args[i], i));
		}
		if (!elements.is_empty()) {
			line(vformat("const Variant *const elements[] = { %s };", String(", ").join(elements)));
		}
		line(vformat("gdnc::%s(%s, %s, %s);", typed_array ? "construct_typed_array" : "construct_typed_dictionary", write(address(p_op, "target")), typed_array ? first : first + ", " + second,
				elements.is_empty() ? String("nullptr, 0") : vformat("elements, %d", typed_array ? args.size() : args.size() / 2)));
		depth--;
		line("}");
		return true;
	}
	line("{");
	depth++;
	line(vformat("%s elements;", dictionary ? "Dictionary" : "Array"));
	for (int i = 0; i < args.size(); i++) {
		if (dictionary && i % 2 == 0) {
			line(vformat("elements[gdnc::as_variant(%s)] = gdnc::as_variant(%s);", read(args[i]), read(args[i + 1])));
		} else if (!dictionary) {
			line(vformat("elements.push_back(gdnc::as_variant(%s));", read(args[i])));
		}
	}
	String value = "elements";
	if (p_op_name == "construct_typed_array") {
		const String element = element_type(type_of(p_op, "element"));
		if (element.is_empty()) {
			return false;
		}
		value = vformat("gdnc::typed_array(elements, %s)", element);
	} else if (p_op_name == "construct_typed_dictionary") {
		const String key = element_type(type_of(p_op, "key"));
		const String value_type = element_type(type_of(p_op, "value"));
		if (key.is_empty() || value_type.is_empty()) {
			return false;
		}
		value = vformat("gdnc::typed_dictionary(elements, %s, %s)", key, value_type);
	}
	line(store(address(p_op, "target"), value));
	depth--;
	line("}");
	return true;
}

// The class of packed array type `p_type` whose elements are plain
// values (numbers, vectors, colours: gdnc::packed_get()), with
// `r_numbers` set for ints and floats; null for any other type.
const char *packed_class(Variant::Type p_type, bool *r_numbers) {
	bool numbers = true;
	const char *packed = nullptr;
	switch (p_type) {
		case Variant::PACKED_BYTE_ARRAY:
			packed = "PackedByteArray";
			break;
		case Variant::PACKED_INT32_ARRAY:
			packed = "PackedInt32Array";
			break;
		case Variant::PACKED_INT64_ARRAY:
			packed = "PackedInt64Array";
			break;
		case Variant::PACKED_FLOAT32_ARRAY:
			packed = "PackedFloat32Array";
			break;
		case Variant::PACKED_FLOAT64_ARRAY:
			packed = "PackedFloat64Array";
			break;
		case Variant::PACKED_VECTOR2_ARRAY:
			packed = "PackedVector2Array";
			numbers = false;
			break;
		case Variant::PACKED_VECTOR3_ARRAY:
			packed = "PackedVector3Array";
			numbers = false;
			break;
		case Variant::PACKED_COLOR_ARRAY:
			packed = "PackedColorArray";
			numbers = false;
			break;
		case Variant::PACKED_VECTOR4_ARRAY:
			packed = "PackedVector4Array";
			numbers = false;
			break;
		default:
			numbers = false;
			break;
	}
	if (r_numbers != nullptr) {
		*r_numbers = numbers;
	}
	return packed;
}

// emit_indexed() on a typed value held natively (`v[i]`, `basis[i] = c`):
// the engine's indexed getter and setter for it (variant_setget.cpp's
// INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC/_ACCESSOR/_FUNC), a bounds test
// and the element in place, without a Variant. Setting needs the variable
// itself and a value of exactly the element type (SET_INDEXED_VALIDATED).
bool ScriptEmitter::emit_value_index(const IRAddress &p_base, const IRAddress &p_index, const IRAddress &p_value, bool p_set) {
	const Kind base_kind = kind_of(p_base.type);
	if (!is_value(base_kind) || p_index.type.kind != GDScriptDataType::BUILTIN || p_index.type.builtin_type != Variant::INT) {
		return false;
	}
	const Variant::Type type = builtin_type_of(base_kind);
	int size = 0;
	const char *access = "%s[i]"; // INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC
	switch (type) {
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
			size = 2;
			break;
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
			size = 3;
			break;
		case Variant::VECTOR4:
		case Variant::VECTOR4I:
		case Variant::COLOR:
			size = 4;
			break;
		case Variant::TRANSFORM2D: // INDEXED_SETGET_STRUCT_BUILTIN_ACCESSOR
			size = 3;
			access = "%s.columns[i]";
			break;
		case Variant::PROJECTION:
			size = 4;
			access = "%s.columns[i]";
			break;
		case Variant::BASIS: // INDEXED_SETGET_STRUCT_BUILTIN_FUNC
			size = 3;
			access = nullptr;
			break;
		default:
			return false;
	}
	const Variant::Type element_type = Variant::get_indexed_element_type(type);
	const Kind element_kind = kind_of_builtin(element_type);
	if (p_set && (!is_variable(p_base) || p_value.type.kind != GDScriptDataType::BUILTIN || p_value.type.builtin_type != element_type)) {
		return false;
	}
	line("{");
	depth++;
	const String base = p_set ? read(p_base) : native_lvalue(p_base, base_kind, "base");
	line(vformat("const int64_t i = %s;", read(p_index)));
	line(vformat("if (i < 0 || i >= %d) {", size));
	depth++;
	// Release: GET_INDEXED_VALIDATED leaves its target as it was;
	// SET_INDEXED_VALIDATED changes nothing.
	line(index_failure(vformat("gdnc::as_variant(%s)", base), "i", p_value, p_set));
	depth--;
	line("} else {");
	depth++;
	if (p_set) {
		const String element = native_lvalue(p_value, element_kind, "value");
		if (access == nullptr) {
			line(vformat("%s.set_column(i, %s);", base, element));
		} else {
			const String target = vformat(access, base);
			line(vformat("%s = static_cast<std::remove_reference_t<decltype(%s)>>(%s);", target, target, element));
		}
	} else {
		const String element = access == nullptr ? vformat("%s.get_column(i)", base) : vformat(access, base);
		line(vformat("const %s value = static_cast<%s>(%s);", cpp_type(element_kind), cpp_type(element_kind), element));
		line(store(p_value, through_variant("value", element_kind, kind_of(p_value.type))));
	}
	depth--;
	line("}");
	depth--;
	line("}");
	// A plain value's element: no other code runs, unless a Variant
	// store frees an object.
	op_keeps_self_cache = p_set || is_native(kind_of(p_value.type));
	return true;
}

// What a release build does with the target of a failed read that leaves it
// as it was (GET_INDEXED_VALIDATED, GET_KEYED_VALIDATED): the empty value of
// its type if nothing was put there yet, as the interpreter starts most typed
// temporaries with, where ours start nil.
String ScriptEmitter::failed_read_release(const IRAddress &p_target) {
	const String empty = is_variant_variable(p_target) ? failed_result(p_target, write(p_target)) : String();
	return empty.is_empty() ? empty : vformat("if (gdnc::type_of(%s) == Variant::NIL) { %s }", write(p_target), empty);
}

// The failure of `[index]` read into or written from `p_value`, with an
// int index: GET/SET_INDEXED_VALIDATED's (the read's target as it was, in
// release); or, where the index is an untyped local the compiler typed
// (keyed_index_ops), GET_KEYED's and SET_KEYED's, as the interpreter keys
// by the Variant then (the read's target nil, in release).
String ScriptEmitter::index_failure(const String &p_base, const String &p_index, const IRAddress &p_value, bool p_set) {
	if (!keyed_index_ops.has(current_op)) {
		return fail_runtime_or(vformat("gdnc::indexed_error(%s, %s, %s)", p_base, p_index, p_set ? "true" : "false"), p_set ? String() : failed_read_release(p_value));
	}
	if (p_set) {
		return fail_runtime_or(vformat("gdnc::keyed_set_error(%s, gdnc::as_variant(%s), gdnc::as_variant(%s))", p_base, p_index, read(p_value)), "");
	}
	return fail_runtime_or(vformat("gdnc::keyed_error(%s, gdnc::as_variant(%s), nullptr)", p_base, p_index), store(p_value, read_local_variant_expr("Variant()", kind_of(p_value.type))));
}

// Keep a successful scalar read across pure arithmetic and nested ifs.
// Stop at every possible mutation or callback, and before leaving the
// first read's scope. Failed reads retain each destination's own value.
bool ScriptEmitter::cache_array_read(const IRAddress &p_base, const IRAddress &p_index, const IRAddress &p_value) {
	if (coroutine || project.split_loops || keyed_index_ops.has(current_op) || p_value.mode != Address::TEMPORARY ||
			!is_scalar(kind_of(p_value.type)) || (p_base.mode != Address::LOCAL_VARIABLE && p_base.mode != Address::MEMBER && p_base.mode != Address::FUNCTION_PARAMETER) ||
			(p_index.mode != Address::LOCAL_VARIABLE && p_index.mode != Address::FUNCTION_PARAMETER)) {
		return false;
	}
	const auto same = [](const IRAddress &a, const IRAddress &b) {
		return a.mode == b.mode && a.slot == b.slot && a.type == b.type && !a.fold.is_valid() && !b.fold.is_valid();
	};
	const Vector<IROp> &ops = function->ops;
	bool found = false;
	int branches = 0;
	int blocks = 0;
	for (int i = current_op + 1; i < ops.size() && i - current_op <= 24; i++) {
		const IROp &op = ops[i];
		const StringName name = op.op;
		if (name == StringName("start_block")) {
			blocks++;
		} else if (name == StringName("end_block") && --blocks < 0) {
			break;
		}
		if (name == StringName("get")) {
			const IRAddress &value = address(op, "target");
			if (!same(p_base, address(op, "source")) || !same(p_index, address(op, "index")) || keyed_index_ops.has(i) ||
					value.mode != Address::TEMPORARY || value.type != p_value.type) {
				break;
			}
			prior_reads[i] = current_op;
			found = true;
			continue;
		}
		if (name == StringName("if")) {
			branches++;
		} else if (name == StringName("endif")) {
			if (--branches < 0) {
				break;
			}
		} else if (name == StringName("else")) {
			if (branches == 0) {
				break;
			}
		} else if (name != StringName("binary_operator") && name != StringName("assign") && name != StringName("construct") &&
				name != StringName("clear_temporaries") && name != StringName("start_block") && name != StringName("end_block") &&
				name != StringName("start_for") && !(name == StringName("call_utility") && text(op, "function") == "floori")) {
			break;
		}
		bool barrier = false;
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &a) {
				if (!is_scalar(kind_of(a.type)) || a.fold.is_valid() || (a.mode != Address::TEMPORARY && a.mode != Address::LOCAL_VARIABLE &&
						a.mode != Address::FUNCTION_PARAMETER && a.mode != Address::CONSTANT)) {
					barrier = true;
				}
				if (strcmp(field.key, "target") == 0 && a.mode == p_index.mode && a.slot == p_index.slot) {
					barrier = true;
				}
			});
		}
		if (barrier) {
			break;
		}
	}
	return found;
}

// `source[index]` and `target[index] = source` (write_get()/write_set()).
// write_get()/write_set() with an int index on a typed base held as a
// Variant (Array, packed arrays...), where the interpreter takes
// GET_INDEXED_VALIDATED / SET_INDEXED_VALIDATED: the engine's indexed
// access, without the generic keyed lookup.
bool ScriptEmitter::emit_indexed(const IROp &p_op, bool p_set) {
	const IRAddress &base = address(p_op, p_set ? "target" : "source");
	const IRAddress &index = address(p_op, "index");
	const IRAddress &value = address(p_op, p_set ? "source" : "target");
	if (emit_value_index(base, index, value, p_set)) {
		return true;
	}
	if (base.type.kind != GDScriptDataType::BUILTIN || kind_of(base.type) != Kind::VARIANT || index.type.kind != GDScriptDataType::BUILTIN || index.type.builtin_type != Variant::INT) {
		return false;
	}
	const Variant::Type type = base.type.builtin_type;
	// write_set() takes SET_INDEXED_VALIDATED only for a value of exactly
	// the element type (never for an Array, whose element type is nil);
	// otherwise the generic SET_KEYED, whose failures read differently
	// ("Invalid assignment of index ..."): gdnc::keyed_error().
	const Variant::Type element_type = Variant::get_indexed_element_type(type);
	const bool validated_set = element_type != Variant::NIL && value.type.kind == GDScriptDataType::BUILTIN && value.type.builtin_type == element_type;
	const auto set_error = [&](const String &p_base) {
		return validated_set ? index_failure(p_base, read(index), value, true) : fail_runtime_or(vformat("gdnc::keyed_set_error(%s, gdnc::as_variant(%s), gdnc::as_variant(%s))", p_base, read(index), read(value)), "");
	};
	if (p_set) {
		// An Array takes any value: its indexed setter checks read-only
		// and typed arrays itself, as the keyed path would.
		const Variant::Type element = Variant::get_indexed_element_type(type);
		const bool any_value = type == Variant::ARRAY;
		if (!Variant::get_member_validated_indexed_setter(type) || (!any_value && (element == Variant::NIL || value.type.kind != GDScriptDataType::BUILTIN || value.type.builtin_type != element))) {
			return false;
		}
	} else if (!Variant::get_member_validated_indexed_getter(type)) {
		return false;
	}
	// Packed arrays of ints and floats with a plain value, and of
	// vectors and colours with a value of exactly the element's type:
	// through the array, without a Variant per element
	// (gdnc::packed_get()). An Array's element read into an int, a float, a
	// bool or a value type: converted in place, without a Variant copy
	// (gdnc::array_get()).
	bool numbers = false;
	const char *packed = packed_class(type, &numbers);
	const Kind value_kind = kind_of(value.type);
	const bool plain = numbers ? (value_kind == Kind::INT || value_kind == Kind::FLOAT) : value_kind == kind_of_builtin(Variant::get_indexed_element_type(type));
	const bool array_native = !p_set && type == Variant::ARRAY && is_native(value_kind);
	if ((packed != nullptr && plain) || array_native) {
		const int *prior = !p_set ? prior_reads.getptr(current_op) : nullptr;
		const bool keep = !p_set && !prior && cache_array_read(base, index, value);
		if (prior) {
			line("#ifndef DEBUG_ENABLED");
			line(vformat("if (loaded%d) {", *prior));
			line(vformat("\tGDNC_PROVED(([&] { %s element; return %s(gdnc::as_variant(%s), %s, element) && std::memcmp(&element, &cached%d, sizeof(element)) == 0; })(), \"an element read again\");",
					cpp_type(value_kind), array_native ? String("gdnc::array_get") : vformat("gdnc::packed_get<%s>", packed), read(base), read(index), *prior));
			line("\t" + store(value, vformat("cached%d", *prior)));
			line("} else");
			line("#endif");
		} else if (keep) {
			// Uninitialised declarations allow a continue to jump past.
			line(vformat("%s cached%d;", cpp_type(value_kind), current_op));
			line(vformat("bool loaded%d;", current_op));
			line(vformat("loaded%d = false;", current_op));
		}
		line("{");
		depth++;
		String base_variant;
		const bool cached = !loops.is_empty() && loops[loops.size() - 1].packed_access == current_op;
		const String view = cached ? vformat("packed%d.", loops[loops.size() - 1].id) : String();
		if (p_set) {
			base_variant = variable_receiver(base);
			if (base_variant.is_empty()) {
				line(vformat("Variant receiver = %s;", read(base)));
				base_variant = "receiver";
			}
			const String setter = cached ? view + "set" : vformat("gdnc::packed_set<%s>", packed);
			line(vformat("if (!%s(%s, %s, %s)) {", setter, base_variant, read(index), read(value)));
		} else {
			base_variant = vformat("gdnc::as_variant(%s)", read(base));
			line(vformat("%s element;", cpp_type(value_kind)));
			const String getter = cached ? view + "get" : array_native ? String("gdnc::array_get") : vformat("gdnc::packed_get<%s>", packed);
			line(vformat("if (!%s(%s, %s, element)) {", getter, base_variant, read(index)));
		}
		depth++;
		// Release: SET_INDEXED_VALIDATED goes on; GET_INDEXED_VALIDATED
		// too, leaving its target as it was.
		line(p_set ? set_error(base_variant) : index_failure(base_variant, read(index), value, false));
		depth--;
		if (p_set) {
			line("}");
			write_back(base);
		} else {
			line("} else {");
			depth++;
			line(store(value, "element"));
			if (keep) {
				line(vformat("cached%d = element;", current_op));
				line(vformat("loaded%d = true;", current_op));
			}
			depth--;
			line("}");
		}
		depth--;
		line("}");
		return true;
	}
	// A PackedStringArray's String copied straight into the target, as
	// GET_INDEXED_VALIDATED's getter writes it (gdnc::packed_string_get());
	// out of bounds, the target as it was.
	if (!p_set && type == Variant::PACKED_STRING_ARRAY && kind_of(value.type) == Kind::VARIANT) {
		const String base_variant = vformat("gdnc::as_variant(%s)", read(base));
		line(vformat("if (!gdnc::packed_string_get(%s, %s, %s)) {", base_variant, read(index), write(value)));
		depth++;
		line(index_failure(base_variant, read(index), value, false));
		depth--;
		line("}");
		return true;
	}
	// An Array's element lent to the next op (lends_member()) where it is
	// in place, the temporary emptied first where that runs no code, else
	// (it holds the last reference to an earlier value of the line) the
	// element copied into it, as GDScript reads it.
	if (!p_set && type == Variant::ARRAY && lends_member(value)) {
		const String lent = vformat("lent%d", current_op);
		const String base_variant = vformat("gdnc::as_variant(%s)", read(base));
		// Declared, then set: a loop's `continue` may jump past it.
		line(vformat("const Variant *%s;", lent));
		if (nil_temporaries.has(value.slot)) {
			line(vformat("%s = gdnc::array_element(%s, %s);", lent, base_variant, read(index)));
		} else {
			line(vformat("%s = nullptr;", lent));
			line(vformat("if (gdnc::release_quietly(%s)) {", write(value)));
			line(vformat("\t%s = gdnc::array_element(%s, %s);", lent, base_variant, read(index)));
			line("}");
		}
		line(vformat("if (%s == nullptr) {", lent));
		depth++;
		line(vformat("%s = &gdnc::as_variant(%s);", lent, write(value)));
		line(vformat("if (!gdnc::get_indexed(%s, %s, %s)) {", base_variant, read(index), write(value)));
		depth++;
		line(index_failure(base_variant, read(index), value, false));
		depth--;
		line("}");
		depth--;
		line("}");
		lent_temporaries[value.slot] = lent;
		lent_op = current_op;
		return true;
	}
	const bool direct = !p_set && is_variant_variable(value); // Read straight into the variable.
	line("{");
	depth++;
	String base_variant = p_set ? variable_receiver(base) : String();
	if (p_set && base_variant.is_empty()) {
		line(vformat("Variant receiver = %s;", read(base)));
		base_variant = "receiver";
	} else if (!p_set) {
		base_variant = vformat("gdnc::as_variant(%s)", read(base));
	}
	if (p_set) {
		line(value_variant("value", value));
		line(vformat("if (!gdnc::set_indexed(%s, %s, value)) {", base_variant, read(index)));
	} else {
		if (!direct) {
			line("gdnc::LocalVariant value;");
		}
		// Into a counted variable, the element's copy skips the inline test.
		line(vformat("if (!gdnc::get_indexed(%s, %s, %s%s)) {", base_variant, read(index), direct ? write(value) : String("value"), direct && is_counted_variable(value) ? ", true" : ""));
	}
	depth++;
	// Release: as above.
	line(p_set ? set_error(base_variant) : index_failure(base_variant, read(index), value, false));
	depth--;
	if (p_set) {
		line("}");
		write_back(base);
	} else if (!direct) {
		line("} else {");
		depth++;
		line(store(value, read_local_variant("value", kind_of(value.type))));
		depth--;
		line("}");
	} else {
		line("}");
	}
	depth--;
	line("}");
	return true;
}

// Only a local dictionary, a stable local key and a literal increment.
// Keep the original three operations together as the complete fallback.
bool ScriptEmitter::open_dictionary_add() {
	const Vector<IROp> &ops = function->ops;
	if (coroutine || project.split_loops || current_op + 2 >= ops.size()) {
		return false;
	}
	const IROp &get = ops[current_op];
	const IROp &add = ops[current_op + 1];
	const IROp &set = ops[current_op + 2];
	if (set.op != StringName("set") || add.op != StringName("binary_operator") || text(add, "operator") != "+" ||
			get.line != add.line || get.line != set.line) {
		return false;
	}
	const bool method = get.op == StringName("call_builtin_type");
	const IRAddress &base = address(set, "target");
	const IRAddress &key = address(set, "index");
	const IRAddress &delta = address(add, "right");
	const IRAddress &old = address(get, "target");
	const IRAddress &sum = address(add, "target");
	if (base.mode != Address::LOCAL_VARIABLE || base.type.kind != GDScriptDataType::BUILTIN || base.type.builtin_type != Variant::DICTIONARY ||
			key.mode != Address::LOCAL_VARIABLE || key.slot == base.slot || (kind_of(key.type) != Kind::INT && kind_of(key.type) != Kind::VARIANT) || delta.mode != Address::CONSTANT ||
			(kind_of(delta.type) != Kind::INT && kind_of(delta.type) != Kind::FLOAT) || delta.fold.is_valid()) {
		return false;
	}
	if (method && (text(get, "method") != "get" || address(get, "base").type.builtin_type != Variant::DICTIONARY ||
						  list(get, "args").size() != 2 || list(get, "args")[1].mode != Address::CONSTANT || !is_scalar(kind_of(list(get, "args")[1].type)))) {
		return false;
	}
	const auto same = [](const IRAddress &a, const IRAddress &b) {
		return a.mode == b.mode && a.slot == b.slot && kind_of(a.type) == kind_of(b.type);
	};
	if (!same(base, address(get, method ? "base" : "source")) || !same(key, method ? list(get, "args")[0] : address(get, "index")) ||
			old.mode != Address::TEMPORARY || sum.mode != Address::TEMPORARY || old.slot == sum.slot ||
			kind_of(old.type) != Kind::VARIANT || kind_of(sum.type) != Kind::VARIANT ||
			!same(old, address(add, "left")) || !same(sum, address(set, "source"))) {
		return false;
	}
	line("{");
	depth++;
	line("#ifndef DEBUG_ENABLED");
	const String key_value = kind_of(key.type) == Kind::INT ? vformat("gdnc::LocalVariant(int64_t(%s)).get()", read(key)) : read(key);
	line(vformat("if (!gdnc::dictionary_add(%s, %s, %s(%s), %s, %s))",
			read(base), key_value, cpp_type(kind_of(delta.type)), read(delta), write(old), write(sum)));
	line("#endif");
	line("{");
	depth++;
	return true;
}

bool ScriptEmitter::emit_keyed(const IROp &p_op, bool p_set) {
	if (emit_indexed(p_op, p_set)) {
		return true;
	}
	const bool direct = !p_set && is_variant_variable(address(p_op, "target")); // Read straight into the variable.
	const Kind target_kind = p_set ? Kind::VARIANT : kind_of(address(p_op, "target").type);
	const bool native = is_native(target_kind);
	line("{");
	depth++;
	String base_variant;
	const bool try_packed = p_set && !loops.is_empty() && loops[loops.size() - 1].packed_access == current_op && !address(p_op, "target").type.has_type();
	if (try_packed) {
		line(vformat("if (!packed%d.try_set(%s, %s)) {", loops[loops.size() - 1].id, read(address(p_op, "index")), read(address(p_op, "source"))));
		depth++;
	}
	line(value_variant("key", address(p_op, "index")));
	const String index_variant = "key";
	if (p_set) {
		const IRAddress &base = address(p_op, "target");
		base_variant = variable_receiver(base);
		if (base_variant.is_empty()) {
			line(vformat("Variant receiver = %s;", read(base)));
			base_variant = "receiver";
		}
		line(value_variant("value", address(p_op, "source")));
		line(vformat("if (!gdnc::set_keyed(%s, %s, value)) {", base_variant, index_variant));
	} else {
		base_variant = vformat("gdnc::as_variant(%s)", read(address(p_op, "source")));
		if (native) {
			// Into an int, a float, a bool or a value type: converted where
			// it is (gdnc::get_keyed_native()), no Variant copy.
			line(vformat("%s value;", cpp_type(target_kind)));
			line(vformat("if (!gdnc::get_keyed_native(%s, %s, value)) {", base_variant, index_variant));
		} else {
			if (!direct) {
				line("gdnc::LocalVariant value;");
			}
			line(vformat("if (!gdnc::get_keyed(%s, %s, %s)) {", base_variant, index_variant, direct ? write(address(p_op, "target")) : String("value")));
		}
	}
	depth++;
	// Release: SET_KEYED goes on; GET_KEYED too, with the engine's
	// failure value (nil), which get_keyed() does not write. On a typed
	// Dictionary, GET_KEYED_VALIDATED leaves its target as it was.
	const GDScriptDataType &read_type = address(p_op, p_set ? "target" : "source").type;
	const bool validated = !p_set && read_type.kind == GDScriptDataType::BUILTIN && Variant::get_member_validated_keyed_getter(read_type.builtin_type) != nullptr;
	String release;
	if (validated) {
		release = failed_read_release(address(p_op, "target"));
	} else if (!p_set && !native) {
		const String result = direct ? write(address(p_op, "target")) : String("value");
		release = failed_result(address(p_op, "target"), result);
		if (release.is_empty() && direct) {
			release = vformat("gdnc::clear(%s);", result);
		}
	}
	line(fail_runtime_or(vformat("gdnc::keyed_error(%s, %s, %s)", base_variant, index_variant, p_set ? "&gdnc::as_variant(value)" : "nullptr"), release));
	depth--;
	line(validated && !direct ? "} else" : "}");
	if (p_set) {
		write_back(address(p_op, "target"));
	} else if (!direct) {
		line("{");
		depth++;
		line(store(address(p_op, "target"), native ? String("value") : read_local_variant("value", kind_of(address(p_op, "target").type))));
		depth--;
		line("}");
	}
	depth--;
	line("}");
	if (try_packed) {
		depth--;
		line("}");
	}
	return true;
}

// A typed local Array of bools, ints, floats or Vector2i values that nothing outside its
// function can reach is held as a gdnc::NativeArray: its elements as plain
// values instead of a Variant each, read and written without an Array's
// checks. Kept only if every op that names the variable is one of those
// native_array_use() allows (an allow-list: anything else, from passing it
// anywhere to iterating it, keeps the Array), in a function without
// lambdas or awaits (emit_function() takes coroutines elsewhere).
void ScriptEmitter::find_native_arrays() {
	native_arrays.clear();
	for (const IROp &op : function->ops) {
		if (op.op == StringName("lambda")) {
			return;
		}
	}
	HashMap<uint32_t, Kind> candidates;
	HashMap<uint32_t, GDScriptDataType> types;
	HashSet<uint32_t> refused;
	for (const IRVariable &local : function->locals) {
		const GDScriptDataType &type = local.type;
		bool native = false;
		if (type.kind == GDScriptDataType::BUILTIN && type.builtin_type == Variant::ARRAY && type.has_container_element_type(0)) {
			const GDScriptDataType element = type.get_container_element_type(0);
			native = element.kind == GDScriptDataType::BUILTIN && (element.builtin_type == Variant::BOOL || element.builtin_type == Variant::INT || element.builtin_type == Variant::FLOAT || element.builtin_type == Variant::VECTOR2I);
		}
		// A slot two variables share must hold the same type for both. A
		// rest parameter holds the call's arguments.
		if (!native || int(local.slot) == function->rest_slot || refused.has(local.slot) || (types.has(local.slot) && types[local.slot] != type)) {
			refused.insert(local.slot);
			candidates.erase(local.slot);
			continue;
		}
		types[local.slot] = type;
		candidates[local.slot] = kind_of_builtin(type.get_container_element_type(0).builtin_type);
	}
	for (int i = 0; i < function->ops.size() && !candidates.is_empty(); i++) {
		for (const IRField &field : function->ops[i].fields) {
			field.for_each_address([&](const IRAddress &p_address) {
				if (p_address.mode == Address::LOCAL_VARIABLE && candidates.has(p_address.slot) &&
						(field.kind != IRField::ADDRESS || p_address.type != types[p_address.slot] || !native_array_use(i, field.key, p_address.type))) {
					candidates.erase(p_address.slot);
				}
			});
		}
	}
	native_arrays = candidates;
}

// Whether op `p_op` names a native array candidate typed `p_type` (as its
// field `p_key`) only in a way NativeArray does as the Array would.
bool ScriptEmitter::native_array_use(int p_op, const char *p_key, const GDScriptDataType &p_type) const {
	const IROp &op = function->ops[p_op];
	const String key = p_key;
	const GDScriptDataType element = p_type.get_container_element_type(0);
	const auto is_builtin = [](const IRAddress &p_address, Variant::Type p_builtin) {
		return p_address.type.kind == GDScriptDataType::BUILTIN && p_address.type.builtin_type == p_builtin;
	};
	// A result stored as the value it is, or into a Variant.
	const auto plain_target = [&](const IRAddress &p_target, Variant::Type p_builtin) {
		const Kind kind = kind_of(p_target.type);
		return p_target.mode == Address::NIL || kind == Kind::VARIANT || kind == kind_of_builtin(p_builtin);
	};
	// The variable emptied, or assigned a literal of exactly its type.
	if (op.op == StringName("clear_address")) {
		return key == "address";
	}
	if (op.op == StringName("assign")) {
		if (key != "target" || p_op == 0) {
			return false;
		}
		const IRAddress &source = address(op, "source");
		const IROp &previous = function->ops[p_op - 1];
		const IRField *elements = find_field(previous, "args");
		const IRAddress &made = address(previous, "target");
		if (source.mode != Address::TEMPORARY || previous.op != StringName("construct_typed_array") || made.mode != Address::TEMPORARY ||
				made.slot != source.slot || made.type != p_type || !elements) {
			return false;
		}
		for (const IRAddress &arg : elements->list) {
			if (!is_builtin(arg, element.builtin_type) || (arg.mode != Address::CONSTANT && arg.mode != Address::TEMPORARY &&
					arg.mode != Address::LOCAL_VARIABLE && arg.mode != Address::FUNCTION_PARAMETER)) {
				return false;
			}
		}
		return true;
	}
	if (op.op == StringName("get")) {
		return key == "source" && is_builtin(address(op, "index"), Variant::INT) && plain_target(address(op, "target"), element.builtin_type);
	}
	if (op.op == StringName("set")) {
		return key == "target" && is_builtin(address(op, "index"), Variant::INT) && is_builtin(address(op, "source"), element.builtin_type);
	}
	if (op.op == StringName("call_builtin_type") && key == "base") {
		const String method = text(op, "method");
		const IRField *args = find_field(op, "args");
		const IRAddress &target = address(op, "target");
		if (args == nullptr) {
			return false;
		}
		if (method == "size") {
			return args->list.is_empty() && plain_target(target, Variant::INT);
		}
		if (method == "resize") {
			return args->list.size() == 1 && is_builtin(args->list[0], Variant::INT) && plain_target(target, Variant::INT);
		}
		if (method == "clear") {
			return args->list.is_empty() && target.mode == Address::NIL;
		}
		if (method == "fill" || method == "append") {
			return args->list.size() == 1 && is_builtin(args->list[0], element.builtin_type) && target.mode == Address::NIL;
		}
	}
	return false;
}

// The native array op `p_op` works on, or nullptr.
const IRAddress *ScriptEmitter::native_array_of(const IROp &p_op) const {
	if (native_arrays.is_empty()) {
		return nullptr;
	}
	for (const IRField &field : p_op.fields) {
		if (field.kind == IRField::ADDRESS && field.address.mode == Address::LOCAL_VARIABLE && native_arrays.has(field.address.slot)) {
			return &field.address;
		}
	}
	return nullptr;
}

// An op on a native array (find_native_arrays() allowed it). Failures read
// as the Array's: the message is made from an Array copy (variant()).
bool ScriptEmitter::emit_native_array_op(const IROp &p_op, const IRAddress &p_array) {
	const String array = read(p_array);
	const Kind element = native_arrays[p_array.slot];
	// Runs no code but its own: no object is freed, no script runs.
	op_keeps_self_cache = true;
	if (p_op.op == StringName("assign") && !list(function->ops[current_op - 1], "args").is_empty()) {
		return true; // Already filled by emit_construct_container().
	}
	if (p_op.op == StringName("clear_address") || p_op.op == StringName("assign")) {
		line(vformat("%s.clear();", array));
		return true;
	}
	const String fits = range_checks.has(current_op) ? ", " + range_checks[current_op] : String();
	if (p_op.op == StringName("get")) {
		const IRAddress &index = address(p_op, "index");
		line("{");
		depth++;
		line(vformat("%s element;", cpp_type(element)));
		line(vformat("if (!%s.get(%s, element%s)) {", array, read(index), fits));
		depth++;
		// Release: GET_INDEXED_VALIDATED goes on, its target as it was.
		line(index_failure(array + ".variant()", read(index), address(p_op, "target"), false));
		depth--;
		line("} else {");
		depth++;
		line(store(address(p_op, "target"), "element"));
		depth--;
		line("}");
		depth--;
		line("}");
		return true;
	}
	if (p_op.op == StringName("set")) {
		const IRAddress &index = address(p_op, "index");
		const IRAddress &value = address(p_op, "source");
		line(vformat("if (!%s.set(%s, %s%s)) {", array, read(index), read_native(value), fits));
		depth++;
		// As emit_indexed(): an Array's write is SET_KEYED's, and goes on in release.
		line(fail_runtime_or(vformat("gdnc::keyed_set_error(%s.variant(), gdnc::as_variant(%s), gdnc::as_variant(%s))", array, read(index), read_native(value)), ""));
		depth--;
		line("}");
		return true;
	}
	const String method = text(p_op, "method");
	const Vector<IRAddress> &args = find_field(p_op, "args")->list;
	if (method == "size") {
		line(store(address(p_op, "target"), vformat("%s.size()", array)));
	} else if (method == "resize") {
		line(store(address(p_op, "target"), vformat("%s.resize(%s)", array, read(args[0]))));
	} else if (method == "clear") {
		line(vformat("%s.clear();", array));
	} else {
		line(vformat("%s.%s(%s);", array, method, read_native(args[0])));
	}
	return true;
}

// A variable's C++ name ends in its kind ("l4_i", "t2_v"); a native array's in "a".
// Whether field `p_key` of op `p_op` only reads its value, and reads a
// typed value as it reads a Variant holding one (an allow-list). An
// operator on Variants runs the validated evaluator typed operands use
// once it has seen their types (OPCODE_OPERATOR), except / and %, whose
// division by zero both report.
static bool reads_value(const IROp &p_op, const String &p_key) {
	// An index into a typed base read by index (an Array, a packed array, a
	// vector...): the emitter's indexed access, with the untyped index's
	// errors (keyed_index_ops). Other bases key by a Variant still.
	if (p_key == "index" && (p_op.op == StringName("get") || p_op.op == StringName("set"))) {
		const bool get = p_op.op == StringName("get");
		const IRField *base = find_field(p_op, get ? "source" : "target");
		if (base == nullptr || base->address.type.kind != GDScriptDataType::BUILTIN) {
			// A computed index is boxed just once by emit_keyed(). A
			// local used for several dictionary lookups is cheaper boxed.
			const IRField *index = find_field(p_op, "index");
			return base && !base->address.type.has_type() && index && index->address.mode == Address::TEMPORARY;
		}
		const Variant::Type type = base->address.type.builtin_type;
		return get ? Variant::get_member_validated_indexed_getter(type) != nullptr : Variant::get_member_validated_indexed_setter(type) != nullptr;
	}
	static const HashMap<StringName, Vector<String>> reads = [] {
		HashMap<StringName, Vector<String>> map;
		const char *calls[] = { "call", "call_self", "call_utility", "call_gdscript_utility", "call_builtin_type", "call_builtin_type_static", "call_method_bind",
			"call_method_bind_validated", "call_native_static", "call_native_static_validated", "super_call", "construct", "construct_array",
			"construct_dictionary", "construct_typed_array", "construct_typed_dictionary" };
		for (const char *call : calls) {
			map[StringName(call)] = { "args" };
		}
		map[StringName("assign")] = { "source" };
		map[StringName("assign_with_conversion")] = { "source" };
		map[StringName("binary_operator")] = { "left", "right" };
		map[StringName("unary_operator")] = { "operand" };
		for (const char *test : { "if", "while", "ternary_condition" }) {
			map[StringName(test)] = { "condition" };
		}
		for (const char *operand : { "and_left_operand", "and_right_operand", "or_left_operand", "or_right_operand" }) {
			map[StringName(operand)] = { "operand" };
		}
		for (const char *value : { "ternary_true_expr", "ternary_false_expr", "return", "set_member", "set_static_variable" }) {
			map[StringName(value)] = { "value" };
		}
		map[StringName("assert")] = { "test" };
		map[StringName("set")] = { "source" };
		map[StringName("set_named")] = { "source" };
		// A loop over a count, or a range: the emitter takes an int's own
		// loop, counting as ITERATE over an int Variant does.
		map[StringName("for_list_assignment")] = { "list" };
		map[StringName("for_range_assignment")] = { "from", "to", "step" };
		return map;
	}();
	const Vector<String> *keys = reads.getptr(p_op.op);
	return keys != nullptr && keys->has(p_key);
}

// At the `for` of a range loop, before its C++ `while`: where the body
// indexes a native array by the loop's variable `p_variable`, or by it plus
// or minus an int the loop does not change, declares a bool saying the whole
// range is inside the array (gdnc::range_fits()), for emit_native_array_op().
// The array's size must not change in the loop either. Nothing but this
// function's ops can write any of these.
void ScriptEmitter::check_native_ranges(const IRAddress &p_variable, const String &p_v) {
	if (native_arrays.is_empty() || p_variable.mode != Address::LOCAL_VARIABLE || kind_of(p_variable.type) != Kind::INT) {
		return;
	}
	const Vector<IROp> &ops = function->ops;
	int end = current_op + 1;
	for (int nesting = 1; end < ops.size(); end++) {
		nesting += ops[end].op == StringName("start_for") ? 1 : (ops[end].op == StringName("endfor") ? -1 : 0);
		if (nesting == 0) {
			break;
		}
	}
	const auto same = [](const IRAddress &a, const IRAddress &b) { return a.mode == b.mode && a.slot == b.slot; };
	// Whether each op of the body naming `p_address` passes `p_allowed`.
	const auto only = [&](const IRAddress &p_address, auto p_allowed) {
		for (int i = current_op + 1; i < end; i++) {
			for (const IRField &field : ops[i].fields) {
				bool named = false;
				field.for_each_address([&](const IRAddress &a) { named = named || same(a, p_address); });
				if (named && !p_allowed(ops[i], String(field.key))) {
					return false;
				}
			}
		}
		return true;
	};
	const auto unchanged = [&](const IRAddress &p_address) {
		return p_address.mode == Address::CONSTANT || ((p_address.mode == Address::LOCAL_VARIABLE || p_address.mode == Address::FUNCTION_PARAMETER) && only(p_address, reads_value));
	};
	const auto keeps_size = [](const IROp &p_op, const String &) {
		return p_op.op == StringName("get") || p_op.op == StringName("set") || (p_op.op == StringName("call_builtin_type") && (text(p_op, "method") == "size" || text(p_op, "method") == "fill"));
	};
	if (!unchanged(p_variable)) {
		return;
	}
	// Added to the variable: not the variable itself (`i + i`), which the
	// body leaves alone but each pass changes.
	const auto offset = [&](const IRAddress &p_address) { return !same(p_address, p_variable) && unchanged(p_address); };
	HashMap<String, String> declared; // The call -> its bool.
	for (int i = current_op + 1; i < end; i++) {
		const IRAddress *array = ops[i].op == StringName("get") || ops[i].op == StringName("set") ? native_array_of(ops[i]) : nullptr;
		if (array == nullptr || !only(*array, keeps_size)) {
			continue;
		}
		const IRAddress &index = address(ops[i], "index");
		String first;
		if (same(index, p_variable)) {
			first = p_v + "from";
		} else if (index.mode == Address::TEMPORARY) {
			// The op that made the index, in the straight-line code before.
			int made = i - 1;
			while (made > current_op && (op_flags(ops[made].op) & OP_STRAIGHT) && !((op_flags(ops[made].op) & OP_WRITES) && same(address(ops[made], "target"), index))) {
				made--;
			}
			if (ops[made].op != StringName("binary_operator")) {
				continue;
			}
			const Variant::Operator operation = operator_from_name(text(ops[made], "operator"));
			const IRAddress &left = address(ops[made], "left");
			const IRAddress &right = address(ops[made], "right");
			if (kind_of(left.type) != Kind::INT || kind_of(right.type) != Kind::INT) {
				continue;
			}
			if (same(left, p_variable) && offset(right) && (operation == Variant::OP_ADD || operation == Variant::OP_SUBTRACT)) {
				first = vformat("gdnc::%s(%sfrom, %s)", operation == Variant::OP_ADD ? "wrap_add" : "wrap_sub", p_v, read(right));
			} else if (same(right, p_variable) && offset(left) && operation == Variant::OP_ADD) {
				first = vformat("gdnc::wrap_add(%s, %sfrom)", read(left), p_v);
			}
		}
		if (first.is_empty()) {
			continue;
		}
		const String check = vformat("gdnc::range_fits(%sfrom, %sto, %sstep, %s, %s.size())", p_v, p_v, p_v, first, read(*array));
		if (!declared.has(check)) {
			declared[check] = vformat("%sfits%d", p_v, declared.size());
			declare_local("bool", declared[check], check);
		}
		range_checks[i] = declared[check];
	}
}

// A small helper returning an argument, or choosing between arguments,
// preserves their common numeric type. Only accept bare returns and
// choices with no computation that could fail or run user code. All
// possible receivers must reach this implementation.
Kind ScriptEmitter::forwarded_number(const IROp &p_call) const {
	const StringName name = text(p_call, "function");
	int method = -1;
	const int owner = find_function(index, name, method);
	if (owner < 0 || name == StringName("_ready") || !has_native_entry(owner, method)) {
		return Kind::VARIANT;
	}
	const IRFunction &callee = project.classes[owner].functions[method];
	const Vector<IRAddress> &args = list(p_call, "args");
	if (callee.return_type.has_type() || args.is_empty() || args.size() != callee.params.size() || callee.ops.size() > 12) {
		return Kind::VARIANT;
	}
	const Kind kind = kind_of(args[0].type);
	if (kind != Kind::INT && kind != Kind::FLOAT) {
		return Kind::VARIANT;
	}
	for (int i = 0; i < args.size(); i++) {
		if (callee.params[i].type.has_type() || kind_of(args[i].type) != kind) {
			return Kind::VARIANT;
		}
	}
	int64_t choice = -1;
	for (const IROp &op : callee.ops) {
		if (op.op == StringName("start_block")) {
			continue;
		}
		if (op.op == StringName("return")) {
			const IRAddress &value = address(op, "value");
			if (value.mode != Address::FUNCTION_PARAMETER && !(value.mode == Address::TEMPORARY && value.slot == choice)) {
				return Kind::VARIANT;
			}
			if (!callee.is_static) {
				for (int child = 0; child < project.classes.size(); child++) {
					int other = -1;
					if (child != index && inherits(child, index) && find_function(child, name, other) != owner) {
						return Kind::VARIANT;
					}
				}
			}
			return kind;
		}
		if (op.op == StringName("start_ternary") && choice < 0 && address(op, "target").mode == Address::TEMPORARY) {
			choice = address(op, "target").slot;
		} else if (op.op == StringName("ternary_condition") && address(op, "condition").mode == Address::FUNCTION_PARAMETER) {
			continue;
		} else if ((op.op == StringName("ternary_true_expr") || op.op == StringName("ternary_false_expr")) && address(op, "value").mode == Address::FUNCTION_PARAMETER) {
			continue;
		} else if (op.op != StringName("end_ternary")) {
			return Kind::VARIANT;
		}
	}
	return Kind::VARIANT;
}

// The whole-function pass leaves a local in a Variant if it changes type.
// Keep that storage (and its debugger and lifetime semantics), but remember
// which numeric type each assignment gives it until control flow or a write
// invalidates the proof. At a join both paths must agree, including the
// path that skipped an if without an else.
void ScriptEmitter::find_numeric_reads() {
	using Facts = HashMap<uint32_t, Kind>;
	Facts locals;
	Vector<Facts> branches;
	int64_t previous = -1;
	Kind result = Kind::VARIANT;
	for (int i = 0; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		// A dynamic temporary is usable only by the very next op.
		const int64_t last = previous;
		previous = -1;
		const auto number = [&](const IRAddress &a) {
			const Kind kind = kind_of(a.type);
			if (kind == Kind::INT || kind == Kind::FLOAT) {
				return kind;
			}
			if (!a.type.has_type()) {
				if (a.mode == Address::LOCAL_VARIABLE && locals.has(a.slot)) {
					return locals[a.slot];
				}
				if (a.mode == Address::TEMPORARY && a.slot == last) {
					return result;
				}
			}
			return Kind::VARIANT;
		};
		if (op.op == StringName("call_self") && address(op, "target").mode == Address::TEMPORARY) {
			result = forwarded_number(op);
			previous = address(op, "target").slot;
		} else if (op.op == StringName("if")) {
			branches.push_back(Facts(locals));
		} else if (op.op == StringName("else")) {
			SWAP(branches.write[branches.size() - 1], locals);
		} else if (op.op == StringName("endif")) {
			const Facts &other = branches[branches.size() - 1];
			Facts common;
			for (const KeyValue<uint32_t, Kind> &entry : locals) {
				if (other.has(entry.key) && other[entry.key] == entry.value) {
					common[entry.key] = entry.value;
				}
			}
			locals = common;
			branches.resize(branches.size() - 1);
		} else if (op.op == StringName("assign")) {
			const IRAddress &target = address(op, "target");
			if (target.mode == Address::LOCAL_VARIABLE) {
				const Kind kind = number(address(op, "source"));
				if (!target.type.has_type() && kind != Kind::VARIANT) {
					locals[target.slot] = kind;
				} else {
					locals.erase(target.slot);
				}
			}
		} else if (op.op == StringName("binary_operator")) {
			const IRAddress &target = address(op, "target");
			if (target.mode == Address::LOCAL_VARIABLE) {
				locals.erase(target.slot);
			}
			if (target.mode != Address::TEMPORARY || target.type.has_type()) {
				continue;
			}
			const Kind left = number(address(op, "left"));
			const Kind right = number(address(op, "right"));
			if (left == Kind::VARIANT || right == Kind::VARIANT) {
				continue;
			}
			const Variant::Operator operation = operator_from_name(text(op, "operator"));
			if (operation == Variant::OP_ADD || operation == Variant::OP_SUBTRACT || operation == Variant::OP_MULTIPLY) {
				previous = target.slot;
				result = left == Kind::INT && right == Kind::INT ? Kind::INT : Kind::FLOAT;
			} else if (operation < Variant::OP_EQUAL || operation > Variant::OP_GREATER_EQUAL) {
				continue;
			}
			numeric_reads[i] = Pair<Kind, Kind>(left, right);
		} else if (op.op != StringName("clear_temporaries")) {
			// Loop back edges and skipped expressions need their own joins.
			// Drop facts on both sides rather than assume one pass.
			if (!(op_flags(op.op) & OP_STRAIGHT) && op.op != StringName("clear_address")) {
				locals.clear();
			} else {
				for (const IRField &field : op.fields) {
					if (field.kind == IRField::ADDRESS && field.address.mode == Address::LOCAL_VARIABLE && !reads_value(op, field.key)) {
						locals.erase(field.address.slot);
					}
				}
			}
		}
	}
}

// Godot reuses a stack slot for successive loops. Give their iterators
// separate inference keys when the only writes are the loop headers.
// Never separate a reference-bearing value from the write that releases it.
void ScriptEmitter::split_loop_locals(IRFunction &r_body, const HashMap<uint32_t, Variant::Type> &p_lists) const {
	HashMap<uint32_t, Vector<int>> declarations;
	uint32_t next_slot = 0;
	for (int i = 0; i < function->locals.size(); i++) {
		const IRVariable &local = function->locals[i];
		next_slot = MAX(next_slot, local.slot + 1);
		declarations[local.slot].push_back(i);
	}
	// Header op and element type for each lifetime of a shared slot.
	using Header = Pair<int, Variant::Type>;
	HashMap<uint32_t, Vector<Header>> headers;
	for (const KeyValue<uint32_t, Vector<int>> &entry : declarations) {
		if (entry.value.size() > 1 && int(entry.key) != function->rest_slot) {
			headers[entry.key] = Vector<Header>();
		}
	}
	if (headers.is_empty()) {
		return;
	}

	const Vector<IROp> &ops = function->ops;
	int source = -1;
	for (int i = 0; i < ops.size(); i++) {
		const IROp &op = ops[i];
		if (op.op == StringName("for_list_assignment") || op.op == StringName("for_range_assignment")) {
			source = i;
		}
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &a) {
				if (a.mode != Address::LOCAL_VARIABLE || !headers.has(a.slot)) {
					return;
				}
				const String key = field.key;
				if (a.type.has_type()) {
					headers.erase(a.slot);
				} else if (op.op == StringName("for") && key == "variable" && source >= 0) {
					Variant::Type type = Variant::INT; // range()
					if (ops[source].op == StringName("for_list_assignment")) {
						const IRAddress &list = address(ops[source], "list");
						if (list.mode != Address::LOCAL_VARIABLE || !p_lists.has(list.slot)) {
							headers.erase(a.slot);
							return;
						}
						const Variant::Type container = p_lists[list.slot];
						type = container == Variant::STRING ? Variant::STRING : Variant::get_indexed_element_type(container);
					}
					headers[a.slot].push_back(Header(i, type));
				} else if (headers[a.slot].is_empty() || !reads_value(op, key)) {
					headers.erase(a.slot);
				}
			});
		}
	}

	// One declaration per header, in source order. Scope changes refer to
	// declaration indices, so the debugger follows each renamed local too.
	for (const KeyValue<uint32_t, Vector<Header>> &entry : headers) {
		const Vector<int> &locals = declarations[entry.key];
		if (locals.size() != entry.value.size()) {
			continue;
		}
		// Reuse the same storage for equal types (including all Strings).
		HashMap<Variant::Type, uint32_t> slots;
		slots[entry.value[0].second] = entry.key;
		for (int n = 1; n < locals.size(); n++) {
			const Variant::Type type = entry.value[n].second;
			if (!slots.has(type)) {
				slots[type] = next_slot++;
			}
			const uint32_t slot = slots[type];
			if (slot == entry.key) {
				continue;
			}
			r_body.locals.write[locals[n]].slot = slot;
			const int end = n + 1 < locals.size() ? entry.value[n + 1].first : ops.size();
			for (int i = entry.value[n].first; i < end; i++) {
				for (IRField &field : r_body.ops.write[i].fields) {
					const auto rename = [&](IRAddress &a) {
						if (a.mode == Address::LOCAL_VARIABLE && a.slot == entry.key) {
							a.slot = slot;
						}
					};
					if (field.kind == IRField::ADDRESS) {
						rename(field.address);
					}
					for (IRAddress &a : field.list) {
						rename(a);
					}
				}
			}
		}
	}
}

// Types the untyped locals whose every value is an int, a float, a bool or
// a plain value (a vector, a Rect2, a Color...: inferable()), and the
// Variant temporaries computed from them, as the script would have with
// `var i := 0`: GDScript's own compiler emits the same ops for that, with
// these types. A local qualifies only if every op writing it is an
// assignment, operator or member read giving it that type, every op
// reading it is one that reads the typed value as it reads the Variant
// (reads_value(); a value's method call, member read and member write by
// name where its type has that method or member, as for a typed value),
// and no read can come before a write (`var y` with no value holds null,
// as does a loop's local once cleared at the end of a pass).
// Not in a coroutine. `function` points to inferred_function if any is.
void ScriptEmitter::infer_local_types() {
	constexpr int UNKNOWN = -1; // No write seen yet.
	constexpr int VARIANT = Variant::VARIANT_MAX; // Stays a Variant.
	constexpr uint32_t TEMPORARY = 1u << 31; // A key's bit for a temporary.
	// An empty local Array populated solely by append(). Keep the
	// Array and its iterator as Variants, but track the values inserted
	// into it. A copy, capture or any other use disqualifies the slot.
	HashMap<uint32_t, Vector<int>> appends;
	// A packed array fixes its element type even when append converts its
	// argument. Require the same single initialisation and restricted uses
	// as for an Array. A String literal also fixes the container type.
	// Only specialise the loop read, never the storage.
	HashMap<uint32_t, Variant::Type> known_lists;
	HashSet<uint32_t> escaped;
	// The block depth of each slot's initialisation, while that block is
	// open: a loop elsewhere may find the local still null (`var x`, then
	// `if c: x = []`), so its slot is dropped.
	HashMap<uint32_t, int> made_at_depth;
	int made_depth = 0;
	for (int i = 0; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		if (op.op == StringName("start_block")) {
			made_depth++;
		} else if (op.op == StringName("end_block")) {
			made_depth--;
			Vector<uint32_t> ended;
			for (const KeyValue<uint32_t, int> &made : made_at_depth) {
				if (made.value > made_depth) {
					ended.push_back(made.key);
				}
			}
			for (uint32_t slot : ended) {
				made_at_depth.erase(slot);
			}
		}
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &a) {
				if (a.mode != Address::LOCAL_VARIABLE || escaped.has(a.slot)) {
					return;
				}
				const String key = field.key;
				if (field.kind == IRField::ADDRESS && op.op == StringName("assign") && key == "target" && i > 0 &&
						!appends.has(a.slot) && !known_lists.has(a.slot) && int(a.slot) != function->rest_slot) {
					const IROp &maker = function->ops[i - 1];
					const IRAddress &source = address(op, "source");
					if (!a.type.has_type() && source.mode == Address::CONSTANT && source.constant.get_type() == Variant::STRING) {
						known_lists[a.slot] = Variant::STRING;
						made_at_depth[a.slot] = made_depth;
						return;
					}
					const Variant::Type type = source.type.builtin_type;
					const bool packed = maker.op == StringName("construct") && !a.type.has_type() && source.type.kind == GDScriptDataType::BUILTIN &&
							(packed_class(type) || type == Variant::PACKED_STRING_ARRAY);
					if ((packed || maker.op == StringName("construct_array")) && list(maker, "args").is_empty()) {
						const IRAddress &made = address(maker, "target");
						if (source.mode == Address::TEMPORARY && made.mode == source.mode && made.slot == source.slot) {
							appends[a.slot] = Vector<int>();
							made_at_depth[a.slot] = made_depth;
							if (packed) {
								known_lists[a.slot] = type;
							}
							return;
						}
					}
				}
				if (field.kind == IRField::ADDRESS && (appends.has(a.slot) || known_lists.has(a.slot))) {
					if (op.op == StringName("for_list_assignment") && key == "list" && made_at_depth.has(a.slot)) {
						return;
					}
					if (appends.has(a.slot) && op.op == StringName("call") && key == "base" && text(op, "function") == "append" && list(op, "args").size() == 1) {
						appends[a.slot].push_back(i);
						return;
					}
				}
				escaped.insert(a.slot);
				appends.erase(a.slot);
				known_lists.erase(a.slot);
			});
		}
	}

	IRFunction body = *function;
	split_loop_locals(body, known_lists);
	const Vector<IROp> &ops = body.ops;

	// Keys: a local's slot; or, for a Variant temporary, one use of it,
	// from its first write to the clear_temporaries GDScript emits after
	// the statement that read it.
	HashSet<uint32_t> untyped;
	HashSet<uint32_t> int_slots;
	HashSet<uint32_t> refused;
	for (const IRVariable &local : body.locals) {
		// A range variable often reuses an untyped local's slot. Allow
		// that slot only if both uses prove to be ints.
		if (int(local.slot) != function->rest_slot && kind_of(local.type) == Kind::INT) {
			int_slots.insert(local.slot);
		} else if (local.type.has_type() || int(local.slot) == function->rest_slot) {
			refused.insert(local.slot);
		} else {
			untyped.insert(local.slot);
		}
	}
	Vector<HashMap<uint32_t, uint32_t>> uses; // Per op: temporary slot -> key.
	uses.resize(ops.size());
	HashMap<uint32_t, uint32_t> use_of;
	uint32_t next_use = 0;
	for (int i = 0; i < ops.size(); i++) {
		for (const IRField &field : ops[i].fields) {
			field.for_each_address([&](const IRAddress &p_address) {
				if (p_address.mode == Address::TEMPORARY && !p_address.type.has_type()) {
					if (!use_of.has(p_address.slot)) {
						use_of[p_address.slot] = TEMPORARY | next_use++;
					}
					uses.write[i][p_address.slot] = use_of[p_address.slot];
				}
			});
		}
		if (ops[i].op == StringName("clear_temporaries")) {
			for (const IRAddress &cleared : list(ops[i], "addresses")) {
				use_of.erase(cleared.slot);
			}
		}
	}
	const auto key_of = [&](int p_op, const IRAddress &p_address) -> int64_t {
		if (p_address.type.has_type()) {
			return -1;
		}
		if (p_address.mode == Address::LOCAL_VARIABLE && untyped.has(p_address.slot) && !refused.has(p_address.slot)) {
			return p_address.slot;
		}
		const uint32_t *use = p_address.mode == Address::TEMPORARY ? uses[p_op].getptr(p_address.slot) : nullptr;
		return use != nullptr ? int64_t(*use) : -1;
	};
	const auto writes = [](const IROp &p_op, const String &p_key) {
		return (p_key == "target" && (p_op.op == StringName("assign") || p_op.op == StringName("binary_operator") || p_op.op == StringName("unary_operator") || p_op.op == StringName("call_utility") || p_op.op == StringName("get_named"))) ||
				(p_key == "variable" && p_op.op == StringName("for"));
	};
	// Per `for` op: the op assigning its loop's list or range just before.
	HashMap<int, int> loop_sources;

	// Refuse any key used other than by an allowed read or write, and a
	// local read where no write in its block came first: a write is known
	// done from there to the end of the block holding it.
	HashMap<uint32_t, int> written_at_depth;
	int depth = 0;
	Vector<int> written_by; // Ops writing a key.
	Vector<int> mixed_operators; // Binary operators reading one.
	// A key a method call, member read or member write by name works on:
	// a value's; or an index or a loop's list: a number's (each checked once
	// its type is known, member_use_allowed()).
	Vector<Pair<int, uint32_t>> member_uses;
	HashSet<uint32_t> keys;
	for (int i = 0; i < ops.size(); i++) {
		const IROp &op = ops[i];
		if (op.op == StringName("start_block")) {
			depth++;
		} else if (op.op == StringName("end_block")) {
			depth--;
			Vector<uint32_t> ended;
			for (const KeyValue<uint32_t, int> &written : written_at_depth) {
				if (written.value > depth) {
					ended.push_back(written.key);
				}
			}
			for (uint32_t slot : ended) {
				written_at_depth.erase(slot);
			}
		}
		if (op.op == StringName("for")) {
			for (int j = i - 1; j >= 0; j--) {
				if (ops[j].op == StringName("for_list_assignment") || ops[j].op == StringName("for_range_assignment")) {
					loop_sources[i] = j;
					break;
				}
			}
		}
		if (op.op == StringName("clear_address")) {
			const IRAddress &a = address(op, "address");
			if (a.mode == Address::LOCAL_VARIABLE && a.type.has_type()) {
				refused.insert(a.slot); // Typed clears show zero, inferred clears show null.
			}
		}
		int64_t written = -1;
		for (const IRField &field : op.fields) {
			const String key = field.key;
			field.for_each_address([&](const IRAddress &p_address) {
				const int64_t use = key_of(i, p_address);
				if (use < 0) {
					return;
				}
				keys.insert(uint32_t(use));
				if (op.op == StringName("binary_operator") && key != "target" && (mixed_operators.is_empty() || mixed_operators[mixed_operators.size() - 1] != i)) {
					mixed_operators.push_back(i);
				}
				const bool member_use = (op.op == StringName("call") && key == "base") || (op.op == StringName("get_named") && key == "source") || (op.op == StringName("set_named") && key == "target");
				if (field.kind == IRField::ADDRESS && writes(op, key)) {
					written = use;
				} else if (member_use) {
					member_uses.push_back(Pair<int, uint32_t>(i, uint32_t(use)));
					if (!(use & TEMPORARY) && !written_at_depth.has(uint32_t(use))) {
						refused.insert(uint32_t(use));
					}
				} else if (op.op == StringName("clear_temporaries")) {
					// The end of a temporary's use, not a read.
				} else if (op.op == StringName("clear_address") && !(use & TEMPORARY)) {
					// Null again (a loop's locals, at the end of each pass): a
					// read needs a write first.
					written_at_depth.erase(uint32_t(use));
				} else if (!reads_value(op, key) || (!(use & TEMPORARY) && !written_at_depth.has(uint32_t(use)))) {
					refused.insert(uint32_t(use));
				} else if (key == "index" || key == "list") {
					member_uses.push_back(Pair<int, uint32_t>(i, uint32_t(use)));
				}
			});
		}
		if (written >= 0) {
			written_by.push_back(i);
			if (!(written & TEMPORARY) && !written_at_depth.has(uint32_t(written))) {
				written_at_depth[uint32_t(written)] = depth;
			}
		}
	}

	// Each key's type: the one type every write gives it, found by
	// narrowing from "unknown" (loops write locals from themselves) until
	// nothing changes; then what is still unknown stays a Variant, and
	// narrowing runs again.
	HashMap<uint32_t, int> types;
	for (uint32_t key : keys) {
		types[key] = refused.has(key) ? VARIANT : UNKNOWN;
	}
	const auto type_of = [&](int p_op, const IRAddress &p_address) -> int {
		const int64_t use = key_of(p_op, p_address);
		if (use >= 0) {
			return types[uint32_t(use)];
		}
		return p_address.type.kind == GDScriptDataType::BUILTIN ? int(p_address.type.builtin_type) : VARIANT;
	};
	// An operator's result type: NIL where the engine has no evaluator for
	// its operands' types (an error at run time, as the generated code
	// evaluates such operands as GDScript does).
	const auto operator_type = [&](int p_op) -> int {
		const IROp &op = ops[p_op];
		const bool binary = op.op == StringName("binary_operator");
		const int left = type_of(p_op, address(op, binary ? "left" : "operand"));
		const int right = binary ? type_of(p_op, address(op, "right")) : int(Variant::NIL);
		if (left == VARIANT || right == VARIANT) {
			return VARIANT;
		}
		if (left == UNKNOWN || right == UNKNOWN) {
			return UNKNOWN;
		}
		const Variant::Operator operation = operator_from_name(text(op, "operator"));
		return operation == Variant::OP_MAX ? int(Variant::NIL) : int(Variant::get_operator_return_type(operation, Variant::Type(left), Variant::Type(right)));
	};
	// A loop's variable: a range, a count, a packed array or an Array of proven ints.
	const auto loop_type = [&](int p_op) -> int {
		const int *source = loop_sources.getptr(p_op);
		if (source == nullptr) {
			return VARIANT;
		}
		if (ops[*source].op == StringName("for_range_assignment")) {
			return Variant::INT;
		}
		const IRAddress &container = address(ops[*source], "list");
		if (container.mode == Address::LOCAL_VARIABLE && known_lists.has(container.slot)) {
			const Variant::Type type = known_lists[container.slot];
			return type == Variant::STRING ? VARIANT : int(Variant::get_indexed_element_type(type));
		}
		if (container.mode == Address::LOCAL_VARIABLE && appends.has(container.slot) && !appends[container.slot].is_empty()) {
			for (int i : appends[container.slot]) {
				const int type = type_of(i, list(ops[i], "args")[0]);
				if (type != Variant::INT) {
					return type == UNKNOWN ? UNKNOWN : VARIANT;
				}
			}
			return Variant::INT;
		}
		const int type = type_of(*source, container);
		return type == Variant::INT || type == UNKNOWN ? type : VARIANT;
	};
	// A utility function's result: max(), min() and clamp() return one of
	// their arguments, so all ints give an int and all floats a float;
	// lerp() of two ints or two floats gives a float (emit_number_utility()).
	const auto utility_type = [&](int p_op) -> int {
		const String function = text(ops[p_op], "function");
		const Vector<IRAddress> &args = list(ops[p_op], "args");
		const bool lerp = function == "lerp" && args.size() == 3;
		if (!(lerp || ((function == "max" || function == "min") && args.size() >= 2) || (function == "clamp" && args.size() == 3))) {
			return VARIANT;
		}
		int common = UNKNOWN;
		bool unknown = false;
		for (int i = 0; i < args.size(); i++) {
			const int type = type_of(p_op, args[i]);
			if (type == UNKNOWN) {
				unknown = true;
			} else if ((type != Variant::INT && type != Variant::FLOAT) || (common != UNKNOWN && type != common && !(lerp && i == 2))) {
				return VARIANT;
			} else if (!(lerp && i == 2)) {
				common = type;
			}
		}
		return unknown ? UNKNOWN : lerp ? int(Variant::FLOAT) : common;
	};
	// A member of a value (`v.x`, `r.size`): its type, read by the engine's
	// getter, as for a typed value (emit_value_member()).
	const auto member_type = [&](int p_op) -> int {
		const int base = type_of(p_op, address(ops[p_op], "source"));
		if (base == UNKNOWN || base == VARIANT) {
			return base;
		}
		const StringName name = text(ops[p_op], "name");
		return is_value(kind_of_builtin(Variant::Type(base))) && Variant::has_member(Variant::Type(base), name) ? int(Variant::get_member_type(Variant::Type(base), name)) : VARIANT;
	};
	// The types a key can take: native storage holding the whole value.
	const auto inferable = [](int p_type) {
		return p_type == Variant::BOOL || p_type == Variant::INT || p_type == Variant::FLOAT ||
				(p_type >= 0 && p_type < VARIANT && is_trivial_type(Variant::Type(p_type)) && is_value(kind_of_builtin(Variant::Type(p_type))));
	};
	const auto result_type = [&](int p_op) -> int {
		const StringName &name = ops[p_op].op;
		const int result = name == StringName("assign") ? type_of(p_op, address(ops[p_op], "source")) : name == StringName("for") ? loop_type(p_op) : name == StringName("call_utility") ? utility_type(p_op) : name == StringName("get_named") ? member_type(p_op) : operator_type(p_op);
		return result == UNKNOWN || inferable(result) ? result : VARIANT;
	};
	// Whether a method call, member read or member write by name on a
	// value of type `p_type` is one typed code makes on it; for an index
	// or a loop's list, whether it is a number.
	const auto member_use_allowed = [&](int p_op, int p_type) {
		const IROp &op = ops[p_op];
		if (op.op != StringName("call") && op.op != StringName("get_named") && op.op != StringName("set_named")) {
			return !is_value(kind_of_builtin(Variant::Type(p_type))); // An index or a loop's list.
		}
		if (!is_value(kind_of_builtin(Variant::Type(p_type)))) {
			return false; // An int's, a float's or a bool's: left to the Variant.
		}
		if (op.op == StringName("call")) {
			const StringName method = text(op, "function");
			return Variant::has_builtin_method(Variant::Type(p_type), method) && !Variant::is_builtin_method_vararg(Variant::Type(p_type), method) && !Variant::is_builtin_method_static(Variant::Type(p_type), method);
		}
		return Variant::has_member(Variant::Type(p_type), text(op, "name"));
	};
	for (int pass = 0; pass < 2; pass++) {
		for (bool changed = true; changed;) {
			changed = false;
			// Beside a Variant, an operator is still the engine's, and a typed
			// operand would cost a Variant built for it each time: keep it one.
			// Allow a loop counter compared with a dynamic limit to keep
			// its type for the arithmetic and indexing in the body.
			for (int i : mixed_operators) {
				const String symbol = text(ops[i], "operator");
				if ((symbol == "<=" || symbol == "<" || symbol == ">=" || symbol == ">") &&
						(address(ops[i], "left").mode == Address::FUNCTION_PARAMETER || address(ops[i], "right").mode == Address::FUNCTION_PARAMETER)) {
					continue;
				}
				const IRAddress &left = address(ops[i], "left");
				const IRAddress &right = address(ops[i], "right");
				for (const IRAddress *side : { &left, &right }) {
					const int64_t use = key_of(i, *side);
					const IRAddress &other = side == &left ? right : left;
					if (use >= 0 && types[uint32_t(use)] != VARIANT && types[uint32_t(use)] != UNKNOWN && type_of(i, other) == VARIANT) {
						types[uint32_t(use)] = VARIANT;
						changed = true;
					}
				}
			}
			for (const Pair<int, uint32_t> &use : member_uses) {
				const int type = types[use.second];
				if (type != UNKNOWN && type != VARIANT && !member_use_allowed(use.first, type)) {
					types[use.second] = VARIANT;
					changed = true;
				}
			}
			for (int i : written_by) {
				const int64_t target = key_of(i, address(ops[i], ops[i].op == StringName("for") ? "variable" : "target"));
				if (target < 0) {
					continue; // A local refused after this write.
				}
				const uint32_t key = uint32_t(target);
				int result = result_type(i);
				if (int_slots.has(key) && result != UNKNOWN && result != Variant::INT) {
					result = VARIANT;
				}
				const int joined = types[key] == UNKNOWN ? result : (result == UNKNOWN || result == types[key] ? types[key] : VARIANT);
				if (joined != types[key]) {
					types[key] = joined;
					changed = true;
				}
			}
		}
		for (KeyValue<uint32_t, int> &type : types) {
			type.value = type.value == UNKNOWN ? VARIANT : type.value;
		}
	}

	// Keep the element proof above separate from the container proof.
	// Even mixed appends preserve an unescaped [] as an Array. Reuse
	// normal Array iteration, including its live size and snapshot.
	for (const KeyValue<uint32_t, Vector<int>> &entry : appends) {
		if (!known_lists.has(entry.key)) {
			known_lists[entry.key] = Variant::ARRAY;
		}
	}
	bool any = !known_lists.is_empty();
	for (const KeyValue<uint32_t, int> &type : types) {
		any = any || type.value != VARIANT;
	}
	if (!any) {
		return;
	}
	inferred_function = body;
	const auto typed = [&](int p_op, IRAddress &p_address) {
		const int64_t use = key_of(p_op, p_address);
		if (use >= 0 && types[uint32_t(use)] != VARIANT) {
			p_address.type.kind = GDScriptDataType::BUILTIN;
			p_address.type.builtin_type = Variant::Type(types[uint32_t(use)]);
			return true;
		}
		return false;
	};
	for (int i = 0; i < inferred_function.ops.size(); i++) {
		IROp &op = inferred_function.ops.write[i];
		for (IRField &field : op.fields) {
			Vector<IRAddress> listed;
			for (IRAddress address : field.list) {
				// A typed temporary is not cleared, as GDScript clears none.
				if (!typed(i, address) || op.op != StringName("clear_temporaries")) {
					listed.push_back(address);
				}
			}
			field.list = listed;
			if (field.kind == IRField::ADDRESS) {
				if (op.op == StringName("for_list_assignment") && field.key == StringName("list") &&
						field.address.mode == Address::LOCAL_VARIABLE && known_lists.has(field.address.slot)) {
					field.address.type.kind = GDScriptDataType::BUILTIN;
					field.address.type.builtin_type = known_lists[field.address.slot];
				} else {
					typed(i, field.address);
				}
			}
		}
	}
	const auto inferred = [&](int p_op, const char *p_key) {
		const int64_t use = key_of(p_op, address(ops[p_op], p_key));
		return use >= 0 && types[uint32_t(use)] != VARIANT;
	};
	for (int i = 0; i < ops.size(); i++) {
		// write_set() keys by the Variant (SET_KEYED_VALIDATED) for a value
		// not typed in the source, whatever the index.
		if (((ops[i].op == StringName("get") || ops[i].op == StringName("set")) && inferred(i, "index")) || (ops[i].op == StringName("set") && inferred(i, "source"))) {
			keyed_index_ops.insert(i);
		}
		if (ops[i].op == StringName("binary_operator") && operator_from_name(text(ops[i], "operator")) == Variant::OP_MODULE && (inferred(i, "left") || inferred(i, "right"))) {
			untyped_format_ops.insert(i);
		}
	}
	for (IRVariable &local : inferred_function.locals) {
		const int *type = types.getptr(local.slot);
		if (type != nullptr && *type != VARIANT) {
			inferred_locals.insert(local.slot);
			local.type.kind = GDScriptDataType::BUILTIN;
			local.type.builtin_type = Variant::Type(*type);
		}
	}
	function = &inferred_function;
}

// Finds object_locals: `var e = Enemy.new()`, `var child = get_child(0)`.
// A local qualifies if every op that gives it a value assigns null or the
// result of an op that cannot give an object of another class: new(), an
// engine method or a cast, all of one type. A typed variable's value does
// not: a release build goes on after a failed check with the wrong object
// in it (ASSIGN_TYPED_NATIVE), and direct access is of no use there: the
// lookup by name reports the error. Nor does a script function's, which an
// override may declare with another type.
void ScriptEmitter::find_object_locals() {
	object_locals.clear();
	member_hints.clear();
	packed_hints.clear();
	HashSet<uint32_t> refused;
	for (const IRVariable &local : function->locals) {
		if (local.type.has_type() || int(local.slot) == function->rest_slot) {
			refused.insert(local.slot); // A slot two variables share must be untyped for both.
		}
	}
	HashMap<uint32_t, int> made_by; // Temporary slot -> the last op writing it.
	for (int i = 0; i < function->ops.size(); i++) {
		const IROp &op = function->ops[i];
		// These change the object, not the variable, or make it null.
		if (op.op == StringName("set") || op.op == StringName("set_named") || op.op == StringName("assign_null") || op.op == StringName("clear_address")) {
			continue;
		}
		for (const IRField &field : op.fields) {
			const String key = field.key;
			if (field.kind != IRField::ADDRESS || (key != "target" && key != "variable")) {
				continue;
			}
			const uint32_t slot = field.address.slot;
			if (field.address.mode == Address::TEMPORARY) {
				made_by[slot] = i;
			}
			if (field.address.mode != Address::LOCAL_VARIABLE || refused.has(slot)) {
				continue;
			}
			GDScriptDataType type;
			if (op.op == StringName("assign")) {
				const IRAddress &source = address(op, "source");
				if (source.type.kind == GDScriptDataType::BUILTIN && source.type.builtin_type == Variant::NIL) {
					continue;
				}
				const int *maker = source.mode == Address::TEMPORARY ? made_by.getptr(source.slot) : nullptr;
				if (maker && function->ops[*maker].op == StringName("construct") && source.type.kind == GDScriptDataType::BUILTIN &&
						Variant::get_indexed_element_type(source.type.builtin_type) == Variant::INT && packed_class(source.type.builtin_type)) {
					packed_hints[slot] = source.type.builtin_type;
				}
				if (maker != nullptr && makes_object_of_type(function->ops[*maker])) {
					type = source.type;
				} else if (maker && function->ops[*maker].op == StringName("get")) {
					const GDScriptDataType &array = address(function->ops[*maker], "source").type;
					if (array.kind == GDScriptDataType::BUILTIN && array.builtin_type == Variant::ARRAY && array.has_container_element_type(0)) {
						member_hints[slot] = array.get_container_element_type(0);
					}
				}
			}
			const GDScriptDataType *held = object_locals.getptr(slot);
			// The script too: == takes two scripts with no reference held for one.
			if (engine_class_of(type) == StringName() || (held != nullptr && (*held != type || held->script_type != type.script_type))) {
				refused.insert(slot);
				object_locals.erase(slot);
			} else {
				object_locals[slot] = type;
			}
		}
	}
}

// Whether the object `p_op` gives is null or of its target's type, in a
// release build too (where a failed cast to an engine class gives the value
// it was given, never an object of another class).
bool ScriptEmitter::makes_object_of_type(const IROp &p_op) const {
	return p_op.op == StringName("cast") || p_op.op == StringName("call_method_bind") || p_op.op == StringName("call_method_bind_validated") ||
			(p_op.op == StringName("call") && native_class_name(address(p_op, "base")) != StringName() && text(p_op, "function") == "new");
}

// The type of the object `p_address` holds, or null: its own, or the one
// found for an untyped local.
GDScriptDataType ScriptEmitter::object_type(const IRAddress &p_address) const {
	const GDScriptDataType *held = p_address.mode == Address::LOCAL_VARIABLE && !p_address.type.has_type() ? object_locals.getptr(p_address.slot) : nullptr;
	return held != nullptr ? *held : p_address.type;
}

String ScriptEmitter::variable_suffix(Address::AddressMode p_mode, uint32_t p_slot, Kind p_kind) const {
	return p_mode == Address::LOCAL_VARIABLE && native_arrays.has(p_slot) ? String("a") : kind_suffix(p_kind);
}

} // namespace gdnc::emitter_internal
