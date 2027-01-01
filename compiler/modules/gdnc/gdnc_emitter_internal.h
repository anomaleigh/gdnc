// Internal to the emitter: ScriptEmitter, which turns one script's IR into
// C++, and the helpers its files share. The emitter is split by job:
// gdnc_emitter.cpp (the helpers, results and assignments, the ops, the
// functions and the class itself), gdnc_emitter_values.cpp (constants,
// names, scripts and variables), gdnc_emitter_operators.cpp (operators,
// builtin values and construction), gdnc_emitter_calls.cpp,
// gdnc_emitter_members.cpp (members, properties and signals) and
// gdnc_emitter_flow.cpp (control flow, containers and indexing). Only
// those files include this header.

#pragma once

#include "gdnc_emitter.h"

#include "core/config/engine.h"
#include "core/io/marshalls.h"
#include "core/io/resource.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/object/method_bind.h"
#include "core/templates/rb_map.h"

#include "modules/gdscript/gdscript.h"
#include "modules/gdscript/gdscript_utility_functions.h"

#include <cstdio>
#include <functional>

namespace gdnc::emitter_internal {

using Address = GDScriptCodeGenerator::Address;

// How a value is stored in generated C++.
//
// int, float and bool are C++ scalars. The fixed-size math types (Vector2,
// Color, Transform3D...) are godot-cpp values, whose methods, operators and
// members are called through the engine's own function pointers, so their
// results are the engine's. Everything else is a godot::Variant (§6.1).
enum class Kind {
	INT, // int64_t
	FLOAT, // double
	BOOL, // bool
	VARIANT, // godot::Variant
	// VALUE + t: a godot-cpp value of the builtin type t (value_kind()).
	VALUE = 100,
};

// Shared helpers, defined in gdnc_emitter.cpp.
bool is_trivial_type(Variant::Type p_type);
Kind value_kind(Variant::Type p_type);
bool is_value(Kind p_kind);
bool is_scalar(Kind p_kind);
bool is_native(Kind p_kind);
Variant::Type builtin_type_of(Kind p_kind);
Kind kind_of(const GDScriptDataType &p_type);
Kind kind_of_builtin(Variant::Type p_type);
String cpp_type(Kind p_kind);
String kind_suffix(Kind p_kind);
String zero_value(Kind p_kind);
const char *packed_class(Variant::Type p_type, bool *r_numbers = nullptr);
// A null constant, read in place (gdnc::nil_variant): godot-cpp's Variant()
// is one engine call to build and another to destroy.
inline const char *const NIL_CONSTANT = "gdnc::nil_variant.get()";
// Whether `p_value` is a nil expression (Variant() or NIL_CONSTANT), which
// a store into a Variant makes a clear().
bool is_nil_value(const String &p_value);
String variant_type_enum(Kind p_kind);
extern const char *const OPERATOR_ENUMS[Variant::OP_MAX];
Variant::Operator operator_from_name(const String &p_name);
String c_string(const String &p_text);
String godot_cpp_identifier(const String &p_name);
bool is_typed_container(const GDScriptDataType &p_type);
String type_enum(Variant::Type p_type);

// What the emitter's analyses know of each op (IROp::op), in one table
// (op_flags() in gdnc_emitter.cpp); an op not in it has none.
enum OpFlag : uint32_t {
	OP_WRITES = 1 << 0, // Writes its target (dead_from()).
	OP_STRAIGHT = 1 << 1, // Straight-line code: no control flow, no resume point (track_nil_temporaries()).
	OP_VALUE = 1 << 2, // Runs no control flow of its own between a value and its use (is_straight_line()).
	OP_OPENS = 1 << 3, // Opens a structure that an OP_CLOSES op closes (dead_from()).
	OP_CLOSES = 1 << 4,
	OP_INSIDE = 1 << 5, // Runs nothing outside the function (line_leaves_function()).
	OP_PLAIN = 1 << 6, // Cannot free `self` if its operands are plain values (self_reference()).
	OP_NO_SELF = 1 << 7, // Cannot free `self` whatever its operands (self_reference()).
};
uint32_t op_flags(const StringName &p_op);
String string_expr(const String &p_text);
String comment_text(const String &p_line);
void protect_bytes(Vector<uint8_t> &p_data, const Vector<uint8_t> &p_key, uint64_t p_nonce);

// Emits one script. Holds the state of the function being emitted.
class ScriptEmitter {
public:
	static bool is_lambda(const IRClass &p_class, int p_function);

private:
	const Project &project;
	const IRClass &ir;
	const int index;
	// Other classes whose headers this one's code calls into without
	// depending on them for static initialisation: the bases whose
	// functions it calls, and the descendants whose overrides it dispatches to.
	Vector<int> extra_includes;

	// The other scripts of the project this one refers to, by index: their
	// headers are included, and, except for this class's own inner classes
	// (initialised after it), their static initialisation runs before this
	// script's (ClassInfo::dependencies), in the order GDScript loads them.
	Vector<int> dependencies;
	Vector<String> source_lines;
	String error;
	// Accessors for names and string constants (name_<n>(), string_<n>()),
	// each built once on first use instead of on every execution (§6.3, §6.5).
	Vector<String> interned;
	HashMap<String, int> interned_index; // "n:" or "s:" + text -> n.
	// Statements computing the folded scalar constants (folded_value()),
	// run at registration (ClassInfo::init_folded).
	Vector<String> folded_inits;
	// Calls computing the constants that read a preloaded resource's script
	// (Fold::runs_code), run as the script loads (ClassInfo::load_folded).
	Vector<String> folded_loads;

	// Definitions of embedded constant data (CONSTANT_<n>), in first-use order.
	Vector<String> constant_data;
	// The expression of each constant container met, by identity (held, so
	// that no other object takes the same one).
	HashMap<const void *, Pair<Variant, String>> container_exprs;
	Vector<String> shared_declarations; // Accessors other classes' code defines.
	HashMap<String, int> constant_index; // Definition text -> n, so equal constants share data.

