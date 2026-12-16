# Icon diagnostic

From the repository root, dot-source `. .\.vscode\ExportEnvironment.ps1`.
Compile `Render.cpp` with MSVC `/std:c++20 /Zc:__cplusplus /EHsc /MD`, Qt include
paths (`include`, `include/QtCore`, `include/QtGui`, `include/QtWidgets`,
`include/QtSvg`) and `Qt6Core.lib Qt6Gui.lib Qt6Widgets.lib Qt6Svg.lib` from the
configured Qt library directory. Place generated object/executable under `build/`.
Run `build/AuditIcons.exe <absolute-repository-root> docs/audit/images/icons`.
The renderer creates the output directory if needed. Exit zero means every SVG was readable,
valid and each of the four PNGs was saved. No production library is linked; these
are direct SVG diagnostic renders, not widget or application captures.

Verified 2026-12-16 with Qt 6.12.0, MSVC x64 and the exported project environment.
