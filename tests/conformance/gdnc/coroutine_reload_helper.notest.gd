# Coroutines of a script that is reloaded while they wait
# (coroutine_reload.gd).
extends RefCounted


class Inner:
	static func wait_inner(sig: Signal, log_lines: Array) -> void:
		await sig
		log_lines.append("inner resumed")


static func wait_static(sig: Signal, log_lines: Array) -> String:
	await sig
	log_lines.append("static resumed")
	return "static done"


func wait_member(sig: Signal, log_lines: Array) -> void:
	await sig
	log_lines.append("member resumed")
