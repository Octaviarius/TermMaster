# Evidence and reproduction

## Recorded environment

- Source `284db50` on dev. Windows 11 x64, MSVC 19.44, Qt 6.12.0, CMake 3.30.5, Ninja Release. Fixture runs used a configured desktop tree with all 73 CTest suites enabled. The preset alone does not turn them all on.
- [Environment instructions](../development-environment.md) cover the ignored local PowerShell export script. The project already had dependencies and kits. No package install, driver, elevation request or external application connection was needed. Local loopback tests and isolated helper processes form part of the suite. Reference research used public documentation separately.
- Python host examples used [Python 3.14.4](benchmarks/LineflowEnvironment.json) through the repository test client. CodeflowProfile and the embedded comparison used the configured 3.13 interpreter. Data files exclude user-specific interpreter and SDK paths.
- [Clean Release CTest](benchmarks/Tests.csv) passed **73 of 73 suites in 122.84 s**. This counts executables or suite entries. QtTest can skip optional cases inside passing entries. The initial capture-enabled run passed 72 of 73. A focused normal AppTests rerun passed in 38.22 s before the clean full rerun.
- A separate native Windows run at each of 100%, 125%, 150% and 200% returned QtTest totals of 8/8 AppTests, 4/4 TerminalProcessingTests and 3/3 LineflowEditorTests including setup/cleanup. Another 100% run passed 12/12 lifecycle, shortcuts, settings, help, retry and node-removal cases including setup/cleanup. Native processing and Codeflow captures passed separately.
- All 10 Python and 10 native transformations were verified again during review. All four Qt SVG atlases were reproduced byte-for-byte. The static scan covers production .cpp files only.

## Optional capture and diagnostic failures

**V-01, reproduced.** The opt-in `TERMASTER_INPLACE_CAPTURE` path exited with Windows access violation 0xc0000005 when run alone. Four combined scale runs stopped in the same case after the processing strip was saved and before InplaceEditor.png. The combined offscreen suite exited 0xc0000374, which is not independently attributed to one assertion. A separate local CDB run reached a first-chance access violation in `Qt6Widgets!QWidget::grab+0x4c` called by AppTests. Release symbols did not resolve the exact calling source line. No dump, user paths or process memory are included.

