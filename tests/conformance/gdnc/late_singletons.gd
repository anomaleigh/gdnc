# Every engine singleton an exported game has on every platform, read from
# compiled code (TextureStreaming, which the web lacks: platform_classes.gd).
# Some are freed after extensions are unloaded (unregister_core_types()
# frees Time, IP and ResourceUID after the GDExtension manager): compiled
# code must leave nothing of its own bound to any of them, or the engine
# calls into the unloaded library when it frees one, a crash at exit
# (seen on Windows).
extends Node


func test():
	var singletons: Array[Object] = [Performance, Engine, ProjectSettings, OS, Time, ClassDB,
			TextServerManager, NavigationServer2DManager, PhysicsServer2DManager,
			NavigationServer3DManager, PhysicsServer3DManager, NavigationMeshGenerator, IP,
			Geometry2D, Geometry3D, ResourceLoader, ResourceSaver, Marshalls, TranslationServer,
			Input, InputMap, EngineDebugger, GDExtensionManager, ResourceUID, WorkerThreadPool,
			ThemeDB, JavaClassWrapper, JavaScriptBridge, AccessibilityServer,
			AudioServer, CameraServer, DisplayServer, NativeMenu, RenderingServer,
			NavigationServer2D, NavigationServer3D, PhysicsServer2D, PhysicsServer3D, XRServer]
	var missing := singletons.filter(func(singleton): return singleton == null)
	print(singletons.size(), " ", missing.size())
	print(Time.get_datetime_string_from_unix_time(86400), " ", Time.get_ticks_msec() >= 0)
	print(ResourceUID.id_to_text(5), " ", IP.get_resolve_item_status(0))
	var held: Object = Time
	print(held.get_class(), " ", held == Time)
