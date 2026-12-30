// GDNCRecordingGenerator: records Godot's GDScript code generation.
//
// GDScriptCompiler turns the analysed syntax tree into calls on a
// GDScriptCodeGenerator ("add a local", "write a binary operator", "write a
// call to this method bind"...). Normally that generator emits bytecode.
// GDNC installs this class instead, through the generator_factory hook
// (compiler/patches/0001-gdscript-codegen-factory.patch).
//
// It is a decorator: every call is forwarded unchanged to a real
// GDScriptByteCodeGenerator, so compilation succeeds exactly as in stock
// Godot. Calls are also recorded into the IR (gdnc_ir.h) of the active
// IRSession. Because every method of the interface is pure virtual, a new
// or changed method in a future Godot release is a compile error here, not a
// silently unrecorded operation (requirements.md §4.4).

#pragma once

#include "gdnc_ir.h"

#include "core/templates/list.h"
#include "core/templates/pair.h"
#include "core/templates/rb_map.h"

#include "modules/gdscript/gdscript_byte_codegen.h"

namespace gdnc {

// Collects the functions recorded while a compile is in progress.
struct IRSession {
	Vector<IRFunction> functions; // In the order their compilation finished.
	// Each finished function's IRFunction::id, by the GDScriptFunction the
	// compiler made of it, so a `lambda` op can name the function it creates
	// (lambdas all share the name "<anonymous lambda>").
	HashMap<const void *, int> function_ids;
	// The constants of each script whose value depends on the machine, by
	// name: how the device computes them (gdnc_fold.h).
	HashMap<const void *, HashMap<StringName, Ref<Fold>>> named_folds;
	// Constants GDNC cannot compute on the device as Godot computed them
	// here, as "path:line: message". The compile fails on the first.
	Vector<String> errors;
};

class GDNCRecordingGenerator : public GDScriptCodeGenerator {
	GDScriptByteCodeGenerator inner;
	IRFunction function;
	int line = 0;
	int statement_begin = 0; // The first op after the most recent write_newline().
	// The variables of the current block, by name, and of those around it:
	// as the bytecode generator's add_stack_identifier() and
	// pop_stack_identifiers() track them for the debugger.
	RBMap<StringName, IRScopeChange> block_variables;
	List<RBMap<StringName, IRScopeChange>> outer_blocks;
	void enter_scope(const StringName &p_name, bool p_is_param, int p_variable);
	// Temporaries in use (slot, type), most recent last, and those popped
	// since the last clear_temporaries() from a slot it clears: a mirror of
	// the bytecode generator's bookkeeping, which decides what it clears.
	Vector<Pair<uint32_t, GDScriptDataType>> used_temporaries;
	Vector<Pair<uint32_t, GDScriptDataType>> temporaries_pending_clear;
	// The constants the compiler added to one constant slot, in order: the
	// bytecode generator gives a constant the slot of an earlier one that
	// compares equal here, which may not on the device (gdnc_fold.h,
	// fold_slot_use()). `unused`: the adds no op has read yet, oldest first,
	// as ops read constants in the order the compiler adds them;
	// `last_used`: the add the slot's last read was of.
	struct SlotConstants {
		Vector<Variant> values; // values[0] is the slot's value here.
		Vector<Ref<Fold>> folds; // How the device computes each, if it depends on the machine.
		Vector<int> unused;
		int last_used = 0;
		bool uniform = true; // All the same on every machine, so which one a read is of cannot matter.
		int read_after = -1; // How many constants had been added when the slot was last read.
		Vector<int> read_now; // The adds read since the statement began.
	};
	static bool reads_agree(const SlotConstants &p_slot, const Vector<int> &p_adds);
	static bool parsed_last(const char *p_op, const String &p_key);
	HashMap<uint32_t, SlotConstants> slots;
	int constants_added = 0;

	// The expression whose folded value the compiler adds next as a
	// constant, from GDScriptCompiler::constant_observer (patch 0004).
	static const GDScriptParser::ExpressionNode *pending_constant;
	void keep_constant(uint32_t p_index, const Variant &p_constant, bool p_read_next);
	void attach_fold(IRAddress &r_address);
	void check_reads(const char *p_op, const Vector<IRField> &p_fields);
	void use_constant_list();
	void uncertain_read();

