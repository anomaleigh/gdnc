# Engine classes and singletons only some platforms' export templates have:
# a script naming one does not load where the engine lacks it, as one naming
# an editor-only class does not. LightmapperRD is in no template; OpenXR is
# not in the web's, iOS's and visionOS's, WebXR not in visionOS's, and
# RenderingDevice and TextureStreaming not in the web's, so what loads
# depends on where the test runs.
func test():
	for path in ["res://gdnc/platform_class_lightmapper.notest.gd", "res://gdnc/platform_class_openxr.notest.gd",
			"res://gdnc/platform_class_webxr.notest.gd", "res://gdnc/platform_class_rendering_device.notest.gd",
			"res://gdnc/platform_class_streaming.notest.gd", "res://gdnc/platform_class_two.notest.gd"]:
		var script = load(path)
		print(path.get_file(), " ", script == null)
		if script != null:
			print(script.can_instantiate())
			if script.can_instantiate():
				print(script.new().answer())
