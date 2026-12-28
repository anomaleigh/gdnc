// `self.x = v`, `self.x += v` and `self.x[i] = v`, for a variable x of the
// script: Godot's compiler records them as lookups by name on `self`
// (OPCODE_SET_NAMED, OPCODE_GET_NAMED), where `x = v` names the variable, as
// it does for a read of `self.x` too. A lookup costs a trip through the
// engine and keeps a loop from being emitted as one over plain arrays.
//
// The two differ where `self` was freed or given another script since the
// function began, which a lookup finds out, where the variable has a setter
// or getter or converts the value, and in when the variable is read
// (`self.x += f()` reads it before f() runs, `x += f()` after). So a lookup
// becomes what is recorded for `x` only where nothing before it in the
// function runs code of others, and a value read through it is taken from the
// variable where it is used only if nothing in between changes that. The
// lookups left test `self` as they run (ScriptEmitter::emit_own_member()).

#include "gdnc_self_members.h"

#include "gdnc_emitter_internal.h"

#include "core/variant/variant.h"

namespace gdnc {

using Address = GDScriptCodeGenerator::Address;

namespace {

// Whether values of builtin type `p_type` hold no object: storing or
// releasing one runs no code.
bool is_inert(Variant::Type p_type) {
	switch (p_type) {
		case Variant::NIL: // Untyped.
		case Variant::OBJECT:
		case Variant::CALLABLE:
		case Variant::SIGNAL:
		case Variant::DICTIONARY:
		case Variant::ARRAY:
			return false;
		default:
			return true;
	}
}

} // namespace

bool is_inert_type(const GDScriptDataType &p_type) {
	if (p_type.kind != GDScriptDataType::BUILTIN) {
		return false;
	}
	if (p_type.builtin_type == Variant::ARRAY && p_type.has_container_element_type(0)) {
		const GDScriptDataType element = p_type.get_container_element_type(0);
		return element.kind == GDScriptDataType::BUILTIN && is_inert(element.builtin_type);
	}
	return is_inert(p_type.builtin_type);
}

namespace {

bool is_inert(const IRAddress &p_address) {
	if (p_address.mode == Address::NIL) {
		return true;
	}
	return p_address.mode == Address::CONSTANT ? is_inert(p_address.constant.get_type()) : is_inert_type(p_address.type);
}

bool is_temporary(const IRAddress &p_address, uint32_t p_slot) {
	return p_address.mode == Address::TEMPORARY && p_address.slot == p_slot;
}

const IRAddress &operand(const IROp &p_op, const char *p_key) {
	static const IRAddress none;
	const IRField *field = find_field(p_op, p_key);
	return field != nullptr ? field->address : none;
}

// Whether `p_op` may run code other than the function's own: a script's, by
// a call, a setter or an object's release, or an engine method's. An error
// it reports may still reach a script's Logger.
// shortcut: a Logger that frees the very object whose function reports the
// error is not looked for; Godot's release builds report none there.
bool runs_code(const IRClass &p_class, const IROp &p_op) {
	static const HashSet<StringName> PLAIN = [] {
		HashSet<StringName> names;
		for (const char *name : { "start_block", "end_block", "if", "else", "endif", "return", "start_for", "for", "for_list_assignment", "for_range_assignment", "endfor", "break", "continue", "start_while_condition", "while", "endwhile",
					 "start_ternary", "ternary_condition", "ternary_true_expr", "ternary_false_expr", "end_ternary", "and_left_operand", "and_right_operand", "end_and", "or_left_operand", "or_right_operand", "end_or", "jump_if_shared", "end_jump_if_shared",
					 "assign", "assign_with_conversion", "assign_null", "assign_true", "assign_false", "assign_default_parameter", "binary_operator", "unary_operator", "get", "set", "construct", "type_adjust", "clear_temporaries", "clear_address", "call_builtin_type", "call_builtin_type_static" }) {
			names.insert(name);
		}
		return names;
	}();
	const bool named = p_op.op == StringName("get_named") || p_op.op == StringName("set_named");
	const IRMember *own = named ? own_member(p_class, p_op) : nullptr;
	if (p_op.op == StringName("call_utility")) {
		const StringName function = find_field(p_op, "function") != nullptr ? StringName(find_field(p_op, "function")->text) : StringName();
		if (!Variant::has_utility_function(function) || Variant::get_utility_function_type(function) != Variant::UTILITY_FUNC_TYPE_MATH) {
			return true;
		}
	} else if (!named && !PLAIN.has(p_op.op)) {
		return true;
	}
	if (own != nullptr && !is_inert_type(own->type)) {
		return true; // The value it had may hold an object.
	}
	bool inert = true;
	for (const IRField &field : p_op.fields) {
		field.for_each_address([&](const IRAddress &p_address) {
			inert = inert && (is_inert(p_address) || (own != nullptr && p_address.mode == Address::SELF));
		});
	}
	return !inert;
}

// Whether each op of `p_function` runs with `self` as it was when the
// function began: nothing that runs other code comes before it, nor is in a
// loop around it.
Vector<bool> before_other_code(const IRClass &p_class, const IRFunction &p_function) {
	Vector<bool> before;
	Vector<int> loops; // The first op of each loop around the current one.
	bool run = false;
	for (int i = 0; i < p_function.ops.size(); i++) {
		const IROp &op = p_function.ops[i];
		before.push_back(!run);
		if (op.op == StringName("start_for") || op.op == StringName("start_while_condition")) {
			loops.push_back(i);
		}
		if (runs_code(p_class, op)) {
			run = true;
			for (int j = loops.is_empty() ? i : loops[0]; j <= i; j++) {
				before.write[j] = false;
			}
		}
		if ((op.op == StringName("endfor") || op.op == StringName("endwhile")) && !loops.is_empty()) {
			loops.resize(loops.size() - 1);
		}
	}
	return before;
}

IRAddress address_of(const IRMember &p_member) {
	IRAddress address;
	address.mode = Address::MEMBER;
	address.slot = p_member.index;
	address.type = p_member.type;
	return address;
}

bool same_type(const GDScriptDataType &p_a, const GDScriptDataType &p_b) {
	return type_to_text(p_a) == type_to_text(p_b);
}

IRField address_field(const char *p_key, const IRAddress &p_address) {
	IRField field;
	field.key = p_key;
	field.kind = IRField::ADDRESS;
	field.address = p_address;
	return field;
}

// `target = source`, as recorded for a plain variable.
IROp assignment(const IROp &p_op, const IRAddress &p_target, const IRAddress &p_source) {
	IROp assign;
	const bool converts = p_target.type.kind == GDScriptDataType::BUILTIN && p_source.type.kind == GDScriptDataType::BUILTIN && p_target.type.builtin_type != p_source.type.builtin_type;
	assign.op = converts ? "assign_with_conversion" : "assign";
	assign.line = p_op.line;
	assign.fields = { address_field("target", p_target), address_field("source", p_source) };
	return assign;
}

// Whether GDScriptInstance::set() stores `p_value` in `p_member` as an
// assignment to the variable does.
bool assigns_plainly(const IRMember &p_member, const IRAddress &p_value) {
	const auto scalar = [](const GDScriptDataType &p_type) {
		return p_type.kind == GDScriptDataType::BUILTIN && (p_type.builtin_type == Variant::BOOL || p_type.builtin_type == Variant::INT || p_type.builtin_type == Variant::FLOAT);
	};
	if (p_value.mode == Address::SELF) {
		return false;
	}
	if (!p_member.type.has_type() || (scalar(p_member.type) && scalar(p_value.type))) {
		return true;
	}
	return p_member.type.kind == GDScriptDataType::BUILTIN && p_value.type.kind == GDScriptDataType::BUILTIN && same_type(p_member.type, p_value.type);
}

// Uses the variable itself for temporary `p_op` reads it into, up to the
// temporary's last use, and leaves out the read. False, with nothing
// changed, where something in between runs other code or changes the
// variable.
bool use_in_place(const IRClass &p_class, IRFunction &r_function, int p_op, const IRMember &p_member) {
	const uint32_t slot = operand(r_function.ops[p_op], "target").slot;
	const bool shared = p_member.type.builtin_type >= Variant::ARRAY; // A copy has the same elements.
	bool changed = false; // The temporary is, and is yet to be written back.
	int end = p_op + 1;
	for (; end < r_function.ops.size(); end++) {
		const IROp &op = r_function.ops[end];
		const bool in_place = op.op == StringName("set") || op.op == StringName("set_named");
		const bool clears = op.op == StringName("clear_temporaries") || op.op == StringName("clear_address");
		const IRAddress &target = operand(op, "target");
		bool used = false;
		bool reads_variable = false;
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &p_address) {
				used = used || (is_temporary(p_address, slot) && (in_place || clears || &p_address != &target));
				reads_variable = reads_variable || (p_address.mode == Address::MEMBER && p_address.slot == p_member.index);
			});
		}
		if (changed && reads_variable) {
			return false;
		}
		const uint32_t flags = emitter_internal::op_flags(op.op);
		if (clears && used) {
			break;
		}
		if (!(flags & emitter_internal::OP_STRAIGHT) && !clears) {
			if (used || String(op.op).contains("ternary") || String(op.op).contains("operand") || String(op.op).contains("shared") || op.op == StringName("end_and") || op.op == StringName("end_or")) {
				return false; // Within the expression: a branch of it may use the temporary.
			}
			break; // The statement has ended.
		}
		if (op.op == StringName("start_block") || op.op == StringName("end_block")) {
			break;
		}
		if (runs_code(p_class, op)) {
			return false;
		}
		const bool writes_back = op.op == StringName("set_named") && own_member(p_class, op) == &p_member;
		if (writes_back && is_temporary(operand(op, "source"), slot)) {
			changed = false;
			continue;
		}
		if (writes_back || (target.mode == Address::MEMBER && target.slot == p_member.index)) {
			// Changed by the last use, or before a later one?
			for (int later = end + 1; later < r_function.ops.size() && r_function.ops[later].line == op.line; later++) {
				const IROp &other = r_function.ops[later];
				const bool clearing = other.op == StringName("clear_temporaries") || other.op == StringName("clear_address");
				for (const IRField &field : other.fields) {
					bool again = false;
					field.for_each_address([&](const IRAddress &p_address) { again = again || is_temporary(p_address, slot); });
					if (again && !clearing) {
						return false;
					}
				}
			}
			end++;
			break;
		}
		changed = changed || (in_place && is_temporary(target, slot) && !shared);
		if (!in_place && is_temporary(target, slot)) {
			end++; // Another value from here on: what it was made of still reads this one.
			break;
		}
	}
	if (changed) {
		return false;
	}
	const IRAddress variable = address_of(p_member);
	for (int i = p_op + 1; i < end; i++) {
		IROp &op = r_function.ops.write[i];
		const bool in_place = op.op == StringName("set") || op.op == StringName("set_named");
		for (IRField &field : op.fields) {
			if (field.kind == IRField::ADDRESS && is_temporary(field.address, slot) && (in_place || String(field.key) != "target")) {
				field.address = variable;
			}
			for (IRAddress &listed : field.list) {
				if (is_temporary(listed, slot)) {
					listed = variable;
				}
			}
		}
	}
	r_function.ops.remove_at(p_op);
	return true;
}

