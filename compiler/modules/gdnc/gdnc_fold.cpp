// Folds of machine-dependent constants. See gdnc_fold.h.
//
// The recipe follows the analyser's own reductions step for step
// (GDScriptAnalyzer::reduce_call(), reduce_binary_op(), reduce_unary_op(),
// reduce_ternary_op(), reduce_subscript(), reduce_identifier_from_base(),
// update_const_expression_builtin_type(), and make_expression_reduced_value()
// for the containers of a constant), and replay_fold() makes the engine calls
// they make. tools/mirror_check.py watches those functions.

#include "gdnc_fold.h"

#include "gdnc_debug_checks.gen.h"

#include "core/config/engine.h"
#include "core/error/error_macros.h"
#include "core/io/marshalls.h"

#include "modules/gdscript/gdscript.h"
#include "modules/gdscript/gdscript_utility_functions.h"

#include <cmath>

namespace gdnc {

namespace {

using Parser = GDScriptParser;

Ref<Fold> make_fold(Fold::Kind p_kind) {
	Ref<Fold> fold;
	fold.instantiate();
	fold->kind = p_kind;
	return fold;
}

// Whether `p_base` is an object with a script, whose code decides what its
// properties hold.
bool has_script_code(const Variant &p_base) {
	const Object *object = p_base.get_validated_object();
	return object != nullptr && object->get_script_instance() != nullptr;
}

Ref<Fold> value_fold(const Variant &p_value) {
	Ref<Fold> fold = make_fold(Fold::VALUE);
	fold->value = p_value;
	return fold;
}

// The engine utility functions whose result comes from the platform's math
// library (core/variant/variant_utility.cpp; ease() calls pow(), linear_to_db()
// log(), db_to_linear() exp()).
bool uses_math_library(const StringName &p_function) {
	static const char *const NAMES[] = { "sin", "cos", "tan", "sinh", "cosh", "tanh", "asin", "acos", "atan", "atan2",
		"asinh", "acosh", "atanh", "exp", "log", "pow", "ease", "linear_to_db", "db_to_linear" };
	for (const char *name : NAMES) {
		if (p_function == StringName(name)) {
			return true;
		}
	}
	return false;
}

// The float components of a value, for its NaNs and out-of-range values.
void float_components(const Variant &p_value, LocalVector<double> &r_out) {
	switch (p_value.get_type()) {
		case Variant::FLOAT:
			r_out.push_back(p_value);
			break;
		case Variant::VECTOR2: {
			const Vector2 v = p_value;
			r_out.push_back(v.x);
			r_out.push_back(v.y);
		} break;
		case Variant::VECTOR3: {
			const Vector3 v = p_value;
			r_out.push_back(v.x);
			r_out.push_back(v.y);
			r_out.push_back(v.z);
		} break;
		case Variant::VECTOR4: {
			const Vector4 v = p_value;
			for (int i = 0; i < 4; i++) {
				r_out.push_back(v[i]);
			}
		} break;
		case Variant::RECT2: {
			const Rect2 r = p_value;
			r_out.push_back(r.position.x);
			r_out.push_back(r.position.y);
			r_out.push_back(r.size.x);
			r_out.push_back(r.size.y);
		} break;
		case Variant::QUATERNION: {
			const Quaternion q = p_value;
			for (int i = 0; i < 4; i++) {
				r_out.push_back(q[i]);
			}
		} break;
		case Variant::COLOR: {
			const Color c = p_value;
			for (int i = 0; i < 4; i++) {
				r_out.push_back(c[i]);
			}
		} break;
		case Variant::PLANE: {
			const Plane p = p_value;
			float_components(p.normal, r_out);
			r_out.push_back(p.d);
		} break;
		case Variant::AABB: {
			const AABB b = p_value;
			float_components(b.position, r_out);
			float_components(b.size, r_out);
		} break;
		case Variant::BASIS: {
			const Basis b = p_value;
			for (int i = 0; i < 3; i++) {
				float_components(b.rows[i], r_out);
			}
		} break;
		case Variant::TRANSFORM2D: {
			const Transform2D t = p_value;
			for (int i = 0; i < 3; i++) {
				float_components(t.columns[i], r_out);
			}
		} break;
		case Variant::TRANSFORM3D: {
			const Transform3D t = p_value;
			float_components(t.basis, r_out);
			float_components(t.origin, r_out);
		} break;
		case Variant::PROJECTION: {
			const Projection p = p_value;
			for (int i = 0; i < 4; i++) {
				float_components(p.columns[i], r_out);
			}
		} break;
		default:
			break;
	}
}

// A result with integer components made from floats outside int32's range
// (or NaN, or infinite): C++ leaves that conversion to the CPU, x86 giving
// the lowest int and ARM the nearest one. Int32's range is checked for int64
// results too: a few needless device folds, never a missed one.
bool has_int_components(Variant::Type p_type) {
	return p_type == Variant::INT || p_type == Variant::VECTOR2I || p_type == Variant::VECTOR3I || p_type == Variant::VECTOR4I || p_type == Variant::RECT2I;
}

bool converts_out_of_range(Variant::Type p_result, const Vector<Variant> &p_args) {
	if (!has_int_components(p_result)) {
		return false;
	}
	for (const Variant &arg : p_args) {
		LocalVector<double> components;
		float_components(arg, components);
		for (double component : components) {
			if (!(std::fabs(component) < 2147483648.0)) {
				return true;
			}
		}
	}
	return false;
}

// Whether an operation on `p_args` giving `p_result` makes a NaN rather than
// passing one on. Arguments of the result's type are compared component by
// component (Vector2(NAN, INF) - Vector2(0, INF) passes x's NaN on and makes
// y's); a NaN in an argument of another type may reach any component.
static bool makes_nan(const Variant &p_result, const Vector<Variant> &p_args) {
	LocalVector<double> result;
	float_components(p_result, result);
	LocalVector<bool> passed_on;
	passed_on.resize(result.size());
	for (uint32_t i = 0; i < result.size(); i++) {
		passed_on[i] = false;
	}
	for (const Variant &arg : p_args) {
		LocalVector<double> components;
		float_components(arg, components);
		const bool same_type = arg.get_type() == p_result.get_type() && components.size() == result.size();
		for (uint32_t i = 0; i < components.size(); i++) {
			if (!std::isnan(components[i])) {
				continue;
			}
			if (!same_type) {
				return false;
			}
			passed_on[i] = true;
		}
	}
	for (uint32_t i = 0; i < result.size(); i++) {
		if (std::isnan(result[i]) && !passed_on[i]) {
			return true;
		}
	}
	return false;
}

// Whether an operation on `p_args` giving `p_result` gives it differently
// on another machine: a NaN it makes (not one it passes on) takes its sign
// from the CPU, an out-of-range conversion its value.
bool cpu_dependent(const Variant &p_result, const Vector<Variant> &p_args) {
	return makes_nan(p_result, p_args) || converts_out_of_range(p_result.get_type(), p_args);
}

// Whether rounding_function(int) differs between machines: the int becomes
// a float first, which past 2^53 may round it, past int's range too.
bool rounds_large_int(const StringName &p_function, const Vector<Variant> &p_args) {
	if (!rounds_to_int(p_function) || p_args.size() != 1 || p_args[0].get_type() != Variant::INT) {
		return false;
	}
	const int64_t value = p_args[0];
	return value > (INT64_C(1) << 53) || value < -(INT64_C(1) << 53);
}

// Color's OKHSL components come from the math library (powf(), cbrtf(),
// atan2f() in ok_color::srgb_to_okhsl()). Its 8-bit components, which
// convert a NaN component to int32 (Color::get_r8(): CLAMP() passes a NaN
// on), are cpu_dependent().
bool color_member_uses_math_library(const Variant &p_base, const StringName &p_name) {
	return p_base.get_type() == Variant::COLOR && String(p_name).begins_with("ok_hsl_");
}

// An int shifted by 64 or more, or by a negative count in a release build
// (OperatorEvaluatorShiftLeft/Right shift with C++'s << and >>): the CPU
// decides (x86 and arm64 take the count modulo 64, arm32 does not).
bool shifts_out_of_range(Variant::Operator p_op, const Vector<Variant> &p_args) {
	return (p_op == Variant::OP_SHIFT_LEFT || p_op == Variant::OP_SHIFT_RIGHT) && p_args.size() == 2 && p_args[1].get_type() == Variant::INT && uint64_t(int64_t(p_args[1])) >= 64;
}

// Builtin constructors whose result comes from the math library (sin() and
// cos() of an angle): Transform2D(rotation, ...), Basis(axis, angle) and
// Quaternion(axis, angle). The last two check their axis in debug builds and
// return no rotation for one that is not normalized, printing an error, so
// such a call keeps the value folded here.
bool constructor_uses_math_library(Variant::Type p_type, const Vector<Variant> &p_args) {
	const bool angle = p_args.size() == 2 && (p_args[1].get_type() == Variant::FLOAT || p_args[1].get_type() == Variant::INT);
	switch (p_type) {
		case Variant::TRANSFORM2D:
			return (p_args.size() == 2 || p_args.size() == 4) && (p_args[0].get_type() == Variant::FLOAT || p_args[0].get_type() == Variant::INT);
		case Variant::BASIS:
		case Variant::QUATERNION:
			return angle && p_args[0].get_type() == Variant::VECTOR3 && Vector3(p_args[0]).is_normalized();
		default:
			return false;
	}
}

// lerp() of rotations interpolates with slerp(), whose acos() and sin()
// come from the math library (VariantUtilityFunctions::lerp()).
bool lerp_uses_math_library(const Vector<Variant> &p_args) {
	if (p_args.is_empty()) {
		return false;
	}
	const Variant::Type type = p_args[0].get_type();
	return type == Variant::QUATERNION || type == Variant::BASIS || type == Variant::TRANSFORM2D || type == Variant::TRANSFORM3D;
}

// An empty container typed as `p_value` is.
Variant empty_like(const Variant &p_value) {
	if (p_value.get_type() == Variant::ARRAY) {
		const Array array = p_value;
		Array empty;
		empty.set_typed(array.get_typed_builtin(), array.get_typed_class_name(), array.get_typed_script());
		return empty;
	}
	const Dictionary dictionary = p_value;
	Dictionary empty;
	empty.set_typed(dictionary.get_typed_key_builtin(), dictionary.get_typed_key_class_name(), dictionary.get_typed_key_script(),
			dictionary.get_typed_value_builtin(), dictionary.get_typed_value_class_name(), dictionary.get_typed_value_script());
	return empty;
}

// Where two values first differ to the bit (their types, every float's bits,
// NaN signs and -0.0 included, containers element by element with their
// typing and read-only state, objects by identity), or an empty string if
// nowhere.
String difference(const Variant &p_a, const Variant &p_b, const String &p_path = "the value") {
	if (p_a.get_type() != p_b.get_type()) {
		return vformat("%s is a %s, not a %s", p_path, Variant::get_type_name(p_a.get_type()), Variant::get_type_name(p_b.get_type()));
	}
	switch (p_a.get_type()) {
		case Variant::OBJECT:
			return p_a.get_validated_object() == p_b.get_validated_object() ? String() : p_path + " is another object";
		case Variant::ARRAY: {
			const Array a = p_a;
			const Array b = p_b;
			if (!a.is_same_typed(b)) {
				return p_path + " is typed differently";
			}
			if (a.is_read_only() != b.is_read_only()) {
				return vformat("%s is %sread-only", p_path, a.is_read_only() ? "" : "not ");
			}
			if (a.size() != b.size()) {
				return vformat("%s has %d elements, not %d", p_path, a.size(), b.size());
			}
			for (int i = 0; i < a.size(); i++) {
				const String inner = difference(a[i], b[i], vformat("%s[%d]", p_path, i));
				if (!inner.is_empty()) {
					return inner;
				}
			}
			return String();
		}
		case Variant::DICTIONARY: {
			const Dictionary a = p_a;
			const Dictionary b = p_b;
			if (!a.is_same_typed(b)) {
				return p_path + " is typed differently";
			}
			if (a.is_read_only() != b.is_read_only()) {
				return vformat("%s is %sread-only", p_path, a.is_read_only() ? "" : "not ");
			}
			if (a.size() != b.size()) {
				return vformat("%s has %d entries, not %d", p_path, a.size(), b.size());
			}
			const Array a_keys = a.keys();
			const Array b_keys = b.keys();
			for (int i = 0; i < a_keys.size(); i++) {
				String inner = difference(a_keys[i], b_keys[i], vformat("%s's key %d", p_path, i));
				if (inner.is_empty()) {
					inner = difference(a[a_keys[i]], b[b_keys[i]], vformat("%s[%s]", p_path, a_keys[i].get_construct_string()));
				}
				if (!inner.is_empty()) {
					return inner;
				}
			}
			return String();
		}
		default: {
			// var_to_bytes() keeps every bit of the builtin values.
			int a_size = 0;
			int b_size = 0;
			bool same = false;
			if (encode_variant(p_a, nullptr, a_size) != OK || encode_variant(p_b, nullptr, b_size) != OK || a_size != b_size) {
				same = p_a.hash_compare(p_b);
			} else {
				Vector<uint8_t> a_bytes;
				Vector<uint8_t> b_bytes;
				a_bytes.resize(a_size);
				b_bytes.resize(b_size);
				encode_variant(p_a, a_bytes.ptrw(), a_size);
				encode_variant(p_b, b_bytes.ptrw(), b_size);
				same = a_bytes == b_bytes;
			}
			return same ? String() : vformat("%s is %s, not %s", p_path, p_a.get_construct_string(), p_b.get_construct_string());
		}
	}
}

// While in scope, notes whether the engine meets one of its debug-only
// checks, printing nothing: the analyser already printed what folding the
// constant printed.
struct DebugCheckScope {
	ErrorHandlerList handler;
	bool met = false;
	bool printing = true;