The [fixture](../../tools/tests/App/AppTests.cpp#L6636) closes an editor, clicks to open again, looks it up by object name, processes events and grabs via a raw pointer. [The panel](../../src/App/src/Gui/Terminal/TerminalProcessingPanel.cpp#L452) raises an existing editor and sets WA_DeleteOnClose on creation at 555. Deferred deletion during the pump is a plausible explanation. It remains a hypothesis until an identity/lifetime probe confirms it. Check destruction with QPointer before reopening, and assert visibility and identity after events. This capture crash has **not** been established in ordinary interactive operation.

**V-02, reproduced separately.** With `TERMASTER_COMMAND_CAPTURE` set to a Buffered.png path, [bufferedCommandSubmission](../../tools/tests/App/AppTests.cpp#L5070) starts periodic sending in a synthetic fixture and expects commandStop to be hidden. The assertion returned false, isolated exit status 1. Confirm the intended visible Stop affordance before updating a fixture. The two tests without capture passed together (four passes including setup/cleanup). A normal release suite would miss both optional branches.

**V-03, reproduced.** The documented standalone ProcessingProfile link failed with 39 unresolved symbols involving Qt Help after Core linked HelpBrowser. Passing Qt6Help.lib at configure time fixed the diagnostic build. No production CMake target was changed. The optional benchmark graph gained AuditProfile.

## Commands

Use PowerShell 7 from the checkout root and the configured kit. Keep all generated output disposable. About 5 GiB of process commit was observed at the largest default workload. Run the short-history case first on constrained machines. Do not mix flags or run timing probes concurrently for acceptance.

```powershell
. .\.vscode\ExportEnvironment.ps1
$b = "build/Desktop_Qt_6_12_0_MSVC2022_64bit-Release"
$env:PYTHONDONTWRITEBYTECODE = "1"
# For a fresh tree use the same local toolchain and enable all opted-in suites.
$tests = 'PLUGIN ACTION PATH SETTINGS COMMAND APP WORKSPACE SESSION SCHEMA TERMINAL CONSOLE SOCKET COMMAND_INPUT PROCESSING LOGGING HELP'.Split(' ')
$flags = $tests | ForEach-Object { "-DTERMASTER_BUILD_$($_)_TESTS=ON" }
cmake --preset Desktop_Qt_6_12_0_MSVC2022_64bit-Release @flags `
    -DTERMASTER_BUILD_APPLICATION_PROFILE=ON -DTERMASTER_BUILD_CODEFLOW_BENCHMARKS=ON `
    -DTERMASTER_BUILD_EMBEDDED_PYTHON_PROTOTYPE=ON -DTERMASTER_BUILD_PYTHON_PLUGIN=ON `
    -DTERMASTER_EMBEDDED_PYTHON=ON
cmake --build $b -j 6
cmake --build $b --target AuditProfile -j 4
ctest --test-dir $b --timeout 150 --output-on-failure
python tools/benchmarks/ApplicationProfile/Structure.py > build/Structure.json
```

The local run reused the already configured cache. The fresh configuration recipe is for matching it, and was not a clean-room toolchain install. Use the same Qt and Python runtime dependencies. The optional target is excluded from normal builds. Normal CLI tests may change the Windows clipboard as part of paste testing.

```powershell
$env:QT_QPA_PLATFORM = "windows"
foreach ($case in 'SHORT_HISTORY','SESSIONS','CATALOG') {
    $key = "TERMASTER_AUDIT_$case"
    [Environment]::SetEnvironmentVariable($key,'1')
    try {
        & "$b/AuditProfile.exe" > "build/$case.json"
        if ($LASTEXITCODE) { throw "Probe failed for $case" }
    } finally { [Environment]::SetEnvironmentVariable($key,$null) }
}
foreach ($run in 1..3) {
    & "$b/AuditProfile.exe" > "build/Visible$run.json"
    if ($LASTEXITCODE) { throw "Visible run failed" }
}
$env:TERMASTER_AUDIT_SOAK = '1'
try {
    $p = Start-Process "$b/AuditProfile.exe" -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput build/Soak.json
    $p.WaitForExit()
    if ($p.ExitCode) { throw "Soak failed" }
} finally { Remove-Item Env:TERMASTER_AUDIT_SOAK }
```

The final probe also records post-load switching. Compare that variant to Full.json. Gui1–3 were collected before the extra switches. Soak private memory is sampled every 100 rounds within each 250-round block. Application data, workspaces and session files use temporary directories. The restart subprocess receives only a marked synthetic fixture with all connected snapshots false.

```powershell
cmake -S tools/benchmarks/ProcessingProfile -B build/AuditNative -G Ninja `
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$env:TERMASTER_QT_ROOT `
    "-DCMAKE_EXE_LINKER_FLAGS=$env:TERMASTER_QT_ROOT/lib/Qt6Help.lib"
cmake --build build/AuditNative
& build/AuditNative/ProcessingProfile.exe > build/Native.csv
& "$b/CodeflowProfile.exe" > build/Codeflow.json
& "$b/benchmarks/CodeflowEmbedded/CodeflowEmbeddedProfile.exe" --iterations 500 > build/Embedded.json
```

[Lineflow example commands](lineflow-comparison.md) and [icon renderer](../../tools/benchmarks/AuditIcons/README.md) are separate. Remove host paths before publishing any regenerated profiles. For the visual set, use the following in a fresh shell with the exported kit and `$b` set as above.

```powershell
$env:QT_QPA_PLATFORM = "windows"
foreach ($scale in '1','1.25','1.5','2') {
    $env:QT_SCALE_FACTOR = $scale
    $d = (New-Item -ItemType Directory -Force "build/AuditVerified$scale").FullName
    foreach ($name in 'APP_GUI','CONTROLS','GROUP','PREFERENCES','SELECTOR','PROCESSING','LINEFLOW') {
        [Environment]::SetEnvironmentVariable("TERMASTER_${name}_CAPTURE",$d)
    }
    $env:TERMASTER_TYPE_BUNDLED_CAPTURE = "$d/Type"
    & "$b/AppTests.exe" shellAndCommands terminalGroupFrameAndOverflowNavigation `
        preferencesNavigationSearchAndPreview terminalTypeSettingsBundledDescriptors `
        consistentTerminalControls pluginWindowLifecycle
    & "$b/TerminalProcessingTests.exe" popupVisualCapture visualCapture
    & "$b/LineflowEditorTests.exe" visualCapture
}
```

Additional captures at scale 1 use `TERMASTER_INPLACE_REMOVAL_CAPTURE` with liveInplaceNodeRemovalPreservesTransportAndRetriesAtomically, `TERMASTER_CODEFLOW_CAPTURE` with CodeflowEditorTests nativeCapture, `TERMASTER_PREFERENCES_CAPTURE` with globalShortcutDraftPersistence, and `TERMASTER_APP_GUI_CAPTURE` with sessionPickerKeepsIdentitySeparate and desiredConnectionSurvivesDeviceLoss. Some fixtures compose the real popup or tooltip onto a widget grab. SessionPicker uses a centered widget on a neutral canvas. The console and plugin manager excerpts omit machine-specific environment and directory rows. All are synthetic states. No production terminal contents were captured.

For isolated reproduction only, set `TERMASTER_INPLACE_CAPTURE` to a temporary directory and run AppTests terminalInplaceProcessingPersistenceAndAtomicity, or set `TERMASTER_COMMAND_CAPTURE` to an absolute Buffered.png output path and run AppTests bufferedCommandSubmission. Use separate processes. The former can terminate the test process. Leave both unset for normal CTest.