// Leaves the temporaries nothing writes any more out of what is cleared.
void drop_unused_clears(IRFunction &r_function) {
	HashSet<uint32_t> used;
	const auto clears = [](const IROp &p_op) { return p_op.op == StringName("clear_temporaries"); };
	for (const IROp &op : r_function.ops) {
		for (const IRField &field : op.fields) {
			field.for_each_address([&](const IRAddress &p_address) {
				if (!clears(op) && p_address.mode == Address::TEMPORARY) {
					used.insert(p_address.slot);
				}
			});
		}
	}
	for (int i = r_function.ops.size() - 1; i >= 0; i--) {
		if (!clears(r_function.ops[i])) {
			continue;
		}
		bool left = false;
		for (IRField &field : r_function.ops.write[i].fields) {
			for (int j = field.list.size() - 1; j >= 0; j--) {
				if (field.list[j].mode == Address::TEMPORARY && !used.has(field.list[j].slot)) {
					field.list.remove_at(j);
				}
			}
			left = left || !field.list.is_empty();
		}
		if (!left) {
			r_function.ops.remove_at(i);
		}
	}
}

} // namespace

const IRMember *own_member(const IRClass &p_class, const IROp &p_op) {
	const bool set = p_op.op == StringName("set_named");
	if (operand(p_op, set ? "target" : "source").mode != Address::SELF) {
		return nullptr;
	}
	const StringName name = find_field(p_op, "name")->text;
	for (const IRMember &member : p_class.members) {
		if (member.name == name) {
			return (set ? member.setter : member.getter) == StringName() ? &member : nullptr;
		}
	}
	return nullptr;
}