	// Per function.
	const IRFunction *function = nullptr;
	// Whether the function being emitted is a coroutine (it awaits): its
	// variables then live in a heap frame (see emit_coroutine()), and
	// frame_fields lists them as "type name".
	bool coroutine = false;
	Vector<String> frame_fields;
	// The frame's written flags of locals (l<slot>_w), for the debugger only.
	Vector<String> frame_flags;
	static String frame_field(const String &p_type, const String &p_name);
	static String frame_field_access(const String &p_type, const String &p_name);
	int resume_points = 0;
	bool in_assert = false; // In the code of an assert(), which release builds leave out.
	HashSet<int> assert_resume_points;
	// The variables declare_variables() declared, e.g. "l4_v".
	Vector<String> declared_variables;
	// Those whose release may free an object (may_free_object()), by slot, a
	// temporary's counted from FIRST_TEMPORARY.
	static constexpr uint32_t FIRST_TEMPORARY = 1 << 24;
	RBMap<uint32_t, String> freeing_variables;
	uint32_t loop_slots(int p_op) const;
	// The slots left holding an object that an op takes for another variable (find_slot_releases()).
	HashMap<int, Vector<uint32_t>> slot_releases;
	HashSet<uint32_t> kept_slots; // Every such slot of the function, and those a String or packed array overwrites.
	void find_slot_releases();
	int released_op = -1; // The last op whose slots were released.
	bool over_dictionary(int p_op) const;
	void release_slots(int p_op, const String &p_more = String());
	bool releases_in_loop() const;
	int op_line = 0;
	String out;
	int depth = 1;

	// The loops being emitted, innermost last. A `for` loop's C++ variables
	// are named for<id>_*; Godot keeps a loop's counter and container in
	// hidden locals the IR does not show, so the emitter declares its own.
	struct Loop {
		int id = 0;
		bool is_for = false;
		int packed_access = -1;
		bool range = false;
		// A range's step is known only at run time (for<id>_flip).
		bool variable_step = false;
		bool continued = false; // A `continue` jumps to for<id>_next.
		// The container is typed as an object, which the interpreter iterates
		// with its own opcodes (ITERATE_BEGIN_OBJECT) and messages.
		bool object_container = false;
		// The container is typed int or Array, which the interpreter iterates
		// with ITERATE_BEGIN_INT/ITERATE_INT and ITERATE_BEGIN_ARRAY/
		// ITERATE_ARRAY: a count to the int, or an index into the Array
		// checked against its size at every step.
		bool int_container = false;
		bool array_container = false;
		// The container is typed as a packed array of numbers, vectors or
		// colours (this names its class), which the interpreter iterates with
		// ITERATE_BEGIN_PACKED_*/ITERATE_PACKED_*: an index likewise, the
		// element read as a plain value (gdnc::packed_get()).
		const char *packed_container = nullptr;
		Kind packed_element = Kind::VARIANT; // Its elements' kind.
		// The container is typed float, Vector2, Vector2i, Vector3, Vector3i
		// or String (this type), which the interpreter iterates with
		// ITERATE_BEGIN_FLOAT/VECTOR2.../STRING and ITERATE_FLOAT...: a count
		// over bounds read at the start, or an index into the String.
		Variant::Type bounded = Variant::NIL;
		// Runs in batches of passes (gdnc::Project::split_loops,
		// close_loop()): where its `while` starts in `out` (-1 before it), the
		// op it starts at, and its native for<id>_ variables (type, name).
		bool split = false;
		int split_at = -1;
		int first_op = 0;
		Vector<Pair<String, String>> controls;
		String step; // A range's step, as C++.
		// The C++ variables holding a `for`'s copy of its container and, for
		// one iterated by the engine, its counter: for<id>_array... or, where
		// they may free an object, Godot's slots for them (loop_slots()).
		String container;
		String counter;
		String batch_bound; // The for<id>_ variable a batch's end is set in, if a count by 1 to it ends the loop.
	};
	Vector<Loop> loops;
	bool in_split_loop = false;
	bool splits_loop() const;
	int packed_loop_access(int p_start) const;
	HashMap<uint32_t, Variant::Type> packed_hints;
	bool loops_over_container() const;
	struct ParallelRange {
		int test = -1;
		int step = -1;
		int finish = -1;
		int end = -1;
		HashMap<uint32_t, IRAddress> state;
	};
	bool analyse_parallel_range(ParallelRange &r_plan) const;
	bool emit_parallel_range(Loop &p_loop, const String &p_control);
	bool is_pure_number_call(const IROp &p_op) const;
	bool emit_packed_range(Loop &p_loop, const String &p_control);
	void open_loop(Loop &p_loop, const String &p_condition);
	void close_loop(const Loop &p_loop);
	bool rewritten_each_pass(const Loop &p_loop, const String &p_name) const;
	// The statement that leaves the function.
	String leave() const { return in_split_loop ? "return gdnc::LOOP_RETURNED;" : "return;"; }
	int next_loop_id = 0;
	int current_op = -1; // The index of the op being emitted in function->ops.

	// Open `and`/`or` expressions (logic<id> holds the result) and ternaries
	// (their target), innermost last.
	Vector<int> logic_ops;
	int next_logic_id = 0;
	Vector<IRAddress> ternaries;

	// compiled_self() of a variable holding a compiled object, reused by the
	// next direct member access of that variable (emit_compiled_member()):
	// variable (as read()) -> the n of `self<n>` and `class<n>`, holding the
	// instance storage and its class. Valid only while no code but the
	// generated code's own can run (an object freed, or given another
	// script, would leave them stale), so the emitter forgets them after
	// every op that may run any (op_keeps_self_cache stays false: calls,
	// Variant stores, which may free an object, control flow), and reads
	// them again after a member access that went by name and at a new
	// source line where an attached debugger may have stopped (and
	// evaluated code). Not in
	// coroutines, whose resume points jump between statements.
	HashMap<String, int> self_cache;
	// self_cache at each open `if`, and at its `else` the cache the first
	// branch ended with: the lookups made before the `if` stay valid in both
	// branches, and after it those both kept (track_branch_caches()).
	struct BranchCache {
		HashMap<String, int> at_if;
		HashMap<String, int> first_branch;
		bool has_else = false;
	};
	Vector<BranchCache> branch_caches;
	// Variant temporaries known to be nil (cleared, and not written since
	// on this path): storing into one releases nothing, so runs no code.
	HashSet<uint32_t> nil_temporaries;
	void track_branch_caches(const IROp &p_op);
	void track_nil_temporaries(const IROp &p_op);
	// Temporaries a member read lent its value (lends_member()): slot -> the
	// `const Variant *` read() reads through instead, for the next op only.
	HashMap<uint32_t, String> lent_temporaries;
	int lent_op = -1;
	int moved_op = -1; // The last assignment that swapped its variable's old value into its source.
	int next_self_cache = 0;
	bool op_keeps_self_cache = false;

