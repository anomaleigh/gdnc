# GDNC on Windows: the editor checklist

What a game developer on Windows does with GDNC, checked by hand on
Windows 11 x86-64, in about 30 minutes, for each release (candidate
first). It needs the published release: it checks the release's addon
and the toolchain download too. The exported games themselves are checked
test by test by `conformance.py --target windows-x86_64` and
`windows-x86_32`, in debug and with `--release`; this checks the editor
side.

It needs Git, Python 3 and nothing else. Write down anything that differs
from what a step says, with the exact message, and bring back the files
the last step names. The commands are for PowerShell.

## Setup

1. Download Godot 4.8 stable for Windows, 64-bit, not .NET
   (`Godot_v4.8-stable_win64.exe.zip`, the version the README names),
   and unzip it to `C:\gdnc-test\godot\`. It holds two programs; use the
   one ending in `_console.exe`.
2. Get the tour project, without its development library list (the addon
   brings its own):

   ```
   cd C:\gdnc-test
   git clone --depth 1 https://github.com/anomaleigh/gdnc
   Copy-Item -Recurse gdnc\tests\projects\tour tour
   Remove-Item -Recurse tour\bin
   ```

3. From the release's page on GitHub, download
   `gdnc-addon-4.8.stable.zip` and unzip it into `C:\gdnc-test\tour\`, so
   that `C:\gdnc-test\tour\addons\gdnc\` exists.
4. Start the editor on the project, with everything it prints saved in
   `editor.txt` (the command returns when the editor closes):

   ```
   cmd /c "godot\Godot_v4.8-stable_win64_console.exe --editor --path tour > editor.txt 2>&1"
   ```

5. In the editor: Editor > Manage Export Templates > Download and Install.

## Checks

1. **The addon loads.** The **Run Compiled** button, a play icon with a
   lightning bolt (its tooltip says Run Compiled), is in the top-right
   toolbar, next to Godot's run buttons, and the Output panel shows no
   error that names GDNC.
2. **Interpreted run.** Press F5 (Run Project). The game prints its lines
   into the Output panel, ending with `tour: done`, and closes itself.
3. **Run Compiled.** Press Run Compiled. The first time, it downloads the
   toolchain (about 165 MB, then 35 MB for Windows games): the Output panel
   shows `GDNC: downloading` lines, `GDNC: compiling the project...`,
   `GDNC: compiled the project in` some seconds, then `GDNC: running the
   project compiled.` The game runs and closes itself; its lines go to the
   Output panel, as with F5.
4. **Run Compiled again.** No `GDNC: downloading` lines this time, and the
   build is quicker. Then press F5 and, while that game is still running,
   Run Compiled: the running game stops, and the compiled one runs (no
   `cannot move the new library` error: Windows cannot replace a library
   a running game holds).
5. **Debug export.** Project > Export > Add... > Windows Desktop. Leave
   **GDNC > Compile Scripts** on, click Export Project, keep **Export With
   Debug** ticked, and export to `C:\gdnc-test\out\debug\tour.exe`.
   As soon as **Compiling scripts...** appears, click the exposed part of
   the Export window or the file dialog if it is still visible. The GDNC
   window stays in front with Cancel accessible. After compilation and
   export finish, the Export window accepts clicks again. The
   Output panel shows `GDNC: compiling scripts for windows-x86_64
   (template_debug), build key ...`, then `GDNC: compiled scripts for
   windows-x86_64 in` some seconds, and the folder holds `tour.exe`,
   `tour.pck` and `libgdnc.windows.template_debug.x86_64.dll`.
6. **Release export.** Export again with **Export With Debug** unticked,
   to `C:\gdnc-test\out\release\tour.exe`: `(template_release)` this
   time, and `libgdnc.windows.template_release.x86_64.dll`.
7. **Run both exports,** each with its output saved:

   ```
   cmd /c "out\debug\tour.exe --headless > debug.txt 2>&1"
   cmd /c "out\release\tour.exe --headless > release.txt 2>&1"
   ```

8. **Compare** them with what the tour must print:

   ```
   python gdnc\tools\compare_output.py debug.txt release.txt
   ```

   It prints `PASS` for each file, or the lines that differ.
9. **Restart the editor.** Close it, then start it again with the command
   of setup step 4, writing `editor2.txt` instead. It opens without errors,
   and Run Compiled still works without downloading.
10. **A first export from the command line ends cleanly.** Close the editor,
    then export without Godot's export cache, twice:

    ```
    foreach ($n in 1, 2) {
      Remove-Item -Recurse -Force tour\.godot\exported
      cmd /c "godot\Godot_v4.8-stable_win64_console.exe --headless --path tour --export-release ""Windows Desktop"" C:\gdnc-test\out\release\tour.exe > export$n.txt 2>&1"
      $LASTEXITCODE
    }
    ```

    Each prints `0`. (`-1073741819` is 0xC0000005, the crash on exit of
    1.0.0-rc5.)

## Bring back

`editor.txt`, `editor2.txt`, `debug.txt`, `release.txt`, `export1.txt`,
`export2.txt`, and notes on any step that did not go as written.
