// Part of gdnc_runtime.h: assignments, and native reference counting.

#include "gdnc_runtime_internal.h"

#include "gdnc_instance.h"

#include <godot_cpp/core/gdextension_interface_loader.hpp>

#include <cstring>

using namespace godot;

namespace gdnc {

void assign_name_text_engine(Variant &r_target, const Variant &p_name) {
	assign(r_target, String(*internal_pointer<StringName>(p_name)));
}

bool is_shared(const Variant &p_value) {
	// A copy of Variant::is_type_shared() (core/variant/variant.cpp).
	switch (type_of(p_value)) {
		case Variant::OBJECT:
		case Variant::DICTIONARY:
		case Variant::ARRAY:
		case Variant::PACKED_BYTE_ARRAY:
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
		case Variant::PACKED_STRING_ARRAY:
		case Variant::PACKED_VECTOR2_ARRAY:
		case Variant::PACKED_VECTOR3_ARRAY:
		case Variant::PACKED_COLOR_ARRAY:
		case Variant::PACKED_VECTOR4_ARRAY:
			return true;
		default:
			return false;
	}
}

// Native reference counting of Strings, StringNames, NodePaths and packed
// arrays.

bool add_shared_reference(const Variant &p_value, Variant::Type p_type, uint32_t p_minimum, int32_t p_delta) {
	return add_shared_count(p_value, p_type, p_minimum, p_delta);
}

void destroy_variant_native(GDExtensionVariantPtr p_self) {
	const Variant &value = *static_cast<const Variant *>(p_self);
	if (!add_shared_reference(value, type_of(value), 2, -1)) {
		gdextension_interface::variant_destroy(p_self);
	}
}

// Until check_shared_refcounts() (the engine's function is not known
// before the extension initialises).
static void destroy_variant_engine(GDExtensionVariantPtr p_self) {
	gdextension_interface::variant_destroy(p_self);
}

GDExtensionInterfaceVariantDestroy destroy_variant[Variant::VARIANT_MAX] = {};
static const bool destroy_variant_filled = [] {
	for (GDExtensionInterfaceVariantDestroy &destroy : destroy_variant) {
		destroy = destroy_variant_engine;
	}
	return true;
}();

void release_counted(Variant &r_target) {
	if (is_trivial(type_of(r_target))) {
		write_nil(r_target); // Vectors, colors...: nothing to release.
		return;
	}
	release(r_target);
}

// assign() for values with reference counts: in place when the only counts
// involved are objects' and containers' (try_copy_reference()), or Strings',
// StringNames', NodePaths' and packed arrays' (assign_other()). As the
// engine's assignment: the same object or container again changes nothing;
// the new value is referenced before the old one is released.
void assign_counted(Variant &r_target, const Variant &p_value) {
	const Variant::Type target_type = type_of(r_target);
	const Variant::Type value_type = type_of(p_value);
	if (is_trivial(target_type) && is_trivial(value_type)) {
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(Variant)); // Vectors, colors...: a plain copy too.
		return;
	}
	// A value held behind a pointer, into a Variant already holding one of
	// its type: copied into its storage, as the engine's Variant::operator=()
	// does, where godot-cpp's freed it and allocated another.
	if (target_type == value_type) {
		switch (value_type) {
			case Variant::TRANSFORM2D:
				*internal_pointer<Transform2D>(r_target) = *internal_pointer<Transform2D>(p_value);
				return;
			case Variant::AABB:
				*internal_pointer<AABB>(r_target) = *internal_pointer<AABB>(p_value);
				return;
			case Variant::BASIS:
				*internal_pointer<Basis>(r_target) = *internal_pointer<Basis>(p_value);
				return;
			case Variant::TRANSFORM3D:
				*internal_pointer<Transform3D>(r_target) = *internal_pointer<Transform3D>(p_value);
				return;
			case Variant::PROJECTION:
				*internal_pointer<Projection>(r_target) = *internal_pointer<Projection>(p_value);
				return;
			default:
				break;
		}
	}
	// An object's ID, or a container's data pointer. Likewise a String's,
	// StringName's, NodePath's or packed array's data: the same value, which
	// the engine's assignment would unreference and reference again.
	if (target_type == value_type && (value_type == Variant::OBJECT || is_container(value_type)) && object_id_of(r_target) == object_id_of(p_value)) {
		return;
	}
	if (target_type == value_type && is_shared_counted(value_type) && held_pointer(r_target) == held_pointer(p_value)) {
		return;
	}
	if (try_copy_reference(p_value, value_type)) {
		alignas(Variant) uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_target._native_ptr(), sizeof(old));
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(old));
		release(*reinterpret_cast<Variant *>(old));
		return;
	}
	assign_other(r_target, p_value);
}

void assign_other(Variant &r_target, const Variant &p_value) {
	const Variant::Type type = type_of(p_value);
	if (is_shared_counted(type) && add_shared_reference(p_value, type, 1, 1)) {
		alignas(Variant) uint8_t old[sizeof(Variant)];
		std::memcpy(old, r_target._native_ptr(), sizeof(old));
		std::memcpy(r_target._native_ptr(), p_value._native_ptr(), sizeof(old));
		release(*reinterpret_cast<Variant *>(old));
		return;
	}
	r_target = p_value;
}
template <typename T>
static bool construct_scalar_through_engine(Variant::Type p_type, const Variant &p_value, T &r_value, String &r_error) {
	const Variant *args[] = { &p_value };
	LocalVariant ret;
	if (!construct_call(p_type, args, 1, ret.get(), r_error)) {
		return false;
	}
	r_value = ret.get();
	return true;
}
bool construct_scalar_engine(const Variant &p_value, int64_t &r_value, String &r_error) {
	return construct_scalar_through_engine(Variant::INT, p_value, r_value, r_error);
}
bool construct_scalar_engine(const Variant &p_value, double &r_value, String &r_error) {
	return construct_scalar_through_engine(Variant::FLOAT, p_value, r_value, r_error);
}
bool construct_scalar_engine(const Variant &p_value, bool &r_value, String &r_error) {
	return construct_scalar_through_engine(Variant::BOOL, p_value, r_value, r_error);
}

void object_result_engine(GDExtensionObjectPtr p_object, bool p_owned, Variant &r_value) {
	if (p_owned) {
		struct ObjData {
			uint64_t id;
			GDExtensionObjectPtr object;
		};
		write_trivial(r_value, Variant::OBJECT, ObjData{ gdextension_interface::object_get_instance_id(p_object), p_object });
		return;
	}
	static const GDExtensionVariantFromTypeConstructorFunc construct = gdextension_interface::get_variant_from_type_constructor(GDEXTENSION_VARIANT_TYPE_OBJECT);
	construct(r_value._native_ptr(), &p_object);
}

} // namespace gdnc
