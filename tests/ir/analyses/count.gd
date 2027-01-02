# Emits the three scripts a few times and prints how many objects are left each time.
extends SceneTree


func _initialize() -> void:
	var compiler: Object = ClassDB.instantiate("GDNCCompiler")
	for i in 3:
		var error := str(compiler.call("emit_cpp", PackedStringArray(["res://base.gd", "res://left.gd", "res://right.gd"]), OS.get_cmdline_user_args()[0]))
		print("objects left: ", error if error else str(int(Performance.get_monitor(Performance.OBJECT_COUNT))))
	quit()
