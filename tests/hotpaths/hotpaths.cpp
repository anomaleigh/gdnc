// The runtime's hot paths, one small function each, compiled in release
// against bridge/src as generated code compiles them. tools/hotpath_check.py
// compares their machine code with the reviewed copy in hotpaths.s: a timing
// A/B cannot see a few instructions more per operation (code placement moves
// a benchmark 3-5 %), the disassembly does. Each is what one generated
// operation compiles to, with the slow paths out of line as there.
// Add one for every new inline path that generated loops take.

#include "gdnc_runtime.h"

#include <godot_cpp/variant/packed_float64_array.hpp>

using namespace godot;

#define HOT extern "C" __attribute__((visibility("default")))

// Untyped operators (OPCODE_OPERATOR): each place keeps its record.
#define UNTYPED(m_name, m_op)                                                              \
	HOT bool hot_untyped_##m_name(const Variant &p_a, const Variant &p_b, Variant &r_ret) { \
		static std::atomic<uint32_t> place{ 0 };                                           \
		return gdnc::evaluate_at(Variant::m_op, p_a, p_b, r_ret, place);                   \
	}
UNTYPED(add, OP_ADD)
UNTYPED(subtract, OP_SUBTRACT)
UNTYPED(multiply, OP_MULTIPLY)
UNTYPED(less, OP_LESS)
UNTYPED(equal, OP_EQUAL)
UNTYPED(divide, OP_DIVIDE)
UNTYPED(modulo, OP_MODULE)
UNTYPED(shift_left, OP_SHIFT_LEFT)
UNTYPED(negate, OP_NEGATE)

// Typed int arithmetic.
HOT int64_t hot_int_add(int64_t p_a, int64_t p_b) { return gdnc::wrap_add(p_a, p_b); }
HOT int64_t hot_int_multiply(int64_t p_a, int64_t p_b) { return gdnc::wrap_mul(p_a, p_b); }
HOT int64_t hot_int_divide(int64_t p_a, int64_t p_b) { return gdnc::int_div(p_a, p_b); }
HOT int64_t hot_int_modulo(int64_t p_a, int64_t p_b) { return gdnc::int_mod(p_a, p_b); }

// Untyped values: stores, conversions and tests.
HOT void hot_assign_variant(Variant &r_target, const Variant &p_value) { gdnc::assign(r_target, p_value); }
HOT void hot_assign_int(Variant &r_target, int64_t p_value) { gdnc::assign(r_target, p_value); }
HOT void hot_assign_float(Variant &r_target, double p_value) { gdnc::assign(r_target, p_value); }
// `var item: String = items[i]`: the untyped value, a temporary, into the variable.
HOT void hot_assign_typed(Variant &r_target, Variant &p_value) { gdnc::assign_to_counted(r_target, gdnc::convert_discarded(p_value, Variant::STRING)); }
HOT void hot_clear(Variant &r_target) { gdnc::clear(r_target); }
// A temporary leaving its scope (every `const gdnc::LocalVariant a0{...}`).
HOT void hot_local_variant_end(gdnc::LocalVariant *p_value) { p_value->~LocalVariant(); }
HOT int64_t hot_to_int(const Variant &p_value) { return gdnc::to_int(p_value); }
HOT bool hot_to_bool(const Variant &p_value) { return gdnc::to_bool(p_value); }
HOT bool hot_booleanize(const Variant &p_value) { return gdnc::booleanize(p_value); }
HOT bool hot_is_null(const Variant &p_value) { return gdnc::is_null(p_value); }
HOT bool hot_is_int(const Variant &p_value) { return gdnc::can_convert_strict(p_value, Variant::INT); }
HOT GDExtensionObjectPtr hot_validated_object(const Variant &p_value) { return gdnc::validated_object(p_value); }
HOT void hot_assign_name_text(Variant &r_target, const Variant &p_name) { gdnc::assign_name_text(r_target, p_name); }