	DebugCheckScope() {
		handler.userdata = this;
		handler.errfunc = [](void *p_userdata, const char *, const char *p_file, int p_line, const char *, const char *, bool, ErrorHandlerType) {
			if (is_debug_check(p_file, p_line)) {
				static_cast<DebugCheckScope *>(p_userdata)->met = true;
			}
		};
		add_error_handler(&handler);
		printing = Engine::get_singleton()->is_printing_error_messages();
		Engine::get_singleton()->set_print_error_messages(false);
	}
	~DebugCheckScope() {
		Engine::get_singleton()->set_print_error_messages(printing);
		remove_error_handler(&handler);
	}
};

Variant replay_step(const Ref<Fold> &p_fold, const Vector<Variant> &p_args, bool &r_valid);

// Builds Folds for the nodes of one expression. Every node gets a Fold that
// computes its value; `r_device` says whether that value depends on the
// machine. A node that cannot be described leaves `error` set if its value
// is needed on the device.
struct Builder {
	String error;

	// The value the analyser gave `p_node`, where it kept one, else the Fold's replay.
	Variant value_of(const Parser::ExpressionNode *p_node, const Ref<Fold> &p_fold) {
		if (p_node->is_constant) {
			return p_node->reduced_value;
		}
		bool valid = false;
		const Variant value = replay_fold(p_fold, valid);
		if (!valid && error.is_empty()) {
			error = "a constant GDNC cannot compute on the device";
		}
		return value;
	}