	// `signal_name.emit(...)` calls whose Signal emit_own_signal() did not
	// build: the call op's index -> the signal's name.
	HashMap<int, int> own_signal_emits;
	HashMap<int, int> own_signal_awaits;
	// Set while emit_variant_builtin_method() emits the engine's call behind
	// a native Dictionary read.
	bool dictionary_read_fallback = false;
	// `[]` and `{}` not built where they were written, only as the default
	// of the Dictionary.get() that is their one use (lazy_default_use()):
	// temporary slot -> the container's type and the get's op index.
	struct LazyDefault {
		Variant::Type type = Variant::NIL;
		int get_op = -1;
	};
	HashMap<uint32_t, LazyDefault> lazy_defaults;
	// The set_named op that reuses the object a get validated
	// (property_set_after()), and the variable holding it.
	int paired_property_set = -1;
	String paired_object;
	// Untyped temporaries just written with a known int: typeof() of a value
	// held natively (`match` puts typeof(pattern) in one), which the binary
	// operators right after compare natively. Forgotten at any other op
	// (control flow among them), so every read it serves follows the write.
	HashMap<uint32_t, int64_t> known_temporaries;
	IRAddress known_operand(const IRAddress &p_address) const;

	// The instance storage type of this class (declared in its header).
	String struct_name() const { return "Instance"; }

	// gdnc_emitter.cpp: errors, results, assignments, ops, functions and the class.
	bool fail(int p_line, const String &p_what);
	bool reject(int p_line, const String &p_what, const String &p_workaround);
	void line(const String &p_text);
	static String set_result(const String &p_value, Kind p_kind);
	String set_empty_result();
	String fail_runtime(const String &p_message_expr);
	String failed_result(const IRAddress &p_target, const String &p_variable);
	String fail_runtime_or(const String &p_message_expr, const String &p_release);
	String failed_read_release(const IRAddress &p_target);
	String checked_conversion(const String &p_value, Variant::Type p_type, const String &p_on_fail, bool p_discarded = false);
	String conversion_error(const char *p_format, const String &p_value, const GDScriptDataType &p_type, const String &p_release = String());
	static bool needs_conversion_check(Kind p_from, Kind p_to);
	static String through_variant(const String &p_value, Kind p_from, Kind p_to);
	static String scalar_conversion(const String &p_value, Kind p_from, Kind p_to);
	bool cleared_next(const IRAddress &p_address);
	bool dead_after(const IRAddress &p_address) const;
	bool dead_from(int p_slot, int p_from, HashMap<int, bool> &r_known) const;
	bool emit_assign(const IROp &p_op);
	bool emit_return(const IROp &p_op);
	int param_position(uint32_t p_slot) const;
	static int param_position(const IRFunction &p_function, uint32_t p_slot);
	bool overwritten_next(const IROp &p_op) const;
	bool emit_op(const IROp &p_op);
	void declare_storage(const String &p_type, const String &p_name);
	String declare_heap_result(const String &p_storage, const String &p_name, const MethodBind *p_bind = nullptr);
	void declare_local(const String &p_type, const String &p_name, const String &p_init);
	void declare_variables();
	int required_parameters() const;
	static int required_parameters(const IRFunction &p_function);
	bool emit_parameter(int p_position, bool p_optional);
	bool emit_assign_default_parameter(const IROp &p_op);
	String signature_comment(const IRFunction &p_function) const;
	bool is_accessor(const StringName &p_name) const;
	bool emit_await(const IROp &p_op);
	static String read_local_variant_expr(const String &p_variant, Kind p_kind);
	bool emit_lambda(const IROp &p_op);
	String debug_function(int p_index) const;
	Vector<Pair<String, String>> debug_locals(int p_line) const;
	String debug_frame(int p_index) const;
	String depth_check();
	String debug_snapshot(int p_line) const;
	bool has_native_entry(int p_script, int p_function) const;
	static bool takes_argc(const IRFunction &p_function);
	static bool returns_variant(const IRFunction &p_function);
	static bool is_void(const IRFunction &p_function);
	static String native_result_type(const IRFunction &p_function);
	String native_signature(int p_script, int p_function) const;
	bool emit_function(int p_index);
	bool rest_used() const;
	String rest_name() const;
	bool emit_prologue();
	String self_reference() const;
	static const char *const SELF_VARIANT;
	bool line_leaves_function(int p_start) const;
	bool line_runs_engine_code(int p_start) const;
	bool runs_no_script(const IROp &p_op) const;
	static bool may_hold_object(const IRAddress &p_address);
	static bool may_free_object(const GDScriptDataType &p_type);
	// Per op of the function: whether it is in a loop iterating a value that
	// may be an object (find_object_loops()).
	Vector<bool> in_object_loop;
	void find_object_loops();
	bool emit_ops();
	bool emit_ops_body();
	// Device-computed int divisors the function's body divides by (folded_N
	// globals) and the value each had here: emit_ops() tests them all once,
	// at the start, into `divisors_here`, which the compiler knows no loop
	// changes, so it can keep one copy of a loop with only constant
	// divisors.
	Vector<Pair<String, String>> divisor_copies;
	bool emit_coroutine(int p_index);
	String member_storage(const IRMember &p_member) const;
	int function_index(const StringName &p_name) const;
	String member_set_body(const IRMember &p_member, const String &p_field, const String &p_self, int p_from = -1, bool p_through_setter = true);
	String member_get_body(const IRMember &p_member, const String &p_field, const String &p_self, int p_from = -1);
	String property_desc(const IRMember &p_member);
	void collect_dependencies();
	HashMap<int, String> inline_bodies;
	bool small_numeric_leaf(const IRFunction &p_function) const;
	String header() const;

