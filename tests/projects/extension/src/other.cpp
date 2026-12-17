// A class whose methods return every type the engine keeps on the heap.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/variant.hpp>

using namespace godot;

class Other : public RefCounted {
	GDCLASS(Other, RefCounted)

protected:
	static void _bind_methods() {
		ClassDB::bind_method(D_METHOD("get_dictionary"), &Other::get_dictionary);
		ClassDB::bind_method(D_METHOD("get_array"), &Other::get_array);
		ClassDB::bind_method(D_METHOD("get_path"), &Other::get_path);
		ClassDB::bind_method(D_METHOD("get_text"), &Other::get_text);
		ClassDB::bind_method(D_METHOD("get_name"), &Other::get_name);
		ClassDB::bind_method(D_METHOD("get_callable"), &Other::get_callable);
		ClassDB::bind_method(D_METHOD("get_bytes"), &Other::get_bytes);
		ClassDB::bind_static_method("Other", D_METHOD("make_dictionary"), &Other::make_dictionary);
		ClassDB::bind_method(D_METHOD("get_state"), &Other::get_dictionary);
		ClassDB::bind_method(D_METHOD("set_state", "state"), &Other::set_state);
		ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "state"), "set_state", "get_state");
	}

public:
	Dictionary get_dictionary() const { return make_dictionary(); }
	Array get_array() const { return Array::make(1, 2); }
	NodePath get_path() const { return NodePath("a/b:c"); }
	String get_text() const { return "text"; }
	StringName get_name() const { return "name"; }
	Callable get_callable() const { return Callable(const_cast<Other *>(this), "get_text"); }
	PackedByteArray get_bytes() const { return String("ab").to_utf8_buffer(); }
	static Dictionary make_dictionary() {
		Dictionary result;
		result["a"] = 1;
		return result;
	}
	void set_state(const Dictionary &p_state) {}
};

static void initialize(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		GDREGISTER_CLASS(Other);
	}
}

static void uninitialize(ModuleInitializationLevel p_level) {}

extern "C" GDExtensionBool GDE_EXPORT other_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init(p_get_proc_address, p_library, r_initialization);
	init.register_initializer(initialize);
	init.register_terminator(uninitialize);
	init.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init.init();
}