	// Marks `p_fold`, whose arguments have `p_values`, if computing it meets
	// one of the engine's debug-only checks (see Fold::debug_check). Its
	// debug value is the one folded here, so its arguments must be the same
	// on every machine (`p_device` false): otherwise neither build's value
	// is known here, and the constant is refused.
	void note_debug_check(const Ref<Fold> &p_fold, const Vector<Variant> &p_values, bool p_device) {
		Variant value;
		bool met = false;
		{
			DebugCheckScope scope;
			bool valid = false;
			value = replay_step(p_fold, p_values, valid);
			met = scope.met;
		}
		if (!met) {
			return;
		}
		if (p_device && error.is_empty()) {
			error = "a constant GDNC cannot compute on the device: one of its steps differs between debug and release builds (the engine checks it in debug builds only), and its inputs depend on the machine. Fix the engine error Godot prints for this line, or make the constant a variable.";
		}
		p_fold->debug_check = true;
		p_fold->debug_value = value;
	}

	// A Fold of each of `p_nodes`, their values, and whether any depends on the machine.
	bool build_all(const LocalVector<Parser::ExpressionNode *> &p_nodes, Vector<Ref<Fold>> &r_folds, Vector<Variant> &r_values) {
		bool device = false;
		for (const Parser::ExpressionNode *node : p_nodes) {
			bool node_device = false;
			const Ref<Fold> fold = build(node, node_device);
			device = device || node_device;
			r_folds.push_back(fold);
			r_values.push_back(fold.is_valid() ? value_of(node, fold) : Variant());
		}
		return device;
	}