	// gdnc_emitter_values.cpp: constants, names, scripts and variables.
	String constant_expr(const Variant &p_value);
	static String value_literal(const Variant &p_value);
	static String own_literal(const IRAddress &p_address);
	static bool is_value_literal(const IRAddress &p_address);
	String built_constant(const Variant &p_value);
	String folded_value(const Ref<Fold> &p_fold, const Variant &p_value);
	String fold_expr(const Ref<Fold> &p_fold);
	bool loads_this_script(const Ref<Fold> &p_fold) const;
	String container_script(const Variant &p_script);
	void emit_operator_at_place(const IRAddress &p_target, Variant::Operator p_op, const String &p_message, const String &p_a, const String &p_b, const char *p_function = "evaluate_at");
	void note_used(const String &p_text, const char *p_how);
	void note_constant(const Variant &p_value);
	String message_name(const String &p_name) const;
	bool kept(const StringName &p_name) const;
	String cached_name(const String &p_text);
	String cached_string(const String &p_text);
	String cached_method_callable(const String &p_object, const StringName &p_method);
	String cached_signal(const String &p_object, const StringName &p_signal);
	String cached_node_path(const String &p_text);
	String intern(const char *p_prefix, const char *p_type, const char *p_function, const String &p_text);
	String first_use(const char *p_prefix, const String &p_key, const String &p_text, const String &p_make, int p_length = 60);
	String container_constant(const Variant &p_value);
	bool holds_shared_element(const Variant &p_value) const;
	bool supported_elements(const Variant &p_value);
	String embedded_constant(const Variant &p_value);
	StringName native_class_name(const IRAddress &p_address) const;
	int base_script(int p_script) const;
	String and_subclasses(int p_script) const;
	bool inherits(int p_script, int p_ancestor) const;
	static String member_field(const String &p_object, const IRMember &p_member);
	int first_own_member(int p_script) const;
	int find_function(int p_script, const StringName &p_name, int &r_function) const;
	String qualified_symbol(int p_script, int p_function) const;
	String class_key(int p_script) const;
	bool is_own_inner_class(int p_script) const;
	String inner_script_expr(int p_script);
	String arg_desc(const PropertyInfo &p_info) const;
	String method_signature(const MethodInfo *p_info);
	String function_symbol(int p_script, int p_function) const;
	int script_index(const IRAddress &p_address) const;
	int script_type_index(const GDScriptDataType &p_type) const;
	String script_class(const GDScriptDataType &p_type);
	static bool is_script_type(const GDScriptDataType &p_type);
	const IRMember *find_static(int p_script, const String &p_name, int &r_script) const;
	String static_variable(int p_script, uint32_t p_static) const;
	String store_static(int p_script, uint32_t p_static, const String &p_value, Kind p_value_kind) const;
	bool emit_store_global(const IROp &p_op, bool p_by_index);
	bool emit_static_variable(const IROp &p_op, bool p_set);
	bool emit_script_named(const IROp &p_op, int p_script, bool p_set);
	bool emit_script_member(const IROp &p_op, int p_script, bool p_set);
	bool emit_unless_failed(int p_script, const std::function<bool()> &p_by_name, const std::function<bool()> &p_direct);
	String utility_callable(const StringName &p_name);
	static String unsupported_constant(const Variant &p_value);
	String read(const IRAddress &p_address);
	String read_native(const IRAddress &p_address);
	String write(const IRAddress &p_address);
	static bool is_variant_variable(const IRAddress &p_address);
	// A Variant variable typed as an object, a String, an Array...: whatever
	// it holds has reference counts (gdnc::assign_to_counted()).
	static bool is_counted_variable(const IRAddress &p_address);
	String store(const IRAddress &p_target, const String &p_value);
	String store_variant(const IRAddress &p_target, const String &p_variant);
	void emit_function_state_check(const String &p_result);
	String variant_argument(const IRAddress &p_arg, int p_index);
	static bool can_pass_default(Variant::Type p_parameter, const Variant &p_value);
	String default_argument(Variant::Type p_parameter, const Variant &p_value, int p_index);
	String argument_array(const Vector<IRAddress> &p_args);
	static const IRAddress &address(const IROp &p_op, const char *p_key);
	static const GDScriptDataType &type_of(const IROp &p_op, const char *p_key);
	static String text(const IROp &p_op, const char *p_key);
	static const Vector<IRAddress> &list(const IROp &p_op, const char *p_key);
	static bool is_variable(const IRAddress &p_address);
	String native_lvalue(const IRAddress &p_address, Kind p_kind, const String &p_name);
	String native_class_name(const String &p_class);
	String value_variant(const String &p_name, const IRAddress &p_address);
	static String self_variant(const String &p_name);
	String variant_operand(const IRAddress &p_address);
	static String read_local_variant(const String &p_name, Kind p_kind, bool p_move = false);

	// gdnc_emitter_operators.cpp: operators, builtin values and construction.
	static String inline_operator(Variant::Operator p_op, Variant::Type p_left, Variant::Type p_right, const String &p_a, const String &p_b);
	bool emit_value_operator(const IRAddress &p_target, Variant::Operator p_op, const IRAddress &p_left, const IRAddress *p_right);
	static int text_parts(const IRAddress &p_format, String &r_parts);
	bool formats_array(int p_op);
	int formatted_array = -1; // The op of an Array left to gdnc::format_text() (formats_array()).
	bool emit_text_format(const IRAddress &p_target, const IRAddress &p_format, const IRAddress &p_values);
	bool is_heap_builtin(const IRAddress &p_address);
	String operand_storage(const IRAddress &p_address, bool p_heap, const String &p_name);
	static String plain_field(Variant::Type p_type, const StringName &p_name);
	bool emit_value_member(const IROp &p_op, bool p_set);
	bool emit_value_method(const IROp &p_op, const String &p_name);
	bool emit_variant_builtin_method(const IROp &p_op, const String &p_name);
	bool emit_binary_operator(const IROp &p_op);
	bool emit_binary_operator_known(const IROp &p_op, const IRAddress &p_left, const IRAddress &p_right);
	String converted(const String &p_value, Kind p_value_kind, const GDScriptDataType &p_type, bool p_discarded = false);
	bool store_converted(const IRAddress &p_target, const String &p_value, Kind p_value_kind, bool p_discarded = false);
	bool emit_object_check(const String &p_value, const GDScriptDataType &p_type, bool p_return = false);
	static String container_type_text(const GDScriptDataType &p_type);
	bool typed_container_check(const String &p_value, const GDScriptDataType &p_type, bool p_return = false);
	String empty_typed_container(const String &p_target, const GDScriptDataType &p_type);
	bool built_typed_just_before(const IRAddress &p_value, const GDScriptDataType &p_type);
	bool emit_assign_with_conversion(const IROp &p_op);
	bool emit_unary_operator(const IROp &p_op);
	bool emit_type_test(const IROp &p_op);
	static Variant::Type component_type(Variant::Type p_type, int p_count);
	static bool has_constructor_from(Variant::Type p_type, Variant::Type p_from);
	bool emit_construct(const IROp &p_op);

