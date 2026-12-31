// ScriptEmitter: group independent scalar loops for native vectorisation.
#include "gdnc_emitter_internal.h"

namespace gdnc::emitter_internal {

static bool packed_vector(Kind p_kind) {
	return p_kind == value_kind(Variant::VECTOR2) || p_kind == value_kind(Variant::VECTOR3) ||
			p_kind == value_kind(Variant::VECTOR4) || p_kind == value_kind(Variant::COLOR);
}

// Whether `p_op` is a utility call emitted as plain arithmetic on native
// numbers (emit_inline_utility()): it cannot fail or
// run other code. posmod() and wrapi() can divide by zero, so are not;
// max() and the others of any type give a Variant.
bool ScriptEmitter::is_pure_number_call(const IROp &p_op) const {
	static const char *const PURE[] = { "absi", "absf", "maxi", "maxf", "mini", "minf", "clampi", "clampf", "lerpf", "sqrt" };
	const String name = text(p_op, "function");
	const Vector<IRAddress> &args = list(p_op, "args");
	bool pure = false;
	for (const char *function_name : PURE) {
		pure = pure || name == function_name;
	}
	if (!pure || address(p_op, "target").mode == Address::NIL) {
		return false;
	}
	for (int i = 0; i < args.size(); i++) {
		const IRAddress &arg = args[i];
		const Kind kind = kind_of(arg.type);
		if ((kind != Kind::INT && kind != Kind::FLOAT) || arg.fold.is_valid() ||
				(arg.mode != Address::LOCAL_VARIABLE && arg.mode != Address::TEMPORARY && arg.mode != Address::CONSTANT && arg.mode != Address::FUNCTION_PARAMETER)) {
			return false;
		}
		if (kind == Kind::FLOAT && Variant::get_utility_function_argument_type(name, i) != Variant::FLOAT) {
			return false;
		}
	}
	return true;
}

// Prove a common contiguous index for all accesses. Keep the original
// iteration order so LLVM can decide which reductions and dependencies
// permit vectorisation under the target's floating-point rules.
bool ScriptEmitter::emit_packed_range(Loop &p_loop, const String &p_control) {
	const Vector<IROp> &ops = function->ops;
	const int header = current_op;
	const IRAddress &index = address(ops[header], "variable");
	const bool direct = p_loop.packed_container != nullptr;
	const Kind element = direct ? p_loop.packed_element : Kind::INT;
	if (coroutine || index.mode != Address::LOCAL_VARIABLE || kind_of(index.type) != element ||
			(!is_scalar(element) && !packed_vector(element))) {
		return true;
	}
	HashMap<uint32_t, IRAddress> arrays;
	HashSet<uint32_t> written;
	const IRAddress *offset = nullptr;
	// Recognise a leading "var j := i % array.size()". Require the
	// entire body to use this one index and never reassign it.
	int body = header + 1;
	const IRAddress *wrapped = nullptr;
	const IRAddress *period = nullptr;
	if (!direct && body < ops.size() && ops[body].op == StringName("start_block")) {
		body++;
	}
	if (!direct && body + 2 < ops.size() && ops[body].op == StringName("call_builtin_type")) {
		const IROp &call = ops[body];
		const IROp &mod = ops[body + 1];
		const IROp &assign = ops[body + 2];
		period = &address(call, "base");
		if (text(call, "method") != "size" || !list(call, "args").is_empty() ||
				period->mode != Address::LOCAL_VARIABLE || period->type.kind != GDScriptDataType::BUILTIN ||
				!packed_class(period->type.builtin_type) || mod.op != StringName("binary_operator") ||
				text(mod, "operator") != "%" || assign.op != StringName("assign")) {
			return true;
		}
		auto feeds = [&](const IROp &producer, const IRAddress &input) {
			const IRAddress &out = address(producer, "target");
			return out.mode == Address::TEMPORARY && input.mode == Address::TEMPORARY &&
					out.slot == input.slot && kind_of(out.type) == Kind::INT && kind_of(input.type) == Kind::INT;
		};
		wrapped = &address(assign, "target");
		if (address(mod, "left").mode != Address::LOCAL_VARIABLE || address(mod, "left").slot != index.slot ||
				!feeds(call, address(mod, "right")) || !feeds(mod, address(assign, "source")) ||
				wrapped->mode != Address::LOCAL_VARIABLE || wrapped->slot == index.slot || kind_of(wrapped->type) != Kind::INT) {
			return true;
		}
		body += 3;
	} else {
		body = header + 1;
	}
	// A dynamic integer load followed by a comparison and branch can
	// bypass both Variants when the span and scratch slots check out.
	int predicate = -1;
	String scratch_guard;
	int end = -1;
	for (int i = body; i < ops.size() && i <= header + 64; i++) {
		const IROp &op = ops[i];
		const String name = op.op;
		if (name == "endfor") {
			end = i;
			break;
		}
		if (name == "start_block" || name == "end_block" || name == "endif" || (name == "clear_temporaries" && list(op, "addresses").is_empty())) {
			continue;
		}
		const IRAddress *base = nullptr;
		if (name == "get" || name == "set") {
			base = &address(op, name == "get" ? "source" : "target");
			const IRAddress &value = address(op, name == "get" ? "target" : "source");
			bool numeric = false;
			IRAddress storage = *base;
			if (direct || base->mode != Address::LOCAL_VARIABLE) {
				return true;
			}
			if (name == "get" && !base->type.has_type() && packed_hints.has(base->slot)) {
				if (predicate >= 0 || i + 3 >= ops.size() || value.mode != Address::TEMPORARY || kind_of(value.type) != Kind::VARIANT) {
					return true;
				}
				const IROp &cmp = ops[i + 1];
				const IROp &branch = ops[i + 2];
				const IROp &clear = ops[i + 3];
				if (cmp.op != StringName("binary_operator") || branch.op != StringName("if") || clear.op != StringName("clear_temporaries")) {
					return true;
				}
				const String symbol = text(cmp, "operator");
				const IRAddress &result = address(cmp, "target");
				const IRAddress &rhs = address(cmp, "right");
				const Vector<IRAddress> &temps = list(clear, "addresses");
				auto matches = [](const IRAddress &a, const IRAddress &b) {
					return a.mode == Address::TEMPORARY && b.mode == a.mode && a.slot == b.slot &&
							kind_of(a.type) == Kind::VARIANT && kind_of(b.type) == Kind::VARIANT;
				};
				if ((symbol != "==" && symbol != "!=" && symbol != "<" && symbol != "<=" && symbol != ">" && symbol != ">=") ||
						!matches(value, address(cmp, "left")) || !matches(result, address(branch, "condition")) ||
						kind_of(rhs.type) != Kind::INT || rhs.fold.is_valid() ||
						(rhs.mode != Address::CONSTANT && rhs.mode != Address::LOCAL_VARIABLE && rhs.mode != Address::FUNCTION_PARAMETER) ||
						temps.size() != 2 || !matches(value, temps[0]) || !matches(result, temps[1])) {
					return true;
				}
				predicate = i;
				storage.type.builtin_type = packed_hints[base->slot];
				// Not only nil: an `if` not taken leaves its condition in its temporary.
				scratch_guard = vformat(" && gdnc::is_trivial(gdnc::type_of(%s)) && gdnc::is_trivial(gdnc::type_of(%s))", read(value), read(result));
			} else if (base->type.kind != GDScriptDataType::BUILTIN ||
					!packed_class(base->type.builtin_type, &numeric) || (!numeric && !packed_vector(kind_of(value.type))) ||
					kind_of(value.type) != kind_of_builtin(Variant::get_indexed_element_type(base->type.builtin_type))) {
				return true;
			}
			const IRAddress &at = address(op, "index");
			if (!wrapped && at.mode == Address::TEMPORARY && arrays.is_empty()) {
				// A single access at i - origin, with an invariant origin.
				const IROp &sub = ops[i - 1];
				if (sub.op != StringName("binary_operator") || text(sub, "operator") != "-" ||
						address(sub, "target").mode != Address::TEMPORARY || address(sub, "target").slot != at.slot ||
						address(sub, "left").mode != Address::LOCAL_VARIABLE || address(sub, "left").slot != index.slot) {
					return true;
				}
				offset = &address(sub, "right");
				if (offset->mode != Address::LOCAL_VARIABLE || offset->slot == index.slot || kind_of(offset->type) != Kind::INT) {
					return true;
				}
			} else if (offset || at.mode != Address::LOCAL_VARIABLE || at.slot != (wrapped ? wrapped->slot : index.slot)) {
				return true;
			}
			arrays[base->slot] = storage;
			if (predicate == i) {
				if (kind_of(at.type) != Kind::INT || at.fold.is_valid()) {
					return true;
				}
				i += 3;
				continue;
			}
		} else if (name == "binary_operator") {
			const String symbol = text(op, "operator");
			if (symbol != "+" && symbol != "-" && symbol != "*" && symbol != "&" && symbol != "|" && symbol != "^" &&
					symbol != "==" && symbol != "!=" && symbol != "<" && symbol != ">" && symbol != "<=" && symbol != ">=" &&
					!(symbol == "/" && kind_of(address(op, "target").type) == Kind::FLOAT)) {
				return true;
			}
		} else if (name == "unary_operator") {
			const Kind kind = kind_of(address(op, "operand").type);
			if (text(op, "operator") != "-" || (kind != Kind::INT && kind != Kind::FLOAT)) {
				return true;
			}
		} else if (name == "call_utility") {
			if (!is_pure_number_call(op)) {
				return true;
			}
		} else if (name == "get_named") {
			// A field read in place: a Color's `h` or `v` is a call.
			const Kind source = kind_of(address(op, "source").type);
			if (!packed_vector(source) || plain_field(builtin_type_of(source), StringName(text(op, "name"))).is_empty()) {
				return true;
			}
		} else if (name == "construct") {
			// A number, or a vector or Color from its components.
			const Kind target = kind_of(address(op, "target").type);
			if (!is_scalar(target) && (!packed_vector(target) || component_type(builtin_type_of(target), list(op, "args").size()) == Variant::NIL)) {
				return true;
			}
			for (const IRAddress &arg : list(op, "args")) {
				if (!is_scalar(kind_of(arg.type))) {
					return true;
				}
			}
		} else if (name != "assign" && name != "if" && name != "else") {
			return true;
		}
		for (const IRField &field : op.fields) {
			if (field.kind != IRField::ADDRESS || &field.address == base) {
				continue;
			}
			const IRAddress &a = field.address;
			if ((!is_scalar(kind_of(a.type)) && !packed_vector(kind_of(a.type))) || a.fold.is_valid() || (a.mode != Address::LOCAL_VARIABLE && a.mode != Address::TEMPORARY &&
					a.mode != Address::CONSTANT && a.mode != Address::FUNCTION_PARAMETER)) {
				return true;
			}
			if (a.mode == Address::LOCAL_VARIABLE && strcmp(field.key, "target") == 0) {
				written.insert(a.slot);
			}
		}
	}
	if (end < 0 || arrays.size() > 4 || written.has(index.slot) || (offset && written.has(offset->slot))) {
		return true;
	}

	if (wrapped && (written.has(wrapped->slot) || !arrays.has(period->slot))) {
		return true;
	}
	// Collect unconditional sum = sum + term pairs. Delaying the additions
	// is safe only if nothing else observes or changes this accumulator.
	Vector<int> additions;
	const IRAddress *sum = nullptr;
	int nesting = 0;
	int arithmetic = 0;
	for (int i = body; i + 1 < end; i++) {
		const IROp &op = ops[i];
		const IROp &next = ops[i + 1];
		if (op.op == StringName("if")) {
			nesting++;
		} else if (op.op == StringName("endif")) {
			nesting--;
		}
		if (op.op == StringName("binary_operator")) {
			const String symbol = text(op, "operator");
			if (symbol == "+" || symbol == "-" || symbol == "*") {
				arithmetic++;
			}
		}
		if (nesting || op.op != StringName("binary_operator") || text(op, "operator") != "+" || next.op != StringName("assign")) {
			continue;
		}
		const IRAddress &left = address(op, "left");
		const IRAddress &result = address(op, "target");
		const IRAddress &source = address(next, "source");
		const IRAddress &target = address(next, "target");
		const Kind term = kind_of(address(op, "right").type);
		if (left.mode == Address::LOCAL_VARIABLE && kind_of(left.type) == Kind::FLOAT &&
				target.mode == Address::LOCAL_VARIABLE && target.slot == left.slot && kind_of(target.type) == Kind::FLOAT &&
				result.mode == Address::TEMPORARY && source.mode == Address::TEMPORARY && result.slot == source.slot &&
				kind_of(result.type) == Kind::FLOAT && kind_of(source.type) == Kind::FLOAT &&
				(term == Kind::FLOAT || term == Kind::INT) && (!sum || sum->slot == left.slot)) {
			sum = &left;
			additions.push_back(i);
		}
	}
	// A plain sum or a single product per term already keeps the
	// serial add chain busy. Batching can cost more than it saves.
	if (arithmetic <= 2) {
		sum = nullptr;
	}
	if (sum) {
		int uses = 0;
		for (int i = body; i < end; i++) {
			for (const IRField &field : ops[i].fields) {
				field.for_each_address([&](const IRAddress &a) {
					if (a.mode == Address::LOCAL_VARIABLE && a.slot == sum->slot) {
						uses++;
					}
				});
			}
		}
		if (uses != 2 * additions.size() || additions.size() > 4) {
			sum = nullptr;
		}
	}
	if (!direct && arrays.is_empty() && !sum) {
		return true;
	}
	// The arrays the loop writes, and those it writes at every pass.
	HashSet<uint32_t> any_set;
	HashSet<uint32_t> always_set;
	for (int i = body, depth_of_if = 0; i < end; i++) {
		const StringName name = ops[i].op;
		if (name == StringName("if")) {
			depth_of_if++;
		} else if (name == StringName("endif")) {
			depth_of_if--;
		} else if (name == StringName("set")) {
			const uint32_t slot = address(ops[i], "target").slot;
			any_set.insert(slot);
			if (depth_of_if == 0) {
				always_set.insert(slot);
			}
		}
	}
	const String count = p_control + "count";
	const String bound = p_loop.batch_bound;
	const String more = p_control + "more";
	// Not in batches on the web (gdnc::Project::split_loops): measured
	// 2026-12-20, this code beat the batched scalar loop on the first call
	// too, and in a batch it would run outside the batch's lambda.
	p_loop.split = false;
	line("#ifndef DEBUG_ENABLED");
	line("{");
	depth++;
	String guard = more + scratch_guard;
	if (direct) {
		// The iterator owns a snapshot. No calls or writes to arrays are
		// allowed in this body, so its shared storage stays valid.
		line(vformat("const uint8_t *data = gdnc::packed_data_offset >= 0 ? gdnc::packed_elements<%s>(%sarray) : nullptr;", p_loop.packed_container, p_control));
		line("const uint64_t length = data ? gdnc::cow_size(data) : 0;");
		guard += " && data";
	} else if (wrapped) {
		line(vformat("const int64_t period = gdnc::packed_size<%s>(%s);", packed_class(period->type.builtin_type), read(*period)));
		guard += " && " + count + " >= 0 && period > 0";
	} else {
		line("const int64_t first = " + (offset ? vformat("gdnc::wrap_sub(%s, %s)", count, read(*offset)) : count) + ";");
		line(vformat("const uint64_t length = uint64_t(%s) - uint64_t(%s);", bound, count));
	}
	for (const KeyValue<uint32_t, IRAddress> &entry : arrays) {
		// An array this loop writes at every pass is copied here where a copy
		// shares its elements, as its first write would; one it only reads
		// may go on sharing them. One written in an `if` must hold them alone.
		String use;
		if (always_set.has(entry.key)) {
			use = vformat(wrapped ? ", 0, %s ? uint64_t(period) : 0" : ", first, %s ? length : 0", more);
		} else if (!any_set.has(entry.key)) {
			use = ", gdnc::PackedReads()";
		}
		line(vformat("const gdnc::PackedLoop<%s> span%d(%s%s);", packed_class(entry.value.type.builtin_type), entry.key, read(entry.value), use));
		guard += vformat(wrapped ? " && span%d.contains(0, period)" : " && span%d.contains(first, length)", entry.key);
	}
	line("if (" + guard + ") {");
	depth++;
	if (wrapped) {
		// Split at each wrap so the inner loop only sees unit-stride
		// accesses. Preserve the order of writes and floating-point sums.
		line("int64_t first = " + count + " % period;");
		line("while (" + count + " < " + bound + ") {");
		depth++;
		line(vformat("const int64_t remaining = %s - %s;", bound, count));
		line("const int64_t length = remaining < period - first ? remaining : period - first;");
	}
	const String counter = wrapped ? "int64_t" : "uint64_t";
	if (sum) {
		line("const auto gather = [&](" + counter + " k, double *terms) {");
	} else if (wrapped) {
		line("for (int64_t k = 0; k < length; ++k) {");
	} else {
		line("for (uint64_t k = 0; k < length; ++k) {");
	}
	depth++;
	if (direct) {
		line(vformat("GDNC_PROVED(gdnc::packed_elements<%s>(%sarray) == data && gdnc::cow_size(data) == int64_t(length), \"a packed array unchanged in a loop\");", p_loop.packed_container, p_control));
		line(vformat("gdnc::PackedElement<%s> item;", p_loop.packed_container));
		line("std::memcpy(&item, data + k * sizeof(item), sizeof(item));");
		line(store(index, "item"));
	} else {
		line(read(index) + " = " + count + " + int64_t(k);");
		if (wrapped) {
			line(store(*wrapped, "first + k"));
		}
	}
	int term = 0;
	for (int i = body; i < end; i++) {
		current_op = i;
		if (sum && term < additions.size() && additions[term] == i) {
			line(vformat("terms[%d] = %s;", term++, read(address(ops[i], "right"))));
			i++; // The assignment is part of the ordered fold below.
			continue;
		}
		const IROp &op = ops[i];
		if (i == predicate) {
			const IROp &cmp = ops[i + 1];
			line(vformat("if (int64_t(span%d.load(first + k)) %s %s) {", address(op, "source").slot, text(cmp, "operator"), read(address(cmp, "right"))));
			depth++;
			i += 3;
		} else if (op.op == StringName("get")) {
			line(store(address(op, "target"), vformat("span%d.load(first + k)", address(op, "source").slot)));
		} else if (op.op == StringName("set")) {
			line(vformat("span%d.save(first + k, %s);", address(op, "target").slot, read(address(op, "source"))));
		} else if (!emit_op(op)) {
			return false;
		}
	}
	depth--;
	if (sum) {
		line("};");
		// Only the producer may run in parallel. Keep every addition in
		// source order, including multiple additions per iteration.
		line(counter + " k = 0;");
		line("for (; length - k >= 8; k += 8) {");
		depth++;
		line(vformat("double batch[8][%d];", additions.size()));
		line("for (int lane = 0; lane < 8; ++lane) { gather(k + lane, batch[lane]); }");
		line("for (int lane = 0; lane < 8; ++lane) {");
		depth++;
		for (int j = 0; j < additions.size(); j++) {
			line(vformat("%s += batch[lane][%d];", read(*sum), j));
		}
		depth--;
		line("}");
		depth--;
		line("}");
		line("for (; k < length; ++k) {");
		depth++;
		line(vformat("double tail[%d];", additions.size()));
		line("gather(k, tail);");
		for (int j = 0; j < additions.size(); j++) {
			line(vformat("%s += tail[%d];", read(*sum), j));
		}
		depth--;
	}
	line("}");
	if (wrapped) {
		line(count + " += length;");
		line("first = 0;");
		depth--;
		line("}");
	}
	line(more + " = false;");
	depth--;
	line("}");
	depth--;
	line("}");
	line("#endif");
	current_op = header;
	op_line = ops[header].line;
	return true;
}

// A unit-stride range of independent numeric recurrences:
//
//     for i in range(...):
//         initialise state from i and invariant inputs
//         while predicate(state):
//             advance state
//         consume state
//
// Advance eight states together until any one stops. Finish the remaining
// work and consume each result in source order. Fixed trip counts expose
// independent arithmetic to LLVM's unroller and SLP vectoriser. The normal
// loop handles the tail, and the entire range in a debug build.
bool ScriptEmitter::analyse_parallel_range(ParallelRange &r_plan) const {
	const Vector<IROp> &ops = function->ops;
	const int header = current_op;
	const IRAddress &index = address(ops[header], "variable");
	if (coroutine || index.mode != Address::LOCAL_VARIABLE || kind_of(index.type) != Kind::INT) {
		return false;
	}

	// Only straight-line, non-failing scalar arithmetic in the setup and
	// step. The test may short-circuit. The serial suffix may branch and
	// update accumulators, but cannot affect the next lane's inputs.
	int &test = r_plan.test;
	int &step = r_plan.step;
	int &finish = r_plan.finish;
	int &end = r_plan.end;
	HashMap<uint32_t, IRAddress> &state = r_plan.state;
	state[index.slot] = index;
	HashMap<uint32_t, Kind> local_kinds;
	local_kinds[index.slot] = Kind::INT;
	HashSet<uint32_t> inputs;
	HashSet<uint32_t> scratch;
	bool float_work = false;
	bool integer_branch = false;
	int reduction = -1;
	int branch_depth = 0;
	for (int i = header + 1; i < ops.size() && i - header <= 128; i++) {
		const IROp &op = ops[i];
		const StringName name = op.op;
		if (name == StringName("endfor")) {
			end = i;
			break;
		}
		if (name == StringName("start_block") || name == StringName("end_block")) {
			continue;
		}
		if (name == StringName("start_while_condition") && test < 0) {
			test = i;
			continue;
		}
		if (name == StringName("while") && test >= 0 && step < 0) {
			step = i;
		} else if (name == StringName("endwhile") && step >= 0 && finish < 0) {
			finish = i;
			continue;
		} else if (name == StringName("binary_operator")) {
			const Variant::Operator operation = operator_from_name(text(op, "operator"));
			const Kind kind = kind_of(address(op, "target").type);
			const IRAddress &rhs = address(op, "right");
			const bool safe_divisor = (operation == Variant::OP_DIVIDE || operation == Variant::OP_MODULE) &&
					kind == Kind::INT && kind_of(address(op, "left").type) == Kind::INT && rhs.mode == Address::CONSTANT &&
					rhs.constant.get_type() == Variant::INT && int64_t(rhs.constant) > 0;
			if (!safe_divisor && operation != Variant::OP_ADD && operation != Variant::OP_SUBTRACT && operation != Variant::OP_MULTIPLY &&
					!(operation == Variant::OP_DIVIDE && kind == Kind::FLOAT && test < 0) &&
					!(operation >= Variant::OP_EQUAL && operation <= Variant::OP_GREATER_EQUAL)) {
				return false;
			}
			float_work = float_work || (step >= 0 && finish < 0 && kind == Kind::FLOAT);
		} else if (name == StringName("assign")) {
			if ((test >= 0 && step < 0) || kind_of(address(op, "source").type) != kind_of(address(op, "target").type)) {
				return false;
			}
		} else if (test >= 0 && step < 0 && (name == StringName("and_left_operand") || name == StringName("and_right_operand") || name == StringName("end_and"))) {
			// Pure, non-failing tests can be combined without branching.
		} else if (step >= 0 && finish < 0 && (name == StringName("if") || name == StringName("else") || name == StringName("endif"))) {
			integer_branch = true;
			branch_depth += name == StringName("if") ? 1 : name == StringName("endif") ? -1 : 0;
		} else if (finish < 0 || (name != StringName("if") && name != StringName("else") && name != StringName("endif"))) {
			return false;
		}
		const IRAddress *target = nullptr;
		for (const IRField &field : op.fields) {
			if (field.kind != IRField::ADDRESS) {
				continue;
			}
			const IRAddress &a = field.address;
			if (!is_scalar(kind_of(a.type)) || (a.mode != Address::LOCAL_VARIABLE && a.mode != Address::TEMPORARY &&
					a.mode != Address::FUNCTION_PARAMETER && a.mode != Address::CONSTANT) || a.fold.is_valid()) {
				return false;
			}
			if (a.mode == Address::LOCAL_VARIABLE) {
				if (local_kinds.has(a.slot) && local_kinds[a.slot] != kind_of(a.type)) {
					return false;
				}
				local_kinds[a.slot] = kind_of(a.type);
			}
			if (strcmp(field.key, "target") == 0) {
				if (a.mode != Address::TEMPORARY && (a.mode != Address::LOCAL_VARIABLE || name != StringName("assign"))) {
					return false;
				}
				target = &a;
			} else if (a.mode == Address::LOCAL_VARIABLE && finish < 0 && !state.has(a.slot) && !scratch.has(a.slot)) {
				inputs.insert(a.slot);
			}
		}
		if (target && target->mode == Address::LOCAL_VARIABLE) {
			if (inputs.has(target->slot)) {
				// Integer addition wraps. An isolated counter can therefore
				// be updated in any lane order. Verify both uses below.
				if (step < 0 || finish >= 0 || reduction >= 0 || branch_depth || kind_of(target->type) != Kind::INT) {
					return false;
				}
				const IROp &add = ops[i - 1];
				if (add.op != StringName("binary_operator") || text(add, "operator") != "+" ||
						address(add, "left").mode != Address::LOCAL_VARIABLE || address(add, "left").slot != target->slot ||
						address(add, "right").mode != Address::CONSTANT || kind_of(address(add, "right").type) != Kind::INT ||
						address(add, "target").mode != Address::TEMPORARY || address(op, "source").mode != Address::TEMPORARY ||
						address(add, "target").slot != address(op, "source").slot) {
					return false;
				}
				reduction = i;
				continue;
			}
			if (test < 0) {
				state[target->slot] = *target;
			} else if (finish < 0 && !state.has(target->slot)) {
				scratch.insert(target->slot);
			}
		}
	}
	// Bound stack space and code duplication even for very large scripts.
	if (end < 0 || finish < 0 || (!float_work && !(integer_branch && reduction >= 0)) || (integer_branch && !scratch.is_empty()) || state.size() > 16) {
		return false;
	}
	if (reduction >= 0) {
		const uint32_t slot = address(ops[reduction], "target").slot;
		int uses = 0;
		for (int i = header + 1; i < end; i++) {
			for (const IRField &field : ops[i].fields) {
				field.for_each_address([&](const IRAddress &a) {
					uses += a.mode == Address::LOCAL_VARIABLE && a.slot == slot;
				});
			}
		}
		if (uses != 2) {
			return false;
		}
	}
	// A step-only temporary (e.g. a saved coordinate) can be shared only
	// if nobody can observe its last value when a lane runs zero steps.
	if (!scratch.is_empty()) {
		for (int i = 0; i < ops.size(); i++) {
			if (i > step && i < finish) {
				continue;
			}
			for (const IRField &field : ops[i].fields) {
				bool used = false;
				field.for_each_address([&](const IRAddress &a) {
					used = used || (a.mode == Address::LOCAL_VARIABLE && scratch.has(a.slot));
				});
				if (used) {
					return false;
				}
			}
		}
	}
	return true;
}

bool ScriptEmitter::emit_parallel_range(Loop &p_loop, const String &p_control) {
	ParallelRange plan;
	if (!analyse_parallel_range(plan)) {
		return emit_packed_range(p_loop, p_control);
	}
	const Vector<IROp> &ops = function->ops;
	const int header = current_op;
	const IRAddress &index = address(ops[header], "variable");
	const int test = plan.test;
	const int step = plan.step;
	const int finish = plan.finish;
	const int end = plan.end;
	const HashMap<uint32_t, IRAddress> &state = plan.state;
	const auto emit = [&](int p_begin, int p_end, bool p_parallel_test = false) {
		int conjunctions = 0;
		for (int i = p_begin; i < p_end; i++) {
			current_op = i;
			// Evaluate both sides of a pure conjunction in the grouped
			// test, so the vectoriser sees a mask rather than a branch.
			const IROp &op = ops[i];
			if (p_parallel_test && op.op == StringName("and_left_operand")) {
				line("{");
				depth++;
				line(vformat("bool mask%d = %s;", ++conjunctions, condition(address(op, "operand"))));
			} else if (p_parallel_test && op.op == StringName("and_right_operand")) {
				line(vformat("mask%d &= %s;", conjunctions, condition(address(op, "operand"))));
			} else if (p_parallel_test && op.op == StringName("end_and")) {
				line(store(address(op, "target"), vformat("mask%d", conjunctions--)));
				depth--;
				line("}");
			} else if (!emit_op(op)) {
				return false;
			}
		}
		return true;
	};
	const auto transfer = [&](bool p_load) {
		for (const KeyValue<uint32_t, IRAddress> &entry : state) {
			const String var = read(entry.value);
			const String lane = "batch." + var + "[k]";
			line(p_load ? var + " = " + lane + ";" : lane + " = " + var + ";");
		}
	};
	const String count = p_control + "count";
	const String &bound = p_loop.batch_bound;
	const String more = p_control + "more";
	const String each = "for (int k = 0; k < width; ++k) {";
	const String active = condition(address(ops[step], "condition"));
	p_loop.split = false; // Not in batches, as in emit_packed_range().
	line("#ifndef DEBUG_ENABLED");
	line("constexpr int width = 8;");
	// 'more' proves count < bound. Unsigned distance also works for
	// ranges crossing zero, and the additions cannot exceed bound.
	const String unit = p_loop.range ? p_control + "step == 1 && " : String();
	line("while (" + unit + more + " && uint64_t(" + bound + ") - uint64_t(" + count + ") >= width) {");
	depth++;
	// Contiguous fields let the compiler load adjacent values together.
	line("struct Batch {");
	for (const KeyValue<uint32_t, IRAddress> &entry : state) {
		line(vformat("\t%s %s[width];", cpp_type(kind_of(entry.value.type)), read(entry.value)));
	}
	line("} batch;");
	line(each);
	depth++;
	line(read(index) + " = " + count + " + k;");
	if (!emit(header + 1, test)) {
		return false;
	}
	transfer(false);
	depth--;
	line("}");
	line("for (;;) {");
	depth++;
	line("bool all_active = true;");
	line(each);
	depth++;
	transfer(true);
	if (!emit(test + 1, step, true)) {
		return false;
	}
	line("all_active &= " + active + ";");
	depth--;
	line("}");
	line("if (!all_active) { break; }");
	line(each);
	depth++;
	transfer(true);
	if (!emit(step + 1, finish)) {
		return false;
	}
	transfer(false);
	depth--;
	line("}");
	depth--;
	line("}");
	line(each);
	depth++;
	transfer(true);
	line("for (;;) {");
	depth++;
	if (!emit(test + 1, step)) {
		return false;
	}
	line("if (!" + active + ") { break; }");
	if (!emit(step + 1, finish)) {
		return false;
	}
	depth--;
	line("}");
	if (!emit(finish + 1, end)) {
		return false;
	}
	depth--;
	line("}");
	line(count + " += width;");
	line(more + " = " + count + " < " + bound + ";");
	depth--;
	line("}");
	line("#endif");
	current_op = header;
	op_line = ops[header].line;
	return true;
}

} // namespace gdnc::emitter_internal