	Ref<Fold> build(const Parser::ExpressionNode *p_node, bool &r_device) {
		r_device = false;
		if (p_node == nullptr) {
			return Ref<Fold>();
		}
		Ref<Fold> fold = build_node(p_node, r_device);
		if (!r_device && p_node->is_constant && fold.is_valid() && has_int_components(p_node->reduced_value.get_type())) {
			// update_const_expression_builtin_type() converted the value
			// where it is assigned, returned, passed, cast or put in a typed
			// container (`const X: int = 1e19`): out of range, the CPU
			// decides. The device converts it again (below).
			bool valid = false;
			const Variant value = replay_fold(fold, valid);
			r_device = valid && value.get_type() != p_node->reduced_value.get_type() && cpu_dependent(p_node->reduced_value, { value });
		}
		if (!r_device && p_node->is_constant && fold.is_valid() && p_node->reduced_value.get_type() == Variant::RID) {
			// The same conversion of a preloaded resource: its RID is
			// another at each run.
			bool valid = false;
			r_device = replay_fold(fold, valid).get_type() == Variant::OBJECT && valid;
		}
		if (!r_device) {
			// The analyser's own value, where it kept one.
			return p_node->is_constant ? value_fold(p_node->reduced_value) : fold;
		}
		if (fold.is_null()) {
			if (error.is_empty()) {
				error = "a constant GDNC cannot compute on the device";
			}
			return fold;
		}
		if (p_node->is_constant) {
			// update_const_expression_builtin_type() converted the value to
			// the type it is assigned to (`const X: float = 7 ** 19`).
			bool valid = false;
			const Variant value = replay_fold(fold, valid);
			const Variant &reduced = p_node->reduced_value;
			if (valid && value.get_type() != reduced.get_type()) {
				Ref<Fold> conversion = make_fold(Fold::CONSTRUCT);
				conversion->type = reduced.get_type();
				conversion->args.push_back(fold);
				fold = conversion;
			}
			// The analyser made the containers of a constant read-only.
			if (reduced.get_type() == Variant::ARRAY) {
				fold->read_only = Array(reduced).is_read_only();
			} else if (reduced.get_type() == Variant::DICTIONARY) {
				fold->read_only = Dictionary(reduced).is_read_only();
			}
		}
		return fold;
	}

	Ref<Fold> build_node(const Parser::ExpressionNode *p_node, bool &r_device) {
		switch (p_node->type) {
			case Parser::Node::CALL:
				return build_call(static_cast<const Parser::CallNode *>(p_node), r_device);
			case Parser::Node::BINARY_OPERATOR: {
				const Parser::BinaryOpNode *binary = static_cast<const Parser::BinaryOpNode *>(p_node);
				if (binary->variant_op >= Variant::OP_MAX) {
					return Ref<Fold>(); // `and`, `or`, `not in`: never folded to a machine-dependent value.
				}
				Ref<Fold> fold = make_fold(Fold::OPERATOR);
				fold->op = binary->variant_op;
				fold->read_only = !p_node->is_constant; // make_binary_op_reduced_value()
				Vector<Variant> values;
				r_device = build_all({ binary->left_operand, binary->right_operand }, fold->args, values);
				note_debug_check(fold, values, r_device);
				// `**` is pow() of doubles, for ints too (OperatorEvaluatorPow).
				r_device = r_device || fold->debug_check || binary->variant_op == Variant::OP_POWER || shifts_out_of_range(binary->variant_op, values) || (p_node->is_constant && cpu_dependent(p_node->reduced_value, values));
				return fold;
			}
			case Parser::Node::UNARY_OPERATOR: {
				const Parser::UnaryOpNode *unary = static_cast<const Parser::UnaryOpNode *>(p_node);
				if (unary->variant_op >= Variant::OP_MAX) {
					return Ref<Fold>();
				}
				Ref<Fold> fold = make_fold(Fold::OPERATOR);
				fold->op = unary->variant_op;
				Vector<Variant> values;
				r_device = build_all({ unary->operand }, fold->args, values);
				return fold;
			}
			case Parser::Node::TERNARY_OPERATOR: {
				const Parser::TernaryOpNode *ternary = static_cast<const Parser::TernaryOpNode *>(p_node);
				bool condition_device = false;
				const Ref<Fold> condition = build(ternary->condition, condition_device);
				if (!condition_device && condition.is_valid()) {
					// The branch Godot picked is the one every machine picks.
					bool valid = false;
					const bool which = replay_fold(condition, valid).booleanize();
					return valid ? build(which ? ternary->true_expr : ternary->false_expr, r_device) : Ref<Fold>();
				}
				Ref<Fold> fold = make_fold(Fold::TERNARY);
				Vector<Variant> values;
				build_all({ ternary->true_expr, ternary->false_expr }, fold->args, values);
				fold->args.insert(0, condition);
				r_device = true;
				return fold;
			}
			case Parser::Node::CAST:
				// reduce_cast() passes the operand's value on, converted on the operand.
				return build(static_cast<const Parser::CastNode *>(p_node)->operand, r_device);
			case Parser::Node::SUBSCRIPT:
				return build_subscript(static_cast<const Parser::SubscriptNode *>(p_node), r_device);
			case Parser::Node::IDENTIFIER:
				return build_identifier(static_cast<const Parser::IdentifierNode *>(p_node), r_device);
			case Parser::Node::ARRAY: {
				const Parser::ArrayNode *array = static_cast<const Parser::ArrayNode *>(p_node);
				Ref<Fold> fold = make_fold(Fold::ARRAY);
				Vector<Variant> values;
				r_device = build_all(array->elements, fold->args, values);
				fold->value = empty_like(p_node->is_constant ? p_node->reduced_value : Variant(Array()));
				fold->read_only = !p_node->is_constant; // make_array_reduced_value()
				if (r_device && !p_node->is_constant && array->type_constraint.has_container_element_type(0) && error.is_empty()) {
					error = "a typed array GDNC cannot compute on the device";
				}
				return fold;
			}
			case Parser::Node::DICTIONARY: {
				const Parser::DictionaryNode *dictionary = static_cast<const Parser::DictionaryNode *>(p_node);
				Ref<Fold> fold = make_fold(Fold::DICTIONARY);
				LocalVector<Parser::ExpressionNode *> nodes;
				for (const Parser::DictionaryNode::Pair &pair : dictionary->elements) {
					nodes.push_back(pair.key);
					nodes.push_back(pair.value);
				}
				Vector<Variant> values;
				r_device = build_all(nodes, fold->args, values);
				fold->value = empty_like(p_node->is_constant ? p_node->reduced_value : Variant(Dictionary()));
				fold->read_only = !p_node->is_constant; // make_dictionary_reduced_value()
				if (r_device && !p_node->is_constant && dictionary->type_constraint.has_container_element_types() && error.is_empty()) {
					error = "a typed dictionary GDNC cannot compute on the device";
				}
				return fold;
			}
			case Parser::Node::PRELOAD: {
				// The resource: its reduced value may be converted (build()).
				const Ref<Resource> resource = static_cast<const Parser::PreloadNode *>(p_node)->resource;
				return resource.is_valid() ? value_fold(resource) : Ref<Fold>();
			}
			case Parser::Node::LITERAL:
				// Its own value: its reduced value may be converted (build()).
				return value_fold(static_cast<const Parser::LiteralNode *>(p_node)->value);
			default:
				// Types: the same on every machine.
				return p_node->is_constant ? value_fold(p_node->reduced_value) : Ref<Fold>();
		}
	}