	// gdnc_emitter_calls.cpp: calls.
	bool emit_call_gdscript_utility(const IROp &p_op);
	String heap_argument(const IRAddress &p_arg, int p_index);
	static bool has_typed_elements(const PropertyInfo &p_info);
	static bool is_heap_parameter(Variant::Type p_type, const PropertyInfo &p_info);
	static bool takes_heap_result(const IRAddress &p_target, Variant::Type p_type);
	String property_storage(const MethodBind *p_bind, bool p_set, const IRAddress &p_value);
	String property_argument(const IRAddress &p_value, const String &p_storage, Kind p_kind);
	static Kind setter_kind(const MethodBind *p_bind);
	bool emit_untyped_field(const IROp &p_op);
	bool is_object_argument(const IRAddress &p_arg, const PropertyInfo &p_info) const;
	String object_value_argument(const IRAddress &p_value, const MethodBind *p_bind);
	void clear_failed_result(const IROp &p_op, const String &p_called = String());
	void emit_variant_method_call(const IROp &p_op, const String &p_class, const String &p_method);
	bool emit_method_bind(const IROp &p_op);
	bool emit_call_native_static(const IROp &p_op);
	bool emit_call_builtin_type_static(const IROp &p_op);
	void emit_utility_argument_check(const IROp &p_op, const String &p_name);
	bool emit_inline_utility(const IROp &p_op, const String &p_name, bool p_untyped = false);
	bool emit_number_utility(const IROp &p_op, const String &p_name);
	bool emit_decimal_length(int p_start);
	int decimal_join_end() const;
	bool emit_call_utility(const IROp &p_op);
	bool emit_variant_utility(const IROp &p_op, const StringName &p_name);
	String variable_receiver(const IRAddress &p_base);
	String void_return_check(const String &p_receiver, const StringName &p_method);
	bool emit_call(const IROp &p_op, const char *p_name_key = "function");
	bool emit_devirtualized_call(const IROp &p_op, const String &p_name);
	bool emit_dynamic_call(const IROp &p_op, const String &p_name);
	bool emit_untyped_container_read(const IROp &p_op, const String &p_name);
	bool swaps_own_script() const;
	bool emit_call_self(const IROp &p_op);
	bool emit_super_call(const IROp &p_op);
	bool emit_native_super_call(const IROp &p_op);
	bool emit_script_call(const IROp &p_op, int p_script);
	bool emit_resolved_call(const IROp &p_op, int p_from, const String &p_self, bool p_dispatch);
	static String instance_class(const String &p_self);
	void emit_method_call(const IROp &p_op, int p_owner, int p_function, const String &p_self, const Vector<IRAddress> &p_args, const Vector<String> &p_override_symbols, const Vector<Vector<int>> &p_override_classes);
	bool same_builtin_type(const GDScriptDataType &p_value, const GDScriptDataType &p_param) const;
	static bool may_hold_array(const IRAddress &p_value);
	String holds_packed(const IRAddress &p_value);
	static bool tested_by_tag(const StringName &p_class);
	String tested_class(const StringName &p_class);
	bool object_value_check(const IRAddress &p_value, const GDScriptDataType &p_type, String &r_check);
	bool sets_member_directly(const IRMember &p_member, const IRAddress &p_value, String &r_check);
	bool emit_own_member(const IROp &p_op, bool p_set);
	// Temporaries that are a variable of `self` in place, not a copy of its
	// value (emit_in_place()): slot -> the pointer to it and the last op
	// that uses it.
	struct InPlace {
		String pointer;
		int last = -1;
	};
	HashMap<uint32_t, InPlace> in_place;
	int in_place_end(const IRAddress &p_temporary, const GDScriptDataType &p_type, Vector<String> &r_checks);
	bool emit_in_place(const IRAddress &p_temporary, const IRMember &p_member, const String &p_check, const std::function<void()> &p_copy);
	bool emit_own_accessor(const IROp &p_op, bool p_set);
	String running_self() const;
	bool family_has_function(const StringName &p_name) const;
	bool asks_get_first(int p_declared) const;
	bool emit_own_engine_call(const IROp &p_op, const String &p_name);
	bool native_call_possible(int p_owner, int p_function, const Vector<IRAddress> &p_args, String &r_guard);
	void emit_native_call(const IROp &p_op, int p_owner, int p_function, const String &p_self, const Vector<IRAddress> &p_args);
	static bool passed_twice(const Vector<IRAddress> &p_args, int p_index);
	// Parameters a function writes (an op's target, a loop variable, a
	// cleared address), and those it calls methods on, by position: bits.
	struct ParamWrites {
		uint64_t written = 0;
		uint64_t bases = 0;
	};
	static ParamWrites param_writes(const IRFunction &p_function);
	static bool param_unwritten(const IRFunction &p_function, int p_position);
	static bool lends_argument(const IRFunction &p_callee, int p_position, const IRAddress &p_arg);