// Containers: Array and packed array elements, sizes, Dictionary reads.
HOT bool hot_array_get(const Variant &p_array, int64_t p_index, Variant &r_ret) { return gdnc::get_indexed(p_array, p_index, r_ret); }
HOT bool hot_array_get_int(const Variant &p_array, int64_t p_index, int64_t &r_value) { return gdnc::array_get(p_array, p_index, r_value); }
HOT bool hot_array_get_vector2(const Variant &p_array, int64_t p_index, Vector2 &r_value) { return gdnc::array_get(p_array, p_index, r_value); }
HOT bool hot_array_set(Variant &r_array, int64_t p_index, const Variant &p_value) { return gdnc::set_indexed(r_array, p_index, p_value); }
HOT int64_t hot_array_size(const Variant &p_array) { return gdnc::array_size(p_array); }
HOT void hot_iter_get_into(const Variant &p_container, const Variant &p_iter, Variant &r_variable, bool &r_valid) { gdnc::iter_get_into(p_container, p_iter, r_variable, r_valid); }
HOT bool hot_packed_loop_get(const gdnc::PackedLoop<PackedFloat64Array> &p_loop, const Variant &p_array, int64_t p_index, double &r_value) { return p_loop.get(p_array, p_index, r_value); }
HOT bool hot_packed_loop_set(const gdnc::PackedLoop<PackedFloat64Array> &p_loop, Variant &r_array, int64_t p_index, double p_value) { return p_loop.set(r_array, p_index, p_value); }
HOT bool hot_packed_float64_get(const Variant &p_array, int64_t p_index, double &r_value) { return gdnc::packed_get<PackedFloat64Array>(p_array, p_index, r_value); }
HOT bool hot_packed_float64_set(Variant &r_array, int64_t p_index, double p_value) { return gdnc::packed_set<PackedFloat64Array>(r_array, p_index, p_value); }
HOT bool hot_native_array_get(const gdnc::NativeArray<bool> &p_array, int64_t p_index, bool &r_value) { return p_array.get(p_index, r_value); }
HOT bool hot_native_array_set(gdnc::NativeArray<int64_t> &r_array, int64_t p_index, int64_t p_value) { return r_array.set(p_index, p_value); }
HOT bool hot_native_array_get_vector2i(const gdnc::NativeArray<Vector2i> &p_array, int64_t p_index, Vector2i &r_value) { return p_array.get(p_index, r_value); }
HOT bool hot_native_array_set_vector2i(gdnc::NativeArray<Vector2i> &r_array, int64_t p_index, Vector2i p_value) { return r_array.set(p_index, p_value); }
HOT void hot_native_array_fill_range(gdnc::NativeArray<int64_t> &r_array, int64_t p_from, int64_t p_to, int64_t p_step) {
	const bool fits = gdnc::range_fits(p_from, p_to, p_step, p_from, r_array.size());
	for (int64_t i = p_from; i < p_to; i = gdnc::wrap_add(i, p_step)) {
		r_array.set(i, 0, fits);
	}
}
HOT bool hot_dictionary_get(const Variant &p_dictionary, const Variant &p_key, const Variant &p_default, Variant &r_value) { return gdnc::dictionary_get(p_dictionary, p_key, p_default, r_value); }

HOT bool hot_packed_loop_try_set(const gdnc::PackedLoop<PackedInt32Array> &p_loop, int64_t p_index, int64_t p_value) {
	return p_loop.try_set(p_index, p_value);
}
HOT bool hot_ptrcall(gdnc::MethodBindCache &p_cache, const Variant &p_base, double &r_value) {
	return gdnc::ptrcall_method_bind(p_cache, p_base, nullptr, &r_value);
}
HOT bool hot_compare_literal(const Variant &p_value, const Variant &p_literal, Variant &r_result, std::atomic<uint32_t> &r_place) {
	return gdnc::compare_string_literal(Variant::OP_EQUAL, p_value, p_literal, r_result, r_place);
}
HOT bool hot_compare_name_literal(const Variant &p_value, const Variant &p_literal, Variant &r_result, std::atomic<uint32_t> &r_place) {
	return gdnc::compare_name_literal(Variant::OP_EQUAL, p_value, p_literal, r_result, r_place);
}

// A range loop's view of a packed array: written at every pass, or only read.
HOT double hot_packed_span_write(Variant &r_array, int64_t p_first, uint64_t p_length) {
	const gdnc::PackedLoop<PackedFloat64Array> span(r_array, p_first, p_length);
	return span.contains(p_first, p_length) ? span.load(uint64_t(p_first)) : 0.0;
}
HOT double hot_packed_span_read(const Variant &p_array, int64_t p_first, uint64_t p_length) {
	const gdnc::PackedLoop<PackedFloat64Array> span(p_array, gdnc::PackedReads());
	return span.contains(p_first, p_length) ? span.load(uint64_t(p_first)) : 0.0;
}

// Where a value of a known type lies in its Variant: read by every use of a container.
HOT const void *hot_internal_array(const Variant &p_value) { return gdnc::internal_value<Array>(p_value); }
HOT const void *hot_internal_packed(const Variant &p_value) { return gdnc::internal_value<PackedInt32Array>(p_value); }
HOT bool hot_native_property_get(gdnc::PropertyCache &p_cache, GDExtensionObjectPtr p_object, double &r_value) { return gdnc::get_native_property(p_cache, p_object, &r_value); }
HOT bool hot_own_property_get(gdnc::PropertyCache &p_cache, GDExtensionObjectPtr p_object, double &r_value) { return gdnc::get_own_native_property(p_cache, p_object, &r_value); }