	Ref<Fold> build_call(const Parser::CallNode *p_call, bool &r_device) {
		if (p_call->is_super || p_call->get_callee_type() != Parser::Node::IDENTIFIER) {
			return p_call->is_constant ? value_fold(p_call->reduced_value) : Ref<Fold>();
		}
		const StringName name = p_call->function_name;
		const Variant::Type builtin = Parser::get_builtin_type(name);
		if (builtin < Variant::VARIANT_MAX) {
			Ref<Fold> fold = make_fold(Fold::CONSTRUCT);
			fold->type = builtin;
			fold->read_only = !p_call->is_constant; // make_call_reduced_value()
			Vector<Variant> values;
			r_device = build_all(p_call->arguments, fold->args, values);
			note_debug_check(fold, values, r_device);
			r_device = r_device || fold->debug_check || (builtin == Variant::RID && !values.is_empty()) || constructor_uses_math_library(builtin, values) || (p_call->is_constant && cpu_dependent(p_call->reduced_value, values));
			return fold;
		}
		if (GDScriptUtilityFunctions::function_exists(name)) {
			if (!p_call->is_constant) {
				return Ref<Fold>();
			}
			// GDScript's own constant functions: type_exists() asks the
			// class list of the engine it runs on, and convert() converts as
			// Variant::construct() does (out of range, as the CPU does).
			Ref<Fold> fold = make_fold(Fold::GDSCRIPT_UTILITY);
			fold->name = name;
			Vector<Variant> values;
			r_device = build_all(p_call->arguments, fold->args, values);
			note_debug_check(fold, values, r_device);
			r_device = r_device || fold->debug_check || name == StringName("type_exists") || cpu_dependent(p_call->reduced_value, values);
			return fold;
		}
		if (Variant::has_utility_function(name)) {
			Ref<Fold> fold = make_fold(Fold::UTILITY);
			fold->name = name;
			Vector<Variant> values;
			r_device = build_all(p_call->arguments, fold->args, values);
			note_debug_check(fold, values, r_device);
			r_device = r_device || fold->debug_check || uses_math_library(name) || (name == StringName("lerp") && lerp_uses_math_library(values)) || rounds_large_int(name, values) || (p_call->is_constant && cpu_dependent(p_call->reduced_value, values));
			return fold;
		}
		return p_call->is_constant ? value_fold(p_call->reduced_value) : Ref<Fold>();
	}

	Ref<Fold> build_subscript(const Parser::SubscriptNode *p_subscript, bool &r_device) {
		if (p_subscript->is_attribute) {
			// A constant of a class or enum (`Helper.TAN`, `Kind.BIG`): the attribute holds it.
			const Parser::DataType base_type = p_subscript->base->type_constraint;
			if (base_type.is_meta_type && base_type.kind == Parser::DataType::BUILTIN && p_subscript->attribute != nullptr && p_subscript->attribute->is_constant) {
				// `Vector2.INF`: the type's own constant, not the global INF.
				return value_fold(p_subscript->attribute->reduced_value);
			}
			const bool class_member = base_type.is_meta_type || Object::cast_to<Script>(p_subscript->base->reduced_value.get_validated_object()) != nullptr;
			if (class_member && p_subscript->attribute != nullptr) {
				return build_identifier(p_subscript->attribute, r_device);
			}
			Ref<Fold> fold = make_fold(Fold::GET_NAMED);
			fold->name = p_subscript->attribute != nullptr ? p_subscript->attribute->name : StringName();
			Vector<Variant> values;
			r_device = build_all({ p_subscript->base }, fold->args, values) || color_member_uses_math_library(values[0], fold->name);
			// A member can make a NaN (Rect2's end: INF + -INF; Color's h: INF / INF).
			r_device = r_device || (p_subscript->is_constant && cpu_dependent(p_subscript->reduced_value, values));
			fold->runs_code = has_script_code(values[0]);
			r_device = r_device || fold->runs_code;
			return fold;
		}
		Ref<Fold> fold = make_fold(Fold::GET_INDEXED);
		Vector<Variant> values;
		r_device = build_all({ p_subscript->base, p_subscript->index }, fold->args, values);
		fold->runs_code = has_script_code(values[0]);
		r_device = r_device || fold->runs_code || (p_subscript->is_constant && cpu_dependent(p_subscript->reduced_value, values));
		return fold;
	}