	// gdnc_emitter_members.cpp: members, properties and signals.
	const MethodBind *native_property_bind(const StringName &p_class, const StringName &p_name, bool p_set, const IRAddress &p_value);
	bool open_native_property(const StringName &p_class, const StringName &p_name, bool p_set, const IRAddress &p_value, const String &p_object, bool p_own = false);
	String declare_property_result(const MethodBind *p_bind, const String &p_storage);
	void store_property_result(const MethodBind *p_bind, const String &p_storage, const String &p_moved, const IRAddress &p_target);
	// Whether engine method `p_bind` returns a Ref<T> (its return class is
	// RefCounted), which a pointer call encodes holding a reference.
	static bool returns_reference(const MethodBind *p_bind) {
		const StringName return_class = p_bind->get_return_info().class_name;
		return return_class != StringName() && ClassDB::is_parent_class(return_class, "RefCounted");
	}
	void close_native_property();
	static StringName engine_class_of(const GDScriptDataType &p_type);
	bool emit_compiled_member(const IROp &p_op, bool p_set);
	const IRMember *compiled_member(const IRAddress &p_base, const StringName &p_name, bool p_set, int &r_declared) const;
	bool lends_member(const IRAddress &p_temporary) const;
	static String read_self_cache(int p_slot, const String &p_variable);
	bool emit_named(const IROp &p_op, bool p_set);
	bool emit_object_named(const IROp &p_op, bool p_set);
	void emit_named_lookup(const IROp &p_op, bool p_set);
	bool is_any_member(const StringName &p_name) const;
	bool emit_own_signal(const IROp &p_op);
	int property_set_after(int p_index, const IRAddress &p_object);
	int own_signal_emit_call(int p_index);
	bool emit_own_signal_emit(const IROp &p_op, int p_read);
	bool emit_own_method_callable(const IROp &p_op);
	void emit_self_and_name(const IROp &p_op, const char *p_function, const StringName &p_name, int p_declared);
	void write_back(const IRAddress &p_base);
	bool emit_member(const IROp &p_op, bool p_set);
	bool emit_member_direct(const IROp &p_op, bool p_set);
	void emit_member_lookup(const IROp &p_op, bool p_set);

	// gdnc_emitter_flow.cpp: control flow, containers and indexing.
	bool emit_loop_op(const IROp &p_op, const String &p_op_name);
	String condition(const IRAddress &p_address);
	bool emit_logic_op(const IROp &p_op, const String &p_op_name);
	bool emit_ternary_op(const IROp &p_op, const String &p_op_name);
	bool emit_clear_address(const IRAddress &p_address);
	bool emit_cast(const IROp &p_op);
	bool emit_assert(const IROp &p_op);
	static String container_class(const StringName &p_class);
	String element_class(const String &p_class);
	String element_type(const GDScriptDataType &p_element);
	String typed_example(const GDScriptDataType &p_type, bool &r_scripted);
	String typed_container_test(const String &p_value, const GDScriptDataType &p_type, bool p_exact = false);
	static bool is_straight_line(const IROp &p_op);
	int lazy_default_use(const IRAddress &p_target) const;
	bool emit_construct_container(const IROp &p_op, const String &p_op_name);
	bool open_dictionary_add();
	void emit_strided_store(const Loop &p_loop);
	HashMap<int, int> prior_reads;
	bool cache_array_read(const IRAddress &p_base, const IRAddress &p_index, const IRAddress &p_value);
	bool emit_indexed(const IROp &p_op, bool p_set);
	// Typed local Arrays of bools, ints, floats or Vector2i values that never leave their
	// function, held as a gdnc::NativeArray (find_native_arrays()): local
	// slot -> the elements' kind.
	HashMap<uint32_t, Kind> native_arrays;
	void find_native_arrays();
	bool native_array_use(int p_op, const char *p_key, const GDScriptDataType &p_type) const;
	const IRAddress *native_array_of(const IROp &p_op) const;
	bool emit_native_array_op(const IROp &p_op, const IRAddress &p_array);
	// Ops indexing one of them by a range loop's variable -> the bool that
	// says the loop's whole range is inside it (check_native_ranges()).
	HashMap<int, String> range_checks;
	void check_native_ranges(const IRAddress &p_variable, const String &p_v);
	String variable_suffix(Address::AddressMode p_mode, uint32_t p_slot, Kind p_kind) const;
	// The function with its untyped locals typed where every value they
	// hold has one type (infer_local_types()); `function` points here then.
	IRFunction inferred_function;
	// Their slots: each has a flag, `l<slot>_w`, set once written, as the
	// debugger shows null until then (GDScript's untyped slot).
	HashSet<uint32_t> inferred_locals;
	// Ops indexing with one, which fail as an untyped index does
	// (index_failure()).
	HashSet<int> keyed_index_ops;
	// `%` ops with an operand typed by infer_local_types(): OPCODE_OPERATOR's in
	// the source, so a String format's errors stop the function in debug.
	HashSet<int> untyped_format_ops;
	// Typed locals held natively, shown null until written (l<slot>_w).
	HashSet<uint32_t> typed_native_locals;
	void find_typed_native_locals();
	bool written_flag(uint32_t p_slot) const;
	bool operator_runs_script(const IROp &p_op) const;
	bool operator_reports_engine_error(const IROp &p_op) const;
	bool conversion_runs_engine_code(const IROp &p_op) const;
	void split_loop_locals(IRFunction &r_body, const HashMap<uint32_t, Variant::Type> &p_lists) const;
	void infer_local_types();
	// Binary op index -> operand kinds proven at this read.
	HashMap<int, Pair<Kind, Kind>> numeric_reads;
	Kind forwarded_number(const IROp &p_call) const;
	void find_numeric_reads();
	// The untyped locals that only ever hold an object of one type, or null:
	// slot -> type (find_object_locals()). They stay Variants, read and
	// written as untyped ones; only their members and properties are looked
	// up as on a value of that type (object_type()).
	HashMap<uint32_t, GDScriptDataType> object_locals;
	// An array element's declared class is only a hint for a guarded
	// script field access. Never use it for an engine method or property.
	HashMap<uint32_t, GDScriptDataType> member_hints;
	void find_object_locals();
	bool makes_object_of_type(const IROp &p_op) const;
	GDScriptDataType object_type(const IRAddress &p_address) const;
	String index_failure(const String &p_base, const String &p_index, const IRAddress &p_value, bool p_set);
	bool emit_value_index(const IRAddress &p_base, const IRAddress &p_index, const IRAddress &p_value, bool p_set);
	bool emit_keyed(const IROp &p_op, bool p_set);

