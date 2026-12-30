# One player: sends every body's position each frame, and asks questions it awaits.
class_name SoakPeer extends Node

class Packet:
	var from: int
	var data: Dictionary

var states := 0
var answers := 0
var last: Packet
var positions: Dictionary[int, Vector3] = {}
signal answered(id: int)

@rpc("any_peer", "call_remote", "unreliable")
func state(data: Dictionary) -> void:
	var packet := Packet.new()
	packet.from = multiplayer.get_remote_sender_id()
	packet.data = data
	last = packet
	states += 1
	for id: int in data:
		positions[id] = data[id]

@rpc("any_peer", "call_remote", "reliable")
func ask(id: int, extra: Array) -> void:
	if last:
		last.data["extra"] = extra
	answer.rpc_id(multiplayer.get_remote_sender_id(), id)

@rpc("any_peer", "call_remote", "reliable")
func answer(id: int) -> void:
	answered.emit(id)

func question(id: int) -> void:
	ask.rpc(id, [id, "text", Vector3.ONE])
	await answered
	answers += 1