	Ref<Fold> build_identifier(const Parser::IdentifierNode *p_identifier, bool &r_device) {
		if ((p_identifier->source == Parser::IdentifierNode::MEMBER_CONSTANT || p_identifier->source == Parser::IdentifierNode::LOCAL_CONSTANT) && p_identifier->constant_source != nullptr) {
			return build(p_identifier->constant_source->initializer, r_device);
		}
		// An enum value, or a named enum's dictionary: found through the
		// class its enum type names.
		const Parser::DataType type = p_identifier->type_constraint;
		if (type.kind == Parser::DataType::ENUM && type.class_type != nullptr && p_identifier->reduced_value.get_type() == Variant::INT) {
			const Parser::EnumNode::Value *value = find_enum_value(type, p_identifier->name);
			if (value != nullptr) {
				return build_enum_value(*value, r_device);
			}
		}
		if (type.kind == Parser::DataType::ENUM && type.class_type != nullptr && p_identifier->reduced_value.get_type() == Variant::DICTIONARY) {
			const Parser::ClassNode *owner = type.class_type;
			if (owner->has_member(p_identifier->name) && owner->get_member(p_identifier->name).type == Parser::ClassNode::Member::ENUM) {
				return build_enum_dictionary(owner->get_member(p_identifier->name).m_enum, p_identifier->reduced_value, r_device);
			}
		}
		if (p_identifier->is_constant && p_identifier->source == Parser::IdentifierNode::UNDEFINED_SOURCE && GDScriptLanguage::get_singleton()->has_any_global_constant(p_identifier->name)) {
			// PI, TAU, INF, NAN: its own value, as a literal's (build()).
			const Variant constant = GDScriptLanguage::get_singleton()->get_any_global_constant(p_identifier->name);
			if (constant.get_type() != Variant::OBJECT) {
				return value_fold(constant);
			}
		}
		return p_identifier->is_constant ? value_fold(p_identifier->reduced_value) : Ref<Fold>();
	}

	static const Parser::EnumNode::Value *find_enum_value(const Parser::DataType &p_type, const StringName &p_name) {
		const Parser::ClassNode *owner = p_type.class_type;
		const Parser::EnumNode *enum_node = nullptr;
		if (owner->has_member(p_type.enum_type) && owner->get_member(p_type.enum_type).type == Parser::ClassNode::Member::ENUM) {
			enum_node = owner->get_member(p_type.enum_type).m_enum;
		} else if (owner->has_member(p_name) && owner->get_member(p_name).type == Parser::ClassNode::Member::ENUM_VALUE) {
			enum_node = owner->get_member(p_name).enum_value.parent_enum;
		}
		if (enum_node == nullptr) {
			return nullptr;
		}
		for (const Parser::EnumNode::Value &value : enum_node->values) {
			if (value.identifier->name == p_name) {
				return &value;
			}
		}
		return nullptr;
	}

	// A named enum's dictionary of values, keyed by String, in order
	// (GDScriptAnalyzer::resolve_class_member()).
	Ref<Fold> build_enum_dictionary(const Parser::EnumNode *p_enum, const Variant &p_value, bool &r_device) {
		r_device = false;
		Ref<Fold> fold = make_fold(Fold::DICTIONARY);
		fold->value = empty_like(p_value);
		fold->read_only = Dictionary(p_value).is_read_only();
		for (const Parser::EnumNode::Value &value : p_enum->values) {
			bool value_device = false;
			fold->args.push_back(value_fold(String(value.identifier->name)));
			fold->args.push_back(build_enum_value(value, value_device));
			r_device = r_device || value_device;
		}
		return fold;
	}