	// Member templates, defined here for the files that call them.

	// Whether a call giving `p_given` of a method's `p_count` arguments can
	// pass the rest itself: each missing one has a default (`p_defaults`, the
	// defaults of the last parameters, as the engine lists them) that
	// can_pass_default() accepts for its parameter's type
	// (`p_parameter(i)`). The interpreter's call fills them in inside the
	// engine; passing them makes the pointer call possible.
	template <typename ParameterType>
	static bool can_pass_defaults(int p_given, int p_count, const Vector<Variant> &p_defaults, ParameterType p_parameter) {
		if (p_given > p_count || p_given < p_count - p_defaults.size()) {
			return false;
		}
		for (int i = p_given; i < p_count; i++) {
			if (!can_pass_default(p_parameter(i), p_defaults[i - (p_count - p_defaults.size())])) {
				return false;
			}
		}
		return true;
	}

	// A validated engine method call with native arguments and result
	// (ptrcall, §6.3), when every argument and the result are int, float,
	// bool or a fixed-size math value held natively, or a builtin stored on
	// the heap (is_heap_parameter()) held in a Variant of that exact type,
	// or (arguments only) an object of the parameter's class
	// (is_object_argument()), each with exactly the method's types, or any
	// value for a Variant parameter or result, and every argument is given
	// or has a default can_pass_defaults() passes. A freed object takes the Variant call
	// (`p_variant_call`), which reports it, and so does one of another class,
	// which a typed variable can hold in a release build: a pointer call
	// would use it as the parameter's class, where the Variant call casts it
	// (Object::cast_to()) and passes null. Emits the call inside the
	// caller's block and returns true; otherwise emits nothing and returns
	// false, and the Variant call is used.
	template <typename VariantCall>
	bool emit_method_ptrcall(const IROp &p_op, const String &p_class, const String &p_method, VariantCall p_variant_call) {
		const MethodBind *bind = ClassDB::get_method(p_class, p_method);
		const IRAddress &target = address(p_op, "target");
		const Vector<IRAddress> &args = list(p_op, "args");
		// callv() of a compiled script's static function goes by name
		// (gdnc::call_method_bind()).
		if (bind == nullptr || bind->is_vararg() || bind->get_hash() != p_op.method_hash || p_method == "callv") {
			return false;
		}
		const int count = bind->get_argument_count();
		const auto parameter = [&](int i) { return bind->get_argument_type(i); };
		if (!can_pass_defaults(args.size(), count, bind->get_default_arguments(), parameter)) {
			return false;
		}
		for (int i = 0; i < args.size(); i++) { // The defaults were checked above.
			const Variant::Type type = parameter(i);
			const bool native = type != Variant::NIL && is_native(kind_of_builtin(type));
			const bool heap = is_heap_parameter(type, bind->get_argument_info(i)) && is_heap_builtin(args[i]) && args[i].type.builtin_type == type;
			const bool object = is_object_argument(args[i], bind->get_argument_info(i));
			// A Variant parameter takes any value, as the Variant call's does,
			// by its address (PtrToArg<Variant>).
			const bool variant = type == Variant::NIL;
			if (!(native && kind_of(args[i].type) == kind_of_builtin(type)) && !heap && !object && !variant) {
				return false;
			}
		}
		Kind result = Kind::VARIANT;
		String result_storage; // The C++ type of the result.
		bool owned_object = false; // A Ref<T> result, which leaves a reference.
		if (bind->has_return()) {
			const Variant::Type type = bind->get_return_info().type;
			result = type == Variant::NIL ? Kind::VARIANT : kind_of_builtin(type);
			const Kind target_kind = kind_of(target.type);
			if (type == Variant::NIL) {
				// A Variant result, written into one (PtrToArg<Variant>::encode()).
				result_storage = "Variant";
			} else if (is_native(result)) {
				if (target.mode != Address::NIL && target_kind != Kind::VARIANT && target_kind != result) {
					return false;
				}
				result_storage = cpp_type(result);
			} else if (is_heap_parameter(type, bind->get_return_info()) && takes_heap_result(target, type)) {
				result_storage = Variant::get_type_name(type);
			} else if (type == Variant::OBJECT && (target.mode == Address::NIL || target_kind == Kind::VARIANT)) {
				// The object pointer (gdnc::object_result()).
				result_storage = "GDExtensionObjectPtr";
				owned_object = returns_reference(bind);
			} else {
				return false;
			}
		}
		const IRAddress &base = address(p_op, "base");
		Vector<String> objects_valid;
		for (int i = 0; i < args.size(); i++) {
			if (args[i].mode == Address::SELF && is_object_argument(args[i], bind->get_argument_info(i))) {
				line(vformat("GDExtensionObjectPtr o%d = %s ? self->owner.object() : gdnc::validated_object(self_variant.get());", i, running_self())); // The function may have freed it.
			} else if (is_object_argument(args[i], bind->get_argument_info(i))) {
				line(vformat("GDExtensionObjectPtr o%d = nullptr;", i));
				const StringName class_name = bind->get_argument_info(i).class_name;
				String test; // Any object is an Object.
				if (class_name != StringName("Object")) {
					line(vformat("static gdnc::ObjectClass o%d_class;", i));
					test = vformat(", o%d_class, %s", i, c_string(class_name));
				}
				objects_valid.push_back(vformat("gdnc::object_argument(gdnc::as_variant(%s), o%d%s)", read(args[i]), i, test));
			}
		}
		if (!objects_valid.is_empty()) {
			line(vformat("if (%s) {", String(" && ").join(objects_valid)));
			depth++;
		}
		line(vformat("static gdnc::MethodBindCache cache = { %s, %s, INT64_C(%d), nullptr };", c_string(p_class), c_string(p_method), (int64_t)p_op.method_hash));
		Vector<String> pointers;
		for (int i = 0; i < args.size(); i++) {
			if (is_object_argument(args[i], bind->get_argument_info(i))) {
				pointers.push_back(vformat("&o%d", i));
			} else if (parameter(i) == Variant::NIL) {
				pointers.push_back(variant_argument(args[i], i));
			} else if (is_native(kind_of(args[i].type))) {
				line(vformat("const %s a%d = %s;", cpp_type(kind_of(args[i].type)), i, read(args[i])));
				pointers.push_back(vformat("&a%d", i));
			} else {
				pointers.push_back(heap_argument(args[i], i));
			}
		}
		for (int i = args.size(); i < count; i++) {
			pointers.push_back(default_argument(parameter(i), bind->get_default_argument(i), i));
		}
		const String arguments = pointers.is_empty() ? String("nullptr") : "args";
		if (!pointers.is_empty()) {
			line(vformat("const void *args[] = { %s };", String(", ").join(pointers)));
		}
		const String moved = bind->has_return() ? declare_heap_result(result_storage, "ret", bind) : String();
		if (!moved.is_empty()) {
			// Written in place by the method, then moved.
		} else if (result_storage == "GDExtensionObjectPtr") {
			line("GDExtensionObjectPtr ret = nullptr;");
		} else if (result_storage == "Variant") {
			line("gdnc::LocalVariant ret;");
		} else if (bind->has_return()) {
			line(vformat("%s ret = %s;", result_storage, is_native(result) ? zero_value(result) : result_storage + "()"));
		}
		const String receiver = base.mode == Address::SELF ? String("self->owner.object()") : read(base);
		const char *call = base.mode == Address::SELF ? "ptrcall_cached" : "ptrcall_method_bind";
		line(vformat("if (!gdnc::%s(cache, %s, %s, %s)) {", call, receiver, arguments, !bind->has_return() ? "nullptr" : result_storage == "Variant" ? "&ret.get()" : "&ret"));
		depth++;
		line(fail_runtime(vformat("gdnc::method_bind_error(cache, %s)", base.mode == Address::SELF ? String("gdnc::object_variant(self->owner.object())") : vformat("gdnc::as_variant(%s)", read(base)))));
		depth--;
		line("}");
		if (result_storage == "GDExtensionObjectPtr" && (target.mode != Address::NIL || owned_object)) {
			// Without a target, an owned reference still goes, with the Variant.
			line("gdnc::LocalVariant object;");
			line(vformat("gdnc::object_result(ret, %s, object.get());", owned_object ? "true" : "false"));
			if (target.mode != Address::NIL) {
				line(store(target, "std::move(object.get())"));
			}
		} else if (result_storage == "Variant" && target.mode != Address::NIL) {
			line(store(target, read_local_variant("ret", is_variable(target) ? kind_of(target.type) : Kind::VARIANT, true)));
		} else if (bind->has_return() && target.mode != Address::NIL) {
			line(store(target, moved.is_empty() ? String("std::move(ret)") : moved));
		}
		if (!objects_valid.is_empty()) {
			depth--;
			line("} else {");
			depth++;
			p_variant_call();
			depth--;
			line("}");
		}
		return true;
	}

