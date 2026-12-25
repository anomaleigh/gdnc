# Names an editor-only class, as depended_failure_a.notest.gd: loaded by
# depended_failure_f.notest.gd alone, so that it fails there.
extends RefCounted


func base_name() -> String:
	return EditorInterface.get_base_control().name
