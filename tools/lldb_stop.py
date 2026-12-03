#!/usr/bin/env python3
"""Run a program under lldb to a breakpoint on FILE:LINE and print where it stopped.

The library's symbols (its dSYM) are added before the run: lldb finds a
dSYM by itself only through Spotlight, which does not index every folder
(a checkout on ~/Desktop may be one). lldb is driven through its Python API
in synchronous mode, as tools/profiler.py does: `lldb --batch` stalls once
a breakpoint is hit, leaving the program stopped.

Prints `stopped at FILE:LINE` and the first frames, or `did not stop`
with the process state. The program is killed either way, also when it
neither stops nor exits within the timeout.

Usage:
    python3 tools/lldb_stop.py PROGRAM LIBRARY DSYM FILE LINE [--timeout SECONDS] [-- ARGS...]
"""

import argparse
import sys
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from profiler import import_lldb  # noqa: E402


def main():
    arguments, program_args = sys.argv[1:], []
    if "--" in arguments:
        cut = arguments.index("--")
        arguments, program_args = arguments[:cut], arguments[cut + 1:]
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("program")
    parser.add_argument("library")
    parser.add_argument("dsym")
    parser.add_argument("file")
    parser.add_argument("line", type=int)
    parser.add_argument("--timeout", type=float, default=300)
    args = parser.parse_args(arguments)

    lldb = import_lldb()
    debugger = lldb.SBDebugger.Create()
    debugger.SetAsync(False)
    target = debugger.CreateTarget(args.program)
    interpreter = debugger.GetCommandInterpreter()
    for command in (f'target modules add "{args.library}"', f'target symbols add "{args.dsym}"'):
        result = lldb.SBCommandReturnObject()
        interpreter.HandleCommand(command, result)
        if not result.Succeeded():
            print(f"did not stop: `{command}` failed: {result.GetError().strip()}")
            return 1
    breakpoint = target.BreakpointCreateByLocation(args.file, args.line)
    if breakpoint.GetNumLocations() == 0:
        print(f"did not stop: no code at {args.file}:{args.line} in {args.library}")
        return 1

    # Stopped at entry first, so the process exists for the timer to kill.
    launch = lldb.SBLaunchInfo(program_args)
    launch.SetLaunchFlags(lldb.eLaunchFlagStopAtEntry)
    # Not a protected folder such as ~/Desktop, where macOS would hold the
    # program for a permission prompt: the folder holding its app bundle.
    program = Path(args.program).resolve()
    bundle = next((parent for parent in program.parents if parent.suffix == ".app"), None)
    launch.SetWorkingDirectory(str((bundle or program).parent))
    error = lldb.SBError()
    process = target.Launch(launch, error)
    if not error.Success():
        print(f"did not stop: launch failed: {error.GetCString()}")
        return 1
    timer = threading.Timer(args.timeout, process.Kill)
    timer.start()
    try:
        process.Continue()
        thread = process.GetSelectedThread()
        if process.GetState() != lldb.eStateStopped or thread.GetStopReason() != lldb.eStopReasonBreakpoint:
            print(f"did not stop: process state {debugger.StateAsCString(process.GetState())}")
            return 1
        entry = thread.GetFrameAtIndex(0).GetLineEntry()
        print(f"stopped at {entry.GetFileSpec().GetFilename()}:{entry.GetLine()}")
        for frame in list(thread)[:4]:
            frame_entry = frame.GetLineEntry()
            print(f"  {frame.GetFunctionName()} ({frame_entry.GetFileSpec().GetFilename()}:{frame_entry.GetLine()})")
        return 0
    finally:
        timer.cancel()
        process.Kill()
        lldb.SBDebugger.Destroy(debugger)


if __name__ == "__main__":
    sys.exit(main())