	// A call of get_class(), is_class(), get_method(), get_script() or
	// set_script(), which the engine
	// answers differently for GDNC's compiled scripts and callables than for
	// the interpreter's (gdnc::reflect_call()): compiled code asks the
	// runtime first, and makes the call `p_emit_call` emits only where the
	// engine's answer is right. Other calls are emitted unchanged.
	template <typename EmitCall>
	bool emit_reflected(const IROp &p_op, const String &p_method, EmitCall p_emit_call) {
		const Vector<IRAddress> &args = list(p_op, "args");
		const IRAddress &base = address(p_op, "base");
		const bool reflection = (p_method == "get_class" && args.is_empty()) || (p_method == "is_class" && args.size() == 1) || (p_method == "get_method" && args.is_empty()) ||
				(p_method == "get_script" && args.is_empty()) || (p_method == "set_script" && args.size() == 1);
		// `self` is an instance's owner: neither a script nor a callable;
		// neither is a value typed as a script's instance, or as a native
		// class no GDNCScript (a ScriptExtension, shown as a GDScript) or
		// GDNCFunctionState (shown as a GDScriptFunctionState) can be.
		const bool can_reflect = !base.type.has_type() || base.type.kind == GDScriptDataType::BUILTIN ||
				(base.type.kind == GDScriptDataType::NATIVE && (ClassDB::is_parent_class("ScriptExtension", base.type.native_type) || ClassDB::is_parent_class("GDScript", base.type.native_type) ||
																 ClassDB::is_parent_class("GDScriptFunctionState", base.type.native_type)));
		if (!reflection || base.mode == Address::SELF || !can_reflect) {
			return p_emit_call();
		}
		line("{");
		depth++;
		if (!args.is_empty()) {
			line(vformat("const Variant &reflect_arg = gdnc::as_variant(%s);", read(args[0])));
		}
		line("gdnc::LocalVariant reflected;");
		line(vformat("if (gdnc::reflect_call(%s, gdnc::as_variant(%s), %s, reflected.get())) {", c_string(p_method), read(base), args.is_empty() ? "nullptr" : "&reflect_arg"));
		depth++;
		const IRAddress &target = address(p_op, "target");
		if (target.mode != Address::NIL) {
			line(store(target, read_local_variant("reflected", is_variable(target) ? kind_of(target.type) : Kind::VARIANT)));
		}
		depth--;
		line("} else {");
		depth++;
		const bool emitted = p_emit_call();
		depth--;
		line("}");
		depth--;
		line("}");
		return emitted;
	}

public:
	// See Emitter::emit_script().
	HashMap<String, String> *used_names = nullptr;
	int current_line = 0; // The line of the op being emitted.

	ScriptEmitter(const Project &p_project, int p_index, const String &p_source) :
			project(p_project), ir(p_project.classes[p_index]), index(p_index) {
		source_lines = p_source.split("\n");
	}

	// The script's C++ and header, or an error (gdnc_emitter.cpp).
	Error emit(String &r_cpp, String &r_header, String &r_error);
};

} // namespace gdnc::emitter_internal