	void record(const char *p_op, const Vector<IRField> &p_fields = Vector<IRField>(), uint32_t p_method_hash = 0);
	IRAddress ir_address(const Address &p_address) const;
	IRField field(const char *p_key, const Address &p_address) const;
	IRField fields(const char *p_key, const Vector<Address> &p_addresses) const;
	static IRField name_field(const char *p_key, const StringName &p_name);
	static IRField text_field(const char *p_key, const String &p_text);
	static IRField type_field(const char *p_key, const GDScriptDataType &p_type);

public:
	// The session that receives recorded functions, or null when not recording.
	static IRSession *session;

	// Factory for GDScriptCompiler::generator_factory.
	static GDScriptCodeGenerator *create();

	// For GDScriptCompiler::constant_observer and named_constant_observer.
	static void observe_constant(const GDScriptParser::ExpressionNode *p_expression);
	static void observe_named_constant(const GDScript *p_script, const StringName &p_name, const GDScriptParser::Node *p_source);

	uint32_t add_parameter(const StringName &p_name, bool p_is_optional, const GDScriptDataType &p_type) override;
	uint32_t add_local(const StringName &p_name, const GDScriptDataType &p_type) override;
	uint32_t add_local_constant(const StringName &p_name, const Variant &p_constant) override;
	uint32_t add_or_get_constant(const Variant &p_constant) override;
	uint32_t add_or_get_name(const StringName &p_name) override;
	uint32_t add_temporary(const GDScriptDataType &p_type) override;
	void pop_temporary() override;
	void clear_temporaries() override;
	void clear_address(const Address &p_address) override;
	bool is_local_dirty(const Address &p_address) const override;

	void start_parameters() override;
	void end_parameters() override;

	void start_block() override;
	void end_block() override;

	void write_start(GDScript *p_script, const StringName &p_function_name, bool p_static, Variant p_rpc_config, const GDScriptDataType &p_return_type) override;
	GDScriptFunction *write_end() override;

	void set_signature(const String &p_signature) override;
	void set_initial_line(int p_line) override;

