// A GDExtension that only the editor loads, for the conformance tests of
// scripts naming an add-on's class or singleton where the add-on is missing
// (tests/conformance/gdnc/addon_missing.gd): its .gdextension names a
// library for the editor only, and the conformance exports leave it out, as
// a platform the add-on's library does not support has none.
// tools/conformance.py builds it with zig. It registers GDNCTestAddon (an
// Object with the constant ANSWER) and one instance of it as the singleton
// GDNCTestAddonSingleton.

#include "gdextension_interface.h"

#include <stdint.h>
#include <string.h>

static GDExtensionInterfaceStringNameNewWithLatin1Chars string_name_new;
static GDExtensionInterfaceClassdbConstructObject2 construct_object;
static GDExtensionInterfaceObjectSetInstance set_instance;
static GDExtensionInterfaceObjectDestroy object_destroy;
static GDExtensionInterfaceGlobalGetSingleton get_singleton;
static GDExtensionInterfaceClassdbGetMethodBind get_method_bind;
static GDExtensionInterfaceObjectMethodBindPtrcall ptrcall;
static GDExtensionInterfaceVariantGetPtrDestructor get_destructor;
static GDExtensionInterfaceClassdbRegisterExtensionClass4 register_class;
static GDExtensionInterfaceClassdbRegisterExtensionClassIntegerConstant register_constant;
static GDExtensionInterfaceClassdbUnregisterExtensionClass unregister_class;
static GDExtensionClassLibraryPtr library;

// StringNames: one pointer each.
static void *class_name, *parent_name, *constant_name, *enum_name, *singleton_name, *engine_name, *register_name, *unregister_name;
static GDExtensionObjectPtr singleton;
static int instance_data; // The class has no state: every instance shares this.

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

static void call_engine(void *p_method, uint64_t p_hash, const GDExtensionConstTypePtr *p_args) {
	GDExtensionMethodBindPtr bind = get_method_bind(&engine_name, p_method, (GDExtensionInt)p_hash);
	ptrcall(bind, get_singleton(&engine_name), p_args, NULL);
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
	register_class(library, &class_name, &parent_name, &info);
	register_constant(library, &class_name, &enum_name, &constant_name, 42, 0);
	singleton = construct_object(&class_name);
	const GDExtensionConstTypePtr args[2] = { &singleton_name, &singleton };
	call_engine(&register_name, 965313290, args); // Engine.register_singleton()
}

static void destroy_name(void **p_name) {
	get_destructor(GDEXTENSION_VARIANT_TYPE_STRING_NAME)(p_name);
}

static void deinitialize(void *p_userdata, GDExtensionInitializationLevel p_level) {
	(void)p_userdata;
	if (p_level != GDEXTENSION_INITIALIZATION_SCENE) {
		return;
	}
	const GDExtensionConstTypePtr args[1] = { &singleton_name };
	call_engine(&unregister_name, 3304788590u, args); // Engine.unregister_singleton()
	object_destroy(singleton);
	unregister_class(library, &class_name);
	void **names[] = { &class_name, &parent_name, &constant_name, &enum_name, &singleton_name, &engine_name, &register_name, &unregister_name };
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		destroy_name(names[i]);
	}
}

#if defined(_WIN32)
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
GDExtensionBool gdnc_test_addon_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	library = p_library;
	string_name_new = (GDExtensionInterfaceStringNameNewWithLatin1Chars)p_get_proc_address("string_name_new_with_latin1_chars");
	construct_object = (GDExtensionInterfaceClassdbConstructObject2)p_get_proc_address("classdb_construct_object2");
	set_instance = (GDExtensionInterfaceObjectSetInstance)p_get_proc_address("object_set_instance");
	object_destroy = (GDExtensionInterfaceObjectDestroy)p_get_proc_address("object_destroy");
	get_singleton = (GDExtensionInterfaceGlobalGetSingleton)p_get_proc_address("global_get_singleton");
	get_method_bind = (GDExtensionInterfaceClassdbGetMethodBind)p_get_proc_address("classdb_get_method_bind");
	ptrcall = (GDExtensionInterfaceObjectMethodBindPtrcall)p_get_proc_address("object_method_bind_ptrcall");
	get_destructor = (GDExtensionInterfaceVariantGetPtrDestructor)p_get_proc_address("variant_get_ptr_destructor");
	register_class = (GDExtensionInterfaceClassdbRegisterExtensionClass4)p_get_proc_address("classdb_register_extension_class4");
	register_constant = (GDExtensionInterfaceClassdbRegisterExtensionClassIntegerConstant)p_get_proc_address("classdb_register_extension_class_integer_constant");
	unregister_class = (GDExtensionInterfaceClassdbUnregisterExtensionClass)p_get_proc_address("classdb_unregister_extension_class");
	string_name_new(&class_name, "GDNCTestAddon", 0);
	string_name_new(&parent_name, "Object", 0);
	string_name_new(&constant_name, "ANSWER", 0);
	string_name_new(&enum_name, "", 0);
	string_name_new(&singleton_name, "GDNCTestAddonSingleton", 0);
	string_name_new(&engine_name, "Engine", 0);
	string_name_new(&register_name, "register_singleton", 0);
	string_name_new(&unregister_name, "unregister_singleton", 0);
	r_initialization->minimum_initialization_level = GDEXTENSION_INITIALIZATION_SCENE;
	r_initialization->userdata = NULL;
	r_initialization->initialize = initialize;
	r_initialization->deinitialize = deinitialize;
	return 1;
}
