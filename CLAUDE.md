# GDNC

Before any change, read the Rules section of [CONTRIBUTING.md](CONTRIBUTING.md#rules)
and follow it: GDNC must behave exactly as GDScript does, never run slower
than the interpreter, and keep every copy of engine behaviour watched for
Godot upgrades. Copying engine code or reading engine memory for speed
needs a gain of at least 10 % on the pattern it targets. CONTRIBUTING.md
also lists the checks each kind of change needs;
[docs/architecture.md](docs/architecture.md) explains the parts.