void use_own_members(Project &p_project) {
	for (IRClass &ir_class : p_project.classes) {
		for (int f = 0; f < ir_class.functions.size(); f++) {
			bool named = false;
			for (const IROp &op : ir_class.functions[f].ops) {
				named = named || ((op.op == StringName("get_named") || op.op == StringName("set_named")) && own_member(ir_class, op) != nullptr);
			}
			// A lambda may run without its object.
			if (!named || emitter_internal::ScriptEmitter::is_lambda(ir_class, f)) {
				continue;
			}
			IRFunction &function = ir_class.functions.write[f];
			Vector<bool> before = before_other_code(ir_class, function);
			bool rewritten = false;
			for (int i = 0; i < function.ops.size(); i++) {
				const IROp op = function.ops[i];
				const bool get = op.op == StringName("get_named");
				if (!before[i] || (!get && op.op != StringName("set_named"))) {
					continue;
				}
				const IRMember *member = own_member(ir_class, op);
				if (member == nullptr) {
					continue;
				}
				if (!get) {
					if (assigns_plainly(*member, operand(op, "source"))) {
						function.ops.write[i] = assignment(op, address_of(*member), operand(op, "source"));
						rewritten = true;
					}
				} else if (same_type(operand(op, "target").type, member->type)) {
					rewritten = true;
					if (is_inert_type(member->type) && operand(op, "target").mode == Address::TEMPORARY && use_in_place(ir_class, function, i, *member)) {
						before.remove_at(i);
						i--;
					} else {
						function.ops.write[i] = assignment(op, operand(op, "target"), address_of(*member));
					}
				}
			}
			if (rewritten) {
				drop_unused_clears(function);
			}
		}
	}
}

} // namespace gdnc
