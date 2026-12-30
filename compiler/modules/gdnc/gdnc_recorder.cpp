// GDNCRecordingGenerator implementation. See gdnc_recorder.h.
//
// Every method follows the same pattern: record the call (if it carries
// meaning for code generation), then forward it unchanged to `inner`. Field
// names follow the parameter names in modules/gdscript/gdscript_codegen.h.

#include "gdnc_recorder.h"

#include "core/object/method_bind.h"
#include "core/templates/hash_set.h"

#include "modules/gdscript/gdscript.h"

namespace gdnc {

IRSession *GDNCRecordingGenerator::session = nullptr;
const GDScriptParser::ExpressionNode *GDNCRecordingGenerator::pending_constant = nullptr;

void GDNCRecordingGenerator::observe_constant(const GDScriptParser::ExpressionNode *p_expression) {
	pending_constant = p_expression;
}

void GDNCRecordingGenerator::observe_named_constant(const GDScript *p_script, const StringName &p_name, const GDScriptParser::Node *p_source) {
	if (session == nullptr) {
		return;
	}
	const Variant *value = p_script->get_constants().getptr(p_name);
	String error;
	const Ref<Fold> fold = value != nullptr ? fold_named_constant(p_name, p_source, *value, error) : Ref<Fold>();
	if (!error.is_empty()) {
		session->errors.push_back(vformat("%s:%d: %s", p_script->get_script_path(), p_source->start_line, error));
	} else if (fold.is_valid()) {
		session->named_folds[p_script][p_name] = fold;
	}
}

GDScriptCodeGenerator *GDNCRecordingGenerator::create() {
	return memnew(GDNCRecordingGenerator);
}

static String flag(bool p_value) {
	return p_value ? "true" : "false";
}

static String method_name(const MethodBind *p_method) {
	return String(p_method->get_instance_class()) + "." + String(p_method->get_name());
}

void GDNCRecordingGenerator::record(const char *p_op, const Vector<IRField> &p_fields, uint32_t p_method_hash) {
	IROp op;
	op.op = p_op;
	op.line = line;
	op.fields = p_fields;
	op.method_hash = p_method_hash;
	check_reads(p_op, op.fields);
	// In the order the compiler parsed the operands (parsed_last()).
	for (int pass = 0; pass < 2; pass++) {
		for (IRField &field : op.fields) {
			if (parsed_last(p_op, field.key) != (pass == 1)) {
				continue;
			}
			if (field.kind == IRField::ADDRESS) {
				attach_fold(field.address);
			}
			for (IRAddress &address : field.list) {
				attach_fold(address);
			}
		}
	}
	function.ops.push_back(op);
}

// Whether GDScriptCompiler parses the operand `p_key` of `p_op` after the
// op's other fields, though it is recorded before them: an assignment's key
// after its value (`d[key] = value`), a call's base after its arguments
// (`base.method(args)`). The others are parsed in the order recorded.
bool GDNCRecordingGenerator::parsed_last(const char *p_op, const String &p_key) {
	return (p_key == "index" && String(p_op) == "set") || p_key == "base";
}

// Stops the build where it is not certain which constant an op's reads of
// a slot holding constants that differ on the device are of: ops read
// constants in the order the compiler adds them, except where it parses an
// operand after one recorded before it (a method call's base, after its
// arguments, an assignment's key after its value: parsed_last()). Certain:
// the op reads every constant added to the slot and not read yet, and reads
// one, or reads them from one list (arguments, elements), or is an op whose
// operands' parse order is known (a binary operator's left operand first; an
// assignment to a key, a call on a value); or it
// reads again the constant the slot's last read was of, its newest, with no
// constant added since (a `match` pattern's value, read for its type, then
// compared).
void GDNCRecordingGenerator::check_reads(const char *p_op, const Vector<IRField> &p_fields) {
	HashMap<uint32_t, int> reads;
	HashMap<uint32_t, int> fields_reading;
	for (const IRField &field : p_fields) {
		HashSet<uint32_t> in_field;
		field.for_each_address([&](const IRAddress &address) {
			const SlotConstants *slot = address.mode == Address::CONSTANT ? slots.getptr(address.slot) : nullptr;
			if (slot != nullptr && !slot->uniform) {
				reads[address.slot]++;
				if (!in_field.has(address.slot)) {
					in_field.insert(address.slot);
					fields_reading[address.slot]++;
				}
			}
		});
	}
	const String op = p_op;
	const bool known_order = op == "binary_operator" || op == "set" || op.begins_with("call");
	for (const KeyValue<uint32_t, int> &read : reads) {
		const SlotConstants &slot = slots[read.key];
		const int unread = slot.unused.size();
		if (unread == 0 ? !(slot.last_used == slot.values.size() - 1 && slot.read_after == constants_added) : (read.value != unread || (read.value > 1 && fields_reading[read.key] > 1 && !known_order))) {
			// Out of order (a `match` pattern's type constants, added before
			// the pattern and read after it), or not all read: certain all
			// the same if every add it may be of reads the same.
			if (unread == 0 || !reads_agree(slot, slot.unused)) {
				uncertain_read();
			}
		}
	}
}

// Whether the adds `p_adds` to `p_slot`, and those read in this statement,
// all read the same on every machine (same_slot_use()).
bool GDNCRecordingGenerator::reads_agree(const SlotConstants &p_slot, const Vector<int> &p_adds) {
	Vector<int> adds = p_adds;
	adds.append_array(p_slot.read_now);
	for (int i = 1; i < adds.size(); i++) {
		if (!same_slot_use(p_slot.folds, p_slot.values, adds[0], adds[i])) {
			return false;
		}
	}
	return true;
}

void GDNCRecordingGenerator::uncertain_read() {
	if (session != nullptr) {
		session->errors.push_back(vformat("%s:%d: a constant GDNC cannot compute on the device: Godot keeps it with another constant equal to it here, which may not be equal on the device, and GDNC cannot tell which of them this line reads. Put one of them in a variable (`var value := ...`) on a line of its own.", function.script_path, line));
	}
}

// Gives a constant operand the Fold of the constant this read is of: the
// oldest add to its slot not read yet, else (an operand read again) the one
// the slot's last read was of.
void GDNCRecordingGenerator::attach_fold(IRAddress &r_address) {
	SlotConstants *slot = r_address.mode == Address::CONSTANT ? slots.getptr(r_address.slot) : nullptr;
	if (slot == nullptr) {
		return;
	}
	if (!slot->unused.is_empty()) {
		slot->last_used = slot->unused[0];
		slot->unused.remove_at(0);
		slot->read_now.push_back(slot->last_used);
	}
	slot->read_after = constants_added;
	r_address.fold = fold_slot_use(slot->folds, slot->values, slot->last_used);
}

IRAddress GDNCRecordingGenerator::ir_address(const Address &p_address) const {
	IRAddress address;
	address.mode = p_address.mode;
	address.slot = p_address.address;
	address.type = p_address.type;
	if (p_address.mode == Address::CONSTANT) {
		const SlotConstants *slot = slots.getptr(p_address.address);
		if (slot != nullptr) {
			address.constant = slot->values[0];
		}
	}
	return address;
}

IRField GDNCRecordingGenerator::field(const char *p_key, const Address &p_address) const {
	IRField field;
	field.key = p_key;
	field.kind = IRField::ADDRESS;
	field.address = ir_address(p_address);
	return field;
}

IRField GDNCRecordingGenerator::fields(const char *p_key, const Vector<Address> &p_addresses) const {
	IRField field;
	field.key = p_key;
	field.kind = IRField::ADDRESS_LIST;
	for (const Address &address : p_addresses) {
		field.list.push_back(ir_address(address));
	}
	return field;
}

IRField GDNCRecordingGenerator::name_field(const char *p_key, const StringName &p_name) {
	IRField field;
	field.key = p_key;
	field.kind = IRField::NAME;
	field.text = p_name;
	return field;
}

IRField GDNCRecordingGenerator::text_field(const char *p_key, const String &p_text) {
	IRField field;
	field.key = p_key;
	field.kind = IRField::TEXT;
	field.text = p_text;
	return field;
}

// A type operand: its text for `gdnc dump`, and the type itself for the emitter.
IRField GDNCRecordingGenerator::type_field(const char *p_key, const GDScriptDataType &p_type) {
	IRField field = text_field(p_key, type_to_text(p_type));
	field.type = p_type;
	return field;
}

// --- Storage ---

void GDNCRecordingGenerator::enter_scope(const StringName &p_name, bool p_is_param, int p_variable) {
	const IRScopeChange change = { line, true, p_is_param, p_variable };
	function.scope_changes.push_back(change);
	block_variables[p_name] = change;
}

uint32_t GDNCRecordingGenerator::add_parameter(const StringName &p_name, bool p_is_optional, const GDScriptDataType &p_type) {
	const uint32_t slot = inner.add_parameter(p_name, p_is_optional, p_type);
	function.params.push_back({ p_name, p_type, slot });
	enter_scope(p_name, true, function.params.size() - 1);
	return slot;
}

uint32_t GDNCRecordingGenerator::add_local(const StringName &p_name, const GDScriptDataType &p_type) {
	const uint32_t index = inner.add_local(p_name, p_type);
	function.locals.push_back({ p_name, p_type, index });
	enter_scope(p_name, false, function.locals.size() - 1);
	return index;
}

uint32_t GDNCRecordingGenerator::add_local_constant(const StringName &p_name, const Variant &p_constant) {
	// Merged like any constant (see add_or_get_constant()).
	const uint32_t index = inner.add_local_constant(p_name, p_constant);
	// Read through its uses, which the analyser reduces to their value, and
	// the compiler adds again.
	keep_constant(index, p_constant, false);
	return index;
}

uint32_t GDNCRecordingGenerator::add_or_get_constant(const Variant &p_constant) {
	const uint32_t index = inner.add_or_get_constant(p_constant);
	// The bytecode generator merges constants that compare equal, -0.0 with
	// 0.0 and any NaN with any other (Variant::hash_compare()), and the slot
	// keeps the first value. Record that value, so compiled code reads what
	// the interpreter reads.
	keep_constant(index, p_constant, true);
	return index;
}

// Records a constant added to slot `p_index` and, if the compiler folded it
// from an expression whose value depends on the machine, how the device
// computes it. `p_read_next`: an op reads it next (see SlotConstants).
void GDNCRecordingGenerator::keep_constant(uint32_t p_index, const Variant &p_constant, bool p_read_next) {
	const GDScriptParser::ExpressionNode *expression = pending_constant;
	pending_constant = nullptr;
	Ref<Fold> fold;
	if (expression != nullptr && session != nullptr) {
		String error;
		fold = fold_expression(expression, error);
		if (!error.is_empty()) {
			session->errors.push_back(vformat("%s:%d: %s", function.script_path, expression->start_line, error));
		}
	}
	constants_added++;
	SlotConstants &slot = slots[p_index];
	if (p_read_next) {
		slot.unused.push_back(slot.values.size());
	}
	slot.values.push_back(p_constant);
	slot.folds.push_back(fold);
	slot.uniform = slot.uniform && same_constant(slot.folds, slot.values, 0, slot.values.size() - 1);
}

// Names and dirtiness are bytecode bookkeeping with no meaning of their own
// for code generation, so they are forwarded without recording.
uint32_t GDNCRecordingGenerator::add_or_get_name(const StringName &p_name) {
	return inner.add_or_get_name(p_name);
}

// Temporaries are tracked only to record which ones clear_temporaries()
// releases, as GDScriptByteCodeGenerator does: at the end of each statement,
// temporaries that may hold an object are cleared, so that RefCounted
// objects are not kept alive by the stack.

// Whether the bytecode generator puts a temporary of `p_type` in a slot of
// its untyped pool, the slots it clears (add_temporary(), pop_temporary()):
// by the slot, not the type, so a Dictionary[int, int] or a packed array,
// which hold no object, are cleared too. Left alone they show in a release
// build, where a failed read keeps what its temporary held.
static bool in_cleared_slot(const GDScriptDataType &p_type) {
	return p_type.kind != GDScriptDataType::BUILTIN || p_type.builtin_type == Variant::NIL || p_type.builtin_type == Variant::OBJECT || p_type.builtin_type >= Variant::DICTIONARY;
}
static_assert(Variant::DICTIONARY == Variant::SIGNAL + 1 && Variant::ARRAY == Variant::DICTIONARY + 1 && Variant::PACKED_BYTE_ARRAY == Variant::ARRAY + 1 && Variant::VARIANT_MAX == Variant::PACKED_VECTOR4_ARRAY + 1);

uint32_t GDNCRecordingGenerator::add_temporary(const GDScriptDataType &p_type) {
	const uint32_t slot = inner.add_temporary(p_type);
	used_temporaries.push_back({ slot, p_type });
	return slot;
}

void GDNCRecordingGenerator::pop_temporary() {
	if (!used_temporaries.is_empty()) {
		const Pair<uint32_t, GDScriptDataType> temporary = used_temporaries[used_temporaries.size() - 1];
		used_temporaries.resize(used_temporaries.size() - 1);
		bool pending = false;
		for (Pair<uint32_t, GDScriptDataType> &E : temporaries_pending_clear) {
			if (E.first == temporary.first) {
				pending = true;
				// Used twice in the statement: the emitter asks the type
				// whether clearing may free an object, whichever use put it there.
				if (!E.second.can_contain_object()) {
					E.second = temporary.second;
				}
			}
		}
		if (in_cleared_slot(temporary.second) && !pending) {
			temporaries_pending_clear.push_back(temporary);
		}
	}
	inner.pop_temporary();
}

void GDNCRecordingGenerator::clear_temporaries() {
	if (!temporaries_pending_clear.is_empty()) {
		IRField addresses;
		addresses.key = "addresses";
		addresses.kind = IRField::ADDRESS_LIST;
		for (const Pair<uint32_t, GDScriptDataType> &E : temporaries_pending_clear) {
			IRAddress address;
			address.mode = Address::TEMPORARY;
			address.slot = E.first;
			address.type = E.second;
			addresses.list.push_back(address);
		}
		record("clear_temporaries", { addresses });
		temporaries_pending_clear.clear();
	}
	// A statement's end: any constant still unread was added for no read.
	for (KeyValue<uint32_t, SlotConstants> &slot : slots) {
		if (!slot.value.uniform && !slot.value.unused.is_empty() && !reads_agree(slot.value, slot.value.unused)) {
			uncertain_read(); // Read later, or never: the reads before may have been of it.
		}
		slot.value.unused.clear();
		slot.value.read_now.clear();
	}
	inner.clear_temporaries();
}

bool GDNCRecordingGenerator::is_local_dirty(const Address &p_address) const {
	return inner.is_local_dirty(p_address);
}

// Recorded: clearing a local releases its value (and any reference it holds).
void GDNCRecordingGenerator::clear_address(const Address &p_address) {
	record("clear_address", { field("address", p_address) });
	inner.clear_address(p_address);
}

// --- Structure ---

void GDNCRecordingGenerator::start_parameters() {
	inner.start_parameters();
}

void GDNCRecordingGenerator::end_parameters() {
	inner.end_parameters();
}

void GDNCRecordingGenerator::start_block() {
	record("start_block");
	outer_blocks.push_back(block_variables);
	block_variables.clear();
	inner.start_block();
}

void GDNCRecordingGenerator::end_block() {
	record("end_block");
	for (const KeyValue<StringName, IRScopeChange> &E : block_variables) {
		IRScopeChange change = E.value;
		change.line = line;
		change.added = false;
		function.scope_changes.push_back(change);
	}
	block_variables = outer_blocks.back()->get();
	outer_blocks.pop_back();
	inner.end_block();
}

void GDNCRecordingGenerator::write_start(GDScript *p_script, const StringName &p_function_name, bool p_static, Variant p_rpc_config, const GDScriptDataType &p_return_type) {
	function.script_path = p_script->get_script_path();
	function.class_name = p_script->get_fully_qualified_name();
	function.name = p_function_name;
	function.is_static = p_static;
	function.return_type = p_return_type;
	inner.write_start(p_script, p_function_name, p_static, p_rpc_config, p_return_type);
}

GDScriptFunction *GDNCRecordingGenerator::write_end() {
	GDScriptFunction *result = inner.write_end();
	if (session != nullptr) {
		function.id = session->functions.size();
		session->function_ids[result] = function.id;
		session->functions.push_back(function);
	}
	return result;
}

void GDNCRecordingGenerator::set_signature(const String &p_signature) {
	inner.set_signature(p_signature);
}

void GDNCRecordingGenerator::set_initial_line(int p_line) {
	line = p_line;
	function.initial_line = p_line; // Set just before write_end(); ops recorded before the first newline have line 0.
	inner.set_initial_line(p_line);
}

void GDNCRecordingGenerator::write_newline(int p_line) {
	line = p_line;
	statement_begin = function.ops.size();
	inner.write_newline(p_line);
}

// --- Operators and tests ---

void GDNCRecordingGenerator::write_type_adjust(const Address &p_target, Variant::Type p_new_type) {
	record("type_adjust", { field("target", p_target), text_field("type", Variant::get_type_name(p_new_type)) });
	inner.write_type_adjust(p_target, p_new_type);
}

void GDNCRecordingGenerator::write_unary_operator(const Address &p_target, Variant::Operator p_operator, const Address &p_left_operand) {
	record("unary_operator", { field("target", p_target), text_field("operator", Variant::get_operator_name(p_operator)), field("operand", p_left_operand) });
	inner.write_unary_operator(p_target, p_operator, p_left_operand);
}

// `x in ["a", "b"]`: the interpreter makes the Array on every run and only
// `in` reads it, so a list of constants is one constant Array instead, as
// `x in NAMES` reads. Only values, which nothing can change or tell apart
// from another equal one; none whose value the device computes (a fold).
void GDNCRecordingGenerator::use_constant_list() {
	const int last = function.ops.size() - 1;
	if (last < 1 || function.ops[last - 1].op != StringName("construct_array")) {
		return;
	}
	const IROp &list = function.ops[last - 1];
	IRAddress right = function.ops[last].fields[3].address;
	const IRAddress &made = list.fields[0].address;
	if (right.mode != Address::TEMPORARY || made.mode != right.mode || made.slot != right.slot) {
		return;
	}
	Array values;
	for (const IRAddress &element : list.fields[1].list) {
		const Variant::Type type = element.constant.get_type();
		if (element.mode != Address::CONSTANT || element.fold.is_valid() || (type != Variant::BOOL && type != Variant::INT && type != Variant::FLOAT && type != Variant::STRING && type != Variant::STRING_NAME)) {
			return;
		}
		values.push_back(element.constant);
	}
	if (values.is_empty()) {
		return;
	}
	values.make_read_only();
	right.mode = Address::CONSTANT;
	right.slot = UINT32_MAX; // None of the interpreter's.
	right.constant = values;
	function.ops.write[last].fields.write[3].address = right;
	function.ops.remove_at(last - 1);
}

void GDNCRecordingGenerator::write_binary_operator(const Address &p_target, Variant::Operator p_operator, const Address &p_left_operand, const Address &p_right_operand) {
	record("binary_operator", { field("target", p_target), text_field("operator", Variant::get_operator_name(p_operator)), field("left", p_left_operand), field("right", p_right_operand) });
	if (p_operator == Variant::OP_IN) {
		use_constant_list();
	}
	inner.write_binary_operator(p_target, p_operator, p_left_operand, p_right_operand);
}

void GDNCRecordingGenerator::write_type_test(const Address &p_target, const Address &p_source, const GDScriptDataType &p_type) {
	record("type_test", { field("target", p_target), field("source", p_source), type_field("type", p_type) });
	inner.write_type_test(p_target, p_source, p_type);
}

void GDNCRecordingGenerator::write_and_left_operand(const Address &p_left_operand) {
	record("and_left_operand", { field("operand", p_left_operand) });
	inner.write_and_left_operand(p_left_operand);
}

void GDNCRecordingGenerator::write_and_right_operand(const Address &p_right_operand) {
	record("and_right_operand", { field("operand", p_right_operand) });
	inner.write_and_right_operand(p_right_operand);
}

void GDNCRecordingGenerator::write_end_and(const Address &p_target) {
	record("end_and", { field("target", p_target) });
	inner.write_end_and(p_target);
}

void GDNCRecordingGenerator::write_or_left_operand(const Address &p_left_operand) {
	record("or_left_operand", { field("operand", p_left_operand) });
	inner.write_or_left_operand(p_left_operand);
}

void GDNCRecordingGenerator::write_or_right_operand(const Address &p_right_operand) {
	record("or_right_operand", { field("operand", p_right_operand) });
	inner.write_or_right_operand(p_right_operand);
}

void GDNCRecordingGenerator::write_end_or(const Address &p_target) {
	record("end_or", { field("target", p_target) });
	inner.write_end_or(p_target);
}

void GDNCRecordingGenerator::write_start_ternary(const Address &p_target) {
	record("start_ternary", { field("target", p_target) });
	inner.write_start_ternary(p_target);
}

void GDNCRecordingGenerator::write_ternary_condition(const Address &p_condition) {
	record("ternary_condition", { field("condition", p_condition) });
	inner.write_ternary_condition(p_condition);
}

void GDNCRecordingGenerator::write_ternary_true_expr(const Address &p_expr) {
	record("ternary_true_expr", { field("value", p_expr) });
	inner.write_ternary_true_expr(p_expr);
}

void GDNCRecordingGenerator::write_ternary_false_expr(const Address &p_expr) {
	record("ternary_false_expr", { field("value", p_expr) });
	inner.write_ternary_false_expr(p_expr);
}

void GDNCRecordingGenerator::write_end_ternary() {
	record("end_ternary");
	inner.write_end_ternary();
}

// --- Access ---

void GDNCRecordingGenerator::write_set(const Address &p_target, const Address &p_index, const Address &p_source) {
	record("set", { field("target", p_target), field("index", p_index), field("source", p_source) });
	inner.write_set(p_target, p_index, p_source);
}

void GDNCRecordingGenerator::write_get(const Address &p_target, const Address &p_index, const Address &p_source) {
	record("get", { field("target", p_target), field("index", p_index), field("source", p_source) });
	inner.write_get(p_target, p_index, p_source);
}

void GDNCRecordingGenerator::write_set_named(const Address &p_target, const StringName &p_name, const Address &p_source) {
	record("set_named", { field("target", p_target), name_field("name", p_name), field("source", p_source) });
	inner.write_set_named(p_target, p_name, p_source);
}

void GDNCRecordingGenerator::write_get_named(const Address &p_target, const StringName &p_name, const Address &p_source) {
	record("get_named", { field("target", p_target), name_field("name", p_name), field("source", p_source) });
	inner.write_get_named(p_target, p_name, p_source);
}

void GDNCRecordingGenerator::write_set_member(const Address &p_value, const StringName &p_name) {
	record("set_member", { name_field("name", p_name), field("value", p_value) });
	inner.write_set_member(p_value, p_name);
}

void GDNCRecordingGenerator::write_get_member(const Address &p_target, const StringName &p_name) {
	record("get_member", { field("target", p_target), name_field("name", p_name) });
	inner.write_get_member(p_target, p_name);
}

void GDNCRecordingGenerator::write_set_static_variable(const Address &p_value, const Address &p_class, int p_index) {
	record("set_static_variable", { field("class", p_class), text_field("index", itos(p_index)), field("value", p_value) });
	inner.write_set_static_variable(p_value, p_class, p_index);
}

void GDNCRecordingGenerator::write_get_static_variable(const Address &p_target, const Address &p_class, int p_index) {
	record("get_static_variable", { field("target", p_target), field("class", p_class), text_field("index", itos(p_index)) });
	inner.write_get_static_variable(p_target, p_class, p_index);
}

// --- Assignment ---

void GDNCRecordingGenerator::write_assign(const Address &p_target, const Address &p_source) {
	record("assign", { field("target", p_target), field("source", p_source) });
	inner.write_assign(p_target, p_source);
}

void GDNCRecordingGenerator::write_assign_with_conversion(const Address &p_target, const Address &p_source) {
	record("assign_with_conversion", { field("target", p_target), field("source", p_source) });
	inner.write_assign_with_conversion(p_target, p_source);
}

void GDNCRecordingGenerator::write_assign_null(const Address &p_target) {
	record("assign_null", { field("target", p_target) });
	inner.write_assign_null(p_target);
}

void GDNCRecordingGenerator::write_assign_true(const Address &p_target) {
	record("assign_true", { field("target", p_target) });
	inner.write_assign_true(p_target);
}

void GDNCRecordingGenerator::write_assign_false(const Address &p_target) {
	record("assign_false", { field("target", p_target) });
	inner.write_assign_false(p_target);
}

void GDNCRecordingGenerator::write_assign_default_parameter(const Address &p_dst, const Address &p_src, bool p_use_conversion) {
	record("assign_default_parameter", { field("target", p_dst), field("source", p_src), text_field("conversion", flag(p_use_conversion)) });
	inner.write_assign_default_parameter(p_dst, p_src, p_use_conversion);
}

void GDNCRecordingGenerator::write_store_global(const Address &p_dst, int p_global_index) {
	record("store_global", { field("target", p_dst), text_field("global", itos(p_global_index)) });
	inner.write_store_global(p_dst, p_global_index);
}

void GDNCRecordingGenerator::write_store_named_global(const Address &p_dst, const StringName &p_global) {
	record("store_named_global", { field("target", p_dst), name_field("global", p_global) });
	inner.write_store_named_global(p_dst, p_global);
}

void GDNCRecordingGenerator::write_cast(const Address &p_target, const Address &p_source, const GDScriptDataType &p_type) {
	record("cast", { field("target", p_target), field("source", p_source), type_field("type", p_type) });
	inner.write_cast(p_target, p_source, p_type);
}

// --- Calls ---

void GDNCRecordingGenerator::write_call(const Address &p_target, const Address &p_base, const StringName &p_function_name, const Vector<Address> &p_arguments) {
	record("call", { field("target", p_target), field("base", p_base), name_field("function", p_function_name), fields("args", p_arguments) });
	inner.write_call(p_target, p_base, p_function_name, p_arguments);
}

void GDNCRecordingGenerator::write_super_call(const Address &p_target, const StringName &p_function_name, const Vector<Address> &p_arguments) {
	record("super_call", { field("target", p_target), name_field("function", p_function_name), fields("args", p_arguments) });
	inner.write_super_call(p_target, p_function_name, p_arguments);
}

void GDNCRecordingGenerator::write_call_async(const Address &p_target, const Address &p_base, const StringName &p_function_name, const Vector<Address> &p_arguments) {
	record("call_async", { field("target", p_target), field("base", p_base), name_field("function", p_function_name), fields("args", p_arguments) });
	inner.write_call_async(p_target, p_base, p_function_name, p_arguments);
}

void GDNCRecordingGenerator::write_call_utility(const Address &p_target, const StringName &p_function, const Vector<Address> &p_arguments) {
	record("call_utility", { field("target", p_target), name_field("function", p_function), fields("args", p_arguments) });
	inner.write_call_utility(p_target, p_function, p_arguments);
}

void GDNCRecordingGenerator::write_call_gdscript_utility(const Address &p_target, const StringName &p_function, const Vector<Address> &p_arguments) {
	record("call_gdscript_utility", { field("target", p_target), name_field("function", p_function), fields("args", p_arguments) });
	inner.write_call_gdscript_utility(p_target, p_function, p_arguments);
}

void GDNCRecordingGenerator::write_call_builtin_type(const Address &p_target, const Address &p_base, Variant::Type p_type, const StringName &p_method, const Vector<Address> &p_arguments) {
	record("call_builtin_type", { field("target", p_target), field("base", p_base), text_field("type", Variant::get_type_name(p_type)), name_field("method", p_method), fields("args", p_arguments) });
	inner.write_call_builtin_type(p_target, p_base, p_type, p_method, p_arguments);
}

void GDNCRecordingGenerator::write_call_builtin_type_static(const Address &p_target, Variant::Type p_type, const StringName &p_method, const Vector<Address> &p_arguments) {
	record("call_builtin_type_static", { field("target", p_target), text_field("type", Variant::get_type_name(p_type)), name_field("method", p_method), fields("args", p_arguments) });
	inner.write_call_builtin_type_static(p_target, p_type, p_method, p_arguments);
}

void GDNCRecordingGenerator::write_call_native_static(const Address &p_target, const StringName &p_class, const StringName &p_method, const Vector<Address> &p_arguments) {
	record("call_native_static", { field("target", p_target), text_field("method", String(p_class) + "." + String(p_method)), fields("args", p_arguments) });
	inner.write_call_native_static(p_target, p_class, p_method, p_arguments);
}

void GDNCRecordingGenerator::write_call_native_static_validated(const Address &p_target, const MethodBind *p_method, const Vector<Address> &p_arguments) {
	record("call_native_static_validated", { field("target", p_target), text_field("method", method_name(p_method)), fields("args", p_arguments) }, p_method->get_hash());
	inner.write_call_native_static_validated(p_target, p_method, p_arguments);
}

void GDNCRecordingGenerator::write_call_method_bind(const Address &p_target, const Address &p_base, const MethodBind *p_method, const Vector<Address> &p_arguments) {
	record("call_method_bind", { field("target", p_target), field("base", p_base), text_field("method", method_name(p_method)), fields("args", p_arguments) }, p_method->get_hash());
	inner.write_call_method_bind(p_target, p_base, p_method, p_arguments);
}

void GDNCRecordingGenerator::write_call_method_bind_validated(const Address &p_target, const Address &p_base, const MethodBind *p_method, const Vector<Address> &p_arguments) {
	record("call_method_bind_validated", { field("target", p_target), field("base", p_base), text_field("method", method_name(p_method)), fields("args", p_arguments) }, p_method->get_hash());
	inner.write_call_method_bind_validated(p_target, p_base, p_method, p_arguments);
}

void GDNCRecordingGenerator::write_call_self(const Address &p_target, const StringName &p_function_name, const Vector<Address> &p_arguments) {
	record("call_self", { field("target", p_target), name_field("function", p_function_name), fields("args", p_arguments) });
	inner.write_call_self(p_target, p_function_name, p_arguments);
}

void GDNCRecordingGenerator::write_call_self_async(const Address &p_target, const StringName &p_function_name, const Vector<Address> &p_arguments) {
	record("call_self_async", { field("target", p_target), name_field("function", p_function_name), fields("args", p_arguments) });
	inner.write_call_self_async(p_target, p_function_name, p_arguments);
}

void GDNCRecordingGenerator::write_lambda(const Address &p_target, GDScriptFunction *p_function, const Vector<Address> &p_captures, bool p_use_self) {
	// The lambda's function finished compiling before this op is written.
	const int *id = session != nullptr ? session->function_ids.getptr(p_function) : nullptr;
	record("lambda", { field("target", p_target), name_field("function", p_function->get_name()), text_field("function_id", itos(id != nullptr ? *id : -1)), fields("captures", p_captures), text_field("use_self", flag(p_use_self)) });
	inner.write_lambda(p_target, p_function, p_captures, p_use_self);
}

// --- Construction ---

void GDNCRecordingGenerator::write_construct(const Address &p_target, Variant::Type p_type, const Vector<Address> &p_arguments) {
	record("construct", { field("target", p_target), text_field("type", Variant::get_type_name(p_type)), fields("args", p_arguments) });
	inner.write_construct(p_target, p_type, p_arguments);
}

void GDNCRecordingGenerator::write_construct_array(const Address &p_target, const Vector<Address> &p_arguments) {
	record("construct_array", { field("target", p_target), fields("args", p_arguments) });
	inner.write_construct_array(p_target, p_arguments);
}

void GDNCRecordingGenerator::write_construct_typed_array(const Address &p_target, const GDScriptDataType &p_element_type, const Vector<Address> &p_arguments) {
	record("construct_typed_array", { field("target", p_target), type_field("element", p_element_type), fields("args", p_arguments) });
	inner.write_construct_typed_array(p_target, p_element_type, p_arguments);
}

void GDNCRecordingGenerator::write_construct_dictionary(const Address &p_target, const Vector<Address> &p_arguments) {
	record("construct_dictionary", { field("target", p_target), fields("args", p_arguments) });
	inner.write_construct_dictionary(p_target, p_arguments);
}

void GDNCRecordingGenerator::write_construct_typed_dictionary(const Address &p_target, const GDScriptDataType &p_key_type, const GDScriptDataType &p_value_type, const Vector<Address> &p_arguments) {
	record("construct_typed_dictionary", { field("target", p_target), type_field("key", p_key_type), type_field("value", p_value_type), fields("args", p_arguments) });
	inner.write_construct_typed_dictionary(p_target, p_key_type, p_value_type, p_arguments);
}

void GDNCRecordingGenerator::write_await(const Address &p_target, const Address &p_operand) {
	record("await", { field("target", p_target), field("operand", p_operand) });
	inner.write_await(p_target, p_operand);
}

// --- Control flow ---

void GDNCRecordingGenerator::write_if(const Address &p_condition) {
	record("if", { field("condition", p_condition) });
	inner.write_if(p_condition);
}

void GDNCRecordingGenerator::write_else() {
	record("else");
	inner.write_else();
}

void GDNCRecordingGenerator::write_endif() {
	record("endif");
	inner.write_endif();
}

void GDNCRecordingGenerator::write_jump_if_shared(const Address &p_value) {
	record("jump_if_shared", { field("value", p_value) });
	inner.write_jump_if_shared(p_value);
}

void GDNCRecordingGenerator::write_end_jump_if_shared() {
	record("end_jump_if_shared");
	inner.write_end_jump_if_shared();
}

void GDNCRecordingGenerator::start_for(const GDScriptDataType &p_iterator_type, const GDScriptDataType &p_list_type, bool p_is_range) {
	record("start_for", { type_field("iterator", p_iterator_type), type_field("list", p_list_type), text_field("range", flag(p_is_range)) });
	inner.start_for(p_iterator_type, p_list_type, p_is_range);
}

void GDNCRecordingGenerator::write_for_list_assignment(const Address &p_list) {
	record("for_list_assignment", { field("list", p_list) });
	inner.write_for_list_assignment(p_list);
}

void GDNCRecordingGenerator::write_for_range_assignment(const Address &p_from, const Address &p_to, const Address &p_step) {
	record("for_range_assignment", { field("from", p_from), field("to", p_to), field("step", p_step) });
	inner.write_for_range_assignment(p_from, p_to, p_step);
}

void GDNCRecordingGenerator::write_for(const Address &p_variable, bool p_use_conversion, bool p_is_range) {
	record("for", { field("variable", p_variable), text_field("conversion", flag(p_use_conversion)), text_field("range", flag(p_is_range)) });
	inner.write_for(p_variable, p_use_conversion, p_is_range);
}

void GDNCRecordingGenerator::write_endfor(bool p_is_range) {
	record("endfor", { text_field("range", flag(p_is_range)) });
	inner.write_endfor(p_is_range);
}

void GDNCRecordingGenerator::start_while_condition() {
	record("start_while_condition");
	inner.start_while_condition();
}

void GDNCRecordingGenerator::write_while(const Address &p_condition) {
	record("while", { field("condition", p_condition) });
	inner.write_while(p_condition);
}

void GDNCRecordingGenerator::write_endwhile() {
	record("endwhile");
	inner.write_endwhile();
}

void GDNCRecordingGenerator::write_break() {
	record("break");
	inner.write_break();
}

void GDNCRecordingGenerator::write_continue() {
	record("continue");
	inner.write_continue();
}

void GDNCRecordingGenerator::write_breakpoint() {
	record("breakpoint");
	inner.write_breakpoint();
}

void GDNCRecordingGenerator::write_return(const Address &p_return_value, bool p_use_conversion) {
	record("return", { field("value", p_return_value), text_field("conversion", flag(p_use_conversion)) });
	inner.write_return(p_return_value, p_use_conversion);
}

void GDNCRecordingGenerator::write_assert(const Address &p_test, const Address &p_message) {
	record("assert", { field("test", p_test), field("message", p_message) });
	// A release template's GDScript compiles nothing of the statement, so its
	// condition and message do not run there: an `if` on the build around them.
	IRField condition;
	condition.key = "condition";
	condition.kind = IRField::ADDRESS;
	condition.address.mode = Address::CONSTANT;
	condition.address.constant = true;
	condition.address.type.kind = GDScriptDataType::BUILTIN;
	condition.address.type.builtin_type = Variant::BOOL;
	IROp begin;
	begin.op = "if";
	begin.line = line;
	begin.fields = { condition, text_field("debug_only", flag(true)) };
	function.ops.insert(statement_begin, begin);
	record("endif", { text_field("debug_only", flag(true)) });
	inner.write_assert(p_test, p_message);
}

} // namespace gdnc
