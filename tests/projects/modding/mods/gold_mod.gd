# An example mod: runs on the stock interpreter and calls the compiled game
# by name, so the game must keep its public names (docs/modding.md).
extends RefCounted


func init(api: Node) -> void:
	api.game.add_gold(5)
