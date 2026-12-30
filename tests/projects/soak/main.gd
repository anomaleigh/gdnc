# Physics and networking together, for tools/soak_check.py: bodies made and
# freed every physics frame, and four peers of one game exchanging RPCs over
# ENet on this computer. Prints the object count every second (OBJECTS), and
# what happened at the end (DONE), so that the check knows the test ran.
extends Node

const BODY := preload("res://body.tscn")
const BODIES_PER_FRAME := 5
var port := 0
var seconds := 10
var next_report := 1
var frames := 0
var peers: Array[SoakPeer] = []
var world := Node3D.new()


func _ready() -> void:
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("port="): port = int(argument)
		if argument.begins_with("seconds="): seconds = int(argument)
	seed(1)
	add_child(world)
	for i in 4:
		add_peer(i)


func add_peer(i: int) -> void:
	var side := Node.new()
	side.name = "Side%d" % i
	add_child(side)
	var api := SceneMultiplayer.new()
	get_tree().set_multiplayer(api, side.get_path())
	var enet := ENetMultiplayerPeer.new()
	# This computer only: another address makes macOS's firewall ask.
	enet.set_bind_ip("127.0.0.1")
	var error := enet.create_server(port, 3) if i == 0 else enet.create_client("127.0.0.1", port)
	if error != OK:
		print("NETWORK ERROR ", error)
		return
	api.multiplayer_peer = enet
	api.peer_connected.connect(func(id: int) -> void: peers[i].positions[id] = Vector3.ZERO)
	var peer := SoakPeer.new()
	peer.name = "Peer"
	peers.append(peer)
	side.add_child(peer)


func _physics_process(_delta: float) -> void:
	frames += 1
	for i in BODIES_PER_FRAME:
		var body: SoakBody = BODY.instantiate()
		body.position = Vector3(randf() * 4, randf() * 4, randf() * 4)
		world.add_child(body)
	var data := {}
	for body: Node3D in world.get_children():
		data[data.size()] = body.position
	for peer in peers:
		if not peer.multiplayer.get_peers().is_empty():
			peer.state.rpc(data)
			if frames % 10 == 0:
				peer.question(frames)
	if Time.get_ticks_msec() >= next_report * 1000:
		next_report += 1
		print("OBJECTS ", int(Performance.get_monitor(Performance.OBJECT_COUNT)))
	if Time.get_ticks_msec() >= seconds * 1000:
		print("DONE bodies %d hits %d states %d answers %d" % [SoakBody.made, SoakBody.struck_count,
			peers.map(func(peer: SoakPeer) -> int: return peer.states).min(), peers.map(func(peer: SoakPeer) -> int: return peer.answers).min()])
		get_tree().quit()
