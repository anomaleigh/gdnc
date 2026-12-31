// A GDExtension with one class, ADDON_CLASS (a ADDON_PARENT), whose get()
// answers `rotation` with 42, for tools/property_sites_check.py.

#include "gdextension_interface.h"

#include <stdint.h>
#include <string.h>

static GDExtensionInterfaceStringNameNewWithLatin1Chars string_name_new;
static GDExtensionInterfaceClassdbConstructObject2 construct_object;
static GDExtensionInterfaceObjectSetInstance set_instance;
static GDExtensionInterfaceVariantGetPtrDestructor get_destructor;
static GDExtensionInterfaceClassdbRegisterExtensionClass4 register_class;
static GDExtensionInterfaceClassdbUnregisterExtensionClass unregister_class;
static GDExtensionVariantFromTypeConstructorFunc from_float;
static GDExtensionClassLibraryPtr library;

static void *class_name, *parent_name; // StringNames: one pointer each.
static int instance_data; // The class has no state: every instance shares this.
static void *rotation_name;

static GDExtensionObjectPtr create_instance(void *p_userdata, GDExtensionBool p_notify) {
	(void)p_userdata;
	(void)p_notify;
	GDExtensionObjectPtr object = construct_object(&parent_name);
	set_instance(object, &class_name, &instance_data);
	return object;
}

static void free_instance(void *p_userdata, GDExtensionClassInstancePtr p_instance) {
	(void)p_userdata;
	(void)p_instance;
}

// Answers `rotation` itself, before the engine class's getter is asked.
static GDExtensionBool get_property(GDExtensionClassInstancePtr p_instance, GDExtensionConstStringNamePtr p_name, GDExtensionVariantPtr r_ret) {
	(void)p_instance;
	if (memcmp(p_name, &rotation_name, sizeof(rotation_name)) != 0) {
		return 0;
	}
	double answer = 42.0;
	from_float(r_ret, &answer);
	return 1;
}

static void initialize(void *p_userdata, GDExtensionInitializationLevel p_level) {
	(void)p_userdata;
	if (p_level != GDEXTENSION_INITIALIZATION_SCENE) {
		return;
	}
	GDExtensionClassCreationInfo4 info;
	memset(&info, 0, sizeof(info));
	info.is_exposed = 1;
	info.create_instance_func = create_instance;
	info.free_instance_func = free_instance;
	info.get_func = get_property;
	register_class(library, &class_name, &parent_name, &info);
}

static void deinitialize(void *p_userdata, GDExtensionInitializationLevel p_level) {
	(void)p_userdata;
	if (p_level != GDEXTENSION_INITIALIZATION_SCENE) {
		return;
	}
	unregister_class(library, &class_name);
	get_destructor(GDEXTENSION_VARIANT_TYPE_STRING_NAME)(&class_name);
	get_destructor(GDEXTENSION_VARIANT_TYPE_STRING_NAME)(&parent_name);
	get_destructor(GDEXTENSION_VARIANT_TYPE_STRING_NAME)(&rotation_name);
}

#if defined(_WIN32)
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
GDExtensionBool late_addon_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	library = p_library;
	string_name_new = (GDExtensionInterfaceStringNameNewWithLatin1Chars)p_get_proc_address("string_name_new_with_latin1_chars");
	construct_object = (GDExtensionInterfaceClassdbConstructObject2)p_get_proc_address("classdb_construct_object2");
	set_instance = (GDExtensionInterfaceObjectSetInstance)p_get_proc_address("object_set_instance");
	get_destructor = (GDExtensionInterfaceVariantGetPtrDestructor)p_get_proc_address("variant_get_ptr_destructor");
	register_class = (GDExtensionInterfaceClassdbRegisterExtensionClass4)p_get_proc_address("classdb_register_extension_class4");
	unregister_class = (GDExtensionInterfaceClassdbUnregisterExtensionClass)p_get_proc_address("classdb_unregister_extension_class");
	from_float = ((GDExtensionInterfaceGetVariantFromTypeConstructor)p_get_proc_address("get_variant_from_type_constructor"))(GDEXTENSION_VARIANT_TYPE_FLOAT);
	string_name_new(&rotation_name, "rotation", 0);
	string_name_new(&class_name, ADDON_CLASS, 0);
	string_name_new(&parent_name, ADDON_PARENT, 0);
	r_initialization->minimum_initialization_level = GDEXTENSION_INITIALIZATION_SCENE;
	r_initialization->userdata = NULL;
	r_initialization->initialize = initialize;
	r_initialization->deinitialize = deinitialize;
	return 1;
}