	void write_type_adjust(const Address &p_target, Variant::Type p_new_type) override;
	void write_unary_operator(const Address &p_target, Variant::Operator p_operator, const Address &p_left_operand) override;
	void write_binary_operator(const Address &p_target, Variant::Operator p_operator, const Address &p_left_operand, const Address &p_right_operand) override;
	void write_type_test(const Address &p_target, const Address &p_source, const GDScriptDataType &p_type) override;
	void write_and_left_operand(const Address &p_left_operand) override;
	void write_and_right_operand(const Address &p_right_operand) override;
	void write_end_and(const Address &p_target) override;
	void write_or_left_operand(const Address &p_left_operand) override;
	void write_or_right_operand(const Address &p_right_operand) override;
	void write_end_or(const Address &p_target) override;
	void write_start_ternary(const Address &p_target) override;
	void write_ternary_condition(const Address &p_condition) override;
	void write_ternary_true_expr(const Address &p_expr) override;
	void write_ternary_false_expr(const Address &p_expr) override;
	void write_end_ternary() override;
	void write_set(const Address &p_target, const Address &p_index, const Address &p_source) override;
	void write_get(const Address &p_target, const Address &p_index, const Address &p_source) override;
	void write_set_named(const Address &p_target, const StringName &p_name, const Address &p_source) override;
	void write_get_named(const Address &p_target, const StringName &p_name, const Address &p_source) override;
	void write_set_member(const Address &p_value, const StringName &p_name) override;
	void write_get_member(const Address &p_target, const StringName &p_name) override;
	void write_set_static_variable(const Address &p_value, const Address &p_class, int p_index) override;
	void write_get_static_variable(const Address &p_target, const Address &p_class, int p_index) override;
	void write_assign(const Address &p_target, const Address &p_source) override;
	void write_assign_with_conversion(const Address &p_target, const Address &p_source) override;
	void write_assign_null(const Address &p_target) override;
	void write_assign_true(const Address &p_target) override;
	void write_assign_false(const Address &p_target) override;
	void write_assign_default_parameter(const Address &p_dst, const Address &p_src, bool p_use_conversion) override;
	void write_store_global(const Address &p_dst, int p_global_index) override;
	void write_store_named_global(const Address &p_dst, const StringName &p_global) override;
	void write_cast(const Address &p_target, const Address &p_source, const GDScriptDataType &p_type) override;
	void write_call(const Address &p_target, const Address &p_base, const StringName &p_function_name, const Vector<Address> &p_arguments) override;
	void write_super_call(const Address &p_target, const StringName &p_function_name, const Vector<Address> &p_arguments) override;
	void write_call_async(const Address &p_target, const Address &p_base, const StringName &p_function_name, const Vector<Address> &p_arguments) override;
	void write_call_utility(const Address &p_target, const StringName &p_function, const Vector<Address> &p_arguments) override;
	void write_call_gdscript_utility(const Address &p_target, const StringName &p_function, const Vector<Address> &p_arguments) override;
	void write_call_builtin_type(const Address &p_target, const Address &p_base, Variant::Type p_type, const StringName &p_method, const Vector<Address> &p_arguments) override;
	void write_call_builtin_type_static(const Address &p_target, Variant::Type p_type, const StringName &p_method, const Vector<Address> &p_arguments) override;
	void write_call_native_static(const Address &p_target, const StringName &p_class, const StringName &p_method, const Vector<Address> &p_arguments) override;
	void write_call_native_static_validated(const Address &p_target, const MethodBind *p_method, const Vector<Address> &p_arguments) override;
	void write_call_method_bind(const Address &p_target, const Address &p_base, const MethodBind *p_method, const Vector<Address> &p_arguments) override;
	void write_call_method_bind_validated(const Address &p_target, const Address &p_base, const MethodBind *p_method, const Vector<Address> &p_arguments) override;
	void write_call_self(const Address &p_target, const StringName &p_function_name, const Vector<Address> &p_arguments) override;
	void write_call_self_async(const Address &p_target, const StringName &p_function_name, const Vector<Address> &p_arguments) override;
	void write_lambda(const Address &p_target, GDScriptFunction *p_function, const Vector<Address> &p_captures, bool p_use_self) override;
	void write_construct(const Address &p_target, Variant::Type p_type, const Vector<Address> &p_arguments) override;
	void write_construct_array(const Address &p_target, const Vector<Address> &p_arguments) override;
	void write_construct_typed_array(const Address &p_target, const GDScriptDataType &p_element_type, const Vector<Address> &p_arguments) override;
	void write_construct_dictionary(const Address &p_target, const Vector<Address> &p_arguments) override;
	void write_construct_typed_dictionary(const Address &p_target, const GDScriptDataType &p_key_type, const GDScriptDataType &p_value_type, const Vector<Address> &p_arguments) override;
	void write_await(const Address &p_target, const Address &p_operand) override;
	void write_if(const Address &p_condition) override;
	void write_else() override;
	void write_endif() override;
	void write_jump_if_shared(const Address &p_value) override;
	void write_end_jump_if_shared() override;
	void start_for(const GDScriptDataType &p_iterator_type, const GDScriptDataType &p_list_type, bool p_is_range) override;
	void write_for_list_assignment(const Address &p_list) override;
	void write_for_range_assignment(const Address &p_from, const Address &p_to, const Address &p_step) override;
	void write_for(const Address &p_variable, bool p_use_conversion, bool p_is_range) override;
	void write_endfor(bool p_is_range) override;
	void start_while_condition() override;
	void write_while(const Address &p_condition) override;
	void write_endwhile() override;
	void write_break() override;
	void write_continue() override;
	void write_breakpoint() override;
	void write_newline(int p_line) override;
	void write_return(const Address &p_return_value, bool p_use_conversion) override;
	void write_assert(const Address &p_test, const Address &p_message) override;
};

} // namespace gdnc
