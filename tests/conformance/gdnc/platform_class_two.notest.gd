# Names classes of two groups: either may be missing without the other.
extends RefCounted


func answer():
	return [OpenXRInterface.HAND_LEFT, RenderingDevice.DEVICE_TYPE_OTHER]