	// An enum value: its custom value, or one more than the value before it.
	Ref<Fold> build_enum_value(const Parser::EnumNode::Value &p_value, bool &r_device) {
		r_device = false;
		if (p_value.custom_value != nullptr) {
			return build(p_value.custom_value, r_device);
		}
		if (p_value.index <= 0) {
			return value_fold(p_value.value);
		}
		const Parser::EnumNode::Value &previous = p_value.parent_enum->values[p_value.index - 1];
		Ref<Fold> fold = make_fold(Fold::OPERATOR);
		fold->op = Variant::OP_ADD;
		fold->args.push_back(build_enum_value(previous, r_device));
		fold->args.push_back(value_fold(int64_t(1)));
		return r_device ? fold : value_fold(p_value.value);
	}
};

// The finished Fold for a value Godot folded to `p_value`, checked against it.
Ref<Fold> checked(Builder &p_builder, const Ref<Fold> &p_fold, bool p_device, const Variant &p_value, String &r_error) {
	if (!p_device) {
		return Ref<Fold>();
	}
	if (!p_builder.error.is_empty()) {
		r_error = p_builder.error;
		return Ref<Fold>();
	}
	if (fold_runs_code(p_fold)) {
		return p_fold;
	}
	bool valid = false;
	const Variant replayed = replay_fold(p_fold, valid);
	const String different = valid ? difference(replayed, p_value) : String("the value is an error");
	if (!different.is_empty()) {
		String recipe = fold_to_text(p_fold);
		if (recipe.length() > 200) {
			recipe = recipe.substr(0, 200) + "...";
		}
		r_error = vformat("GDNC bug: this constant, computed as the device computes it (%s), differs from Godot's: %s", recipe, different);
		return Ref<Fold>();
	}
	return p_fold;
}

} // namespace

bool fold_runs_code(const Ref<Fold> &p_fold) {
	if (p_fold->runs_code) {
		return true;
	}
	for (const Ref<Fold> &arg : p_fold->args) {
		if (arg.is_valid() && fold_runs_code(arg)) {
			return true;
		}
	}
	return false;
}

Ref<Fold> fold_expression(const GDScriptParser::ExpressionNode *p_expression, String &r_error) {
	Builder builder;
	bool device = false;
	const Ref<Fold> fold = builder.build(p_expression, device);
	return checked(builder, fold, device, p_expression->reduced_value, r_error);
}

Ref<Fold> fold_named_constant(const StringName &p_name, const GDScriptParser::Node *p_source, const Variant &p_value, String &r_error) {
	if (p_source == nullptr) {
		return Ref<Fold>();
	}
	Builder builder;
	bool device = false;
	Ref<Fold> fold;
	if (p_source->type != GDScriptParser::Node::ENUM) {
		fold = builder.build(static_cast<const GDScriptParser::ExpressionNode *>(p_source), device);
	} else {
		const GDScriptParser::EnumNode *enum_node = static_cast<const GDScriptParser::EnumNode *>(p_source);
		if (enum_node->identifier != nullptr && enum_node->identifier->name == p_name) {
			fold = builder.build_enum_dictionary(enum_node, p_value, device);
		} else {
			for (const GDScriptParser::EnumNode::Value &value : enum_node->values) {
				if (value.identifier->name == p_name) {
					fold = builder.build_enum_value(value, device);
				}
			}
		}
	}
	return checked(builder, fold, device, p_value, r_error);
}

namespace {

// Whether `p_a` and `p_b` are the same steps over the same values, so give
// the same value on every machine.
bool same_fold(const Ref<Fold> &p_a, const Ref<Fold> &p_b) {
	if (p_a->kind != p_b->kind || p_a->name != p_b->name || p_a->op != p_b->op || p_a->type != p_b->type || p_a->read_only != p_b->read_only ||
			p_a->debug_check != p_b->debug_check || p_a->args.size() != p_b->args.size() ||
			!difference(p_a->value, p_b->value).is_empty() || !difference(p_a->debug_value, p_b->debug_value).is_empty()) {
		return false;
	}
	for (int i = 0; i < p_a->args.size(); i++) {
		if (!same_fold(p_a->args[i], p_b->args[i])) {
			return false;
		}
	}
	return true;
}

} // namespace

bool same_constant(const Vector<Ref<Fold>> &p_folds, const Vector<Variant> &p_values, int p_a, int p_b) {
	if (p_folds[p_a].is_null() && p_folds[p_b].is_null()) {
		return true; // Plain values: every read of the slot reads its first (fold_slot_use()).
	}
	return same_fold(p_folds[p_a].is_valid() ? p_folds[p_a] : value_fold(p_values[p_a]), p_folds[p_b].is_valid() ? p_folds[p_b] : value_fold(p_values[p_b]));
}

Ref<Fold> fold_slot_use(const Vector<Ref<Fold>> &p_folds, const Vector<Variant> &p_values, int p_index) {
	bool device = false;
	for (int i = 0; i <= p_index; i++) {
		device = device || p_folds[i].is_valid();
	}
	if (!device) {
		return Ref<Fold>();
	}
	const auto fold_of = [&](int p_i) { return p_folds[p_i].is_valid() ? p_folds[p_i] : value_fold(p_values[p_i]); };
	Ref<Fold> merged = make_fold(Fold::MERGED);
	merged->args.push_back(fold_of(p_index));
	for (int i = 0; i < p_index; i++) {
		const Ref<Fold> earlier = fold_of(i);
		if (same_fold(earlier, merged->args[0])) {
			break; // Its value is the use's own, to the bit.
		}
		bool listed = false;
		for (int j = 1; j < merged->args.size() && !listed; j++) {
			listed = same_fold(merged->args[j], earlier);
		}
		if (!listed) {
			merged->args.push_back(earlier);
		}
	}
	return merged->args.size() > 1 ? merged : p_folds[p_index];
}

bool same_slot_use(const Vector<Ref<Fold>> &p_folds, const Vector<Variant> &p_values, int p_a, int p_b) {
	const Ref<Fold> a = fold_slot_use(p_folds, p_values, p_a);
	const Ref<Fold> b = fold_slot_use(p_folds, p_values, p_b);
	if (a.is_null() || b.is_null()) {
		return a.is_null() && b.is_null(); // Null: the slot's value here.
	}
	return same_fold(a, b);
}

Variant replay_fold(const Ref<Fold> &p_fold, bool &r_valid) {
	r_valid = false;
	if (p_fold.is_null()) {
		return Variant();
	}
	if (p_fold->kind == Fold::VALUE || p_fold->debug_check) {
		r_valid = true; // This is a debug build, as the analyser's was.
		return p_fold->debug_check ? p_fold->debug_value : p_fold->value;
	}
	Vector<Variant> args;
	for (const Ref<Fold> &arg : p_fold->args) {
		args.push_back(replay_fold(arg, r_valid));
		if (!r_valid) {
			return Variant();
		}
		if (p_fold->kind == Fold::TERNARY) {
			// Only the branch taken.
			return replay_fold(p_fold->args[args[0].booleanize() ? 1 : 2], r_valid);
		}
	}
	return replay_step(p_fold, args, r_valid);
}

namespace {

// `p_fold`'s own step, from its arguments' values `p_args` (not TERNARY's).
Variant replay_step(const Ref<Fold> &p_fold, const Vector<Variant> &p_args, bool &r_valid) {
	r_valid = false;
	Vector<const Variant *> pointers;
	for (const Variant &arg : p_args) {
		pointers.push_back(&arg);
	}
	Variant result;
	switch (p_fold->kind) {
		case Fold::VALUE:
		case Fold::TERNARY:
			return Variant();
		case Fold::MERGED:
			result = p_args[0];
			for (int i = 1; i < p_args.size(); i++) {
				if (p_args[i].hash_compare(p_args[0])) {
					result = p_args[i];
					break;
				}
			}
			r_valid = true;
			break;
		case Fold::UTILITY: {
			Callable::CallError error;
			Variant::call_utility_function(p_fold->name, &result, pointers.ptrw(), p_args.size(), error);
			r_valid = error.error == Callable::CallError::CALL_OK;
		} break;
		case Fold::GDSCRIPT_UTILITY: {
			Callable::CallError error;
			GDScriptUtilityFunctions::get_function(p_fold->name)(&result, pointers.ptrw(), p_args.size(), error);
			r_valid = error.error == Callable::CallError::CALL_OK;
		} break;
		case Fold::CONSTRUCT: {
			Callable::CallError error;
			Variant::construct(p_fold->type, result, pointers.ptrw(), p_args.size(), error);
			r_valid = error.error == Callable::CallError::CALL_OK;
		} break;
		case Fold::OPERATOR:
			Variant::evaluate(p_fold->op, p_args[0], p_args.size() > 1 ? p_args[1] : Variant(), result, r_valid);
			break;
		case Fold::GET_NAMED:
			result = p_args[0].get_named(p_fold->name, r_valid);
			break;
		case Fold::GET_INDEXED:
			result = p_args[0].get(p_args[1], &r_valid);
			break;
		case Fold::ARRAY: {
			Array array = Array(p_fold->value).duplicate();
			array.resize(p_args.size());
			for (int i = 0; i < p_args.size(); i++) {
				array[i] = p_args[i];
			}
			result = array;
			r_valid = true;
		} break;
		case Fold::DICTIONARY: {
			Dictionary dictionary = Dictionary(p_fold->value).duplicate();
			for (int i = 0; i + 1 < p_args.size(); i += 2) {
				dictionary[p_args[i]] = p_args[i + 1];
			}
			result = dictionary;
			r_valid = true;
		} break;
	}
	if (p_fold->read_only && result.get_type() == Variant::ARRAY) {
		Array(result).make_read_only();
	} else if (p_fold->read_only && result.get_type() == Variant::DICTIONARY) {
		Dictionary(result).make_read_only();
	}
	return result;
}

} // namespace

bool rounds_to_int(const StringName &p_function) {
	return p_function == StringName("floori") || p_function == StringName("ceili") || p_function == StringName("roundi");
}

bool is_debug_check(const char *p_file, int p_line) {
	if (p_file == nullptr) {
		return false;
	}
	// The path as the build gave it: relative, or absolute, on Windows with backslashes.
	const String file = String::utf8(p_file).replace("\\", "/");
	for (const GDNCDebugCheck &check : GDNC_DEBUG_CHECKS) {
		if (check.line == p_line && (file == check.file || file.ends_with(String("/") + check.file))) {
			return true;
		}
	}
	return false;
}

static String step_text(const Ref<Fold> &p_fold);

String fold_to_text(const Ref<Fold> &p_fold) {
	if (p_fold.is_null()) {
		return "?";
	}
	if (p_fold->debug_check) {
		return vformat("(%s in debug builds, else %s)", p_fold->debug_value.get_construct_string().replace("\n", " "), step_text(p_fold));
	}
	return step_text(p_fold);
}

// `p_fold`'s step as text, its debug value aside.
static String step_text(const Ref<Fold> &p_fold) {
	Vector<String> args;
	for (const Ref<Fold> &arg : p_fold->args) {
		args.push_back(fold_to_text(arg));
	}
	const String list = String(", ").join(args);
	switch (p_fold->kind) {
		case Fold::VALUE:
			return p_fold->value.get_construct_string().replace("\n", " ");
		case Fold::UTILITY:
		case Fold::GDSCRIPT_UTILITY:
			return vformat("%s(%s)", p_fold->name, list);
		case Fold::CONSTRUCT:
			return vformat("%s(%s)", Variant::get_type_name(p_fold->type), list);
		case Fold::OPERATOR:
			return args.size() == 1 ? vformat("(%s %s)", Variant::get_operator_name(p_fold->op), args[0]) : vformat("(%s %s %s)", args[0], Variant::get_operator_name(p_fold->op), args[1]);
		case Fold::GET_NAMED:
			return vformat("%s.%s", args[0], p_fold->name);
		case Fold::GET_INDEXED:
			return vformat("%s[%s]", args[0], args[1]);
		case Fold::TERNARY:
			return vformat("(%s if %s else %s)", args[1], args[0], args[2]);
		case Fold::MERGED:
			return vformat("(the first of [%s] equal to %s, else it)", String(", ").join(args.slice(1)), args[0]);
		case Fold::ARRAY:
			return vformat("[%s]", list);
		case Fold::DICTIONARY: {
			Vector<String> pairs;
			for (int i = 0; i + 1 < args.size(); i += 2) {
				pairs.push_back(args[i] + ": " + args[i + 1]);
			}
			return vformat("{%s}", String(", ").join(pairs));
		}
	}
	return "?";
}

} // namespace gdnc
