# Lineflow selection icons

Selected icons retain their normal stroke colors, including explicit semantic
tints. The catalog and operation tree use standard Qt item painting; selection
changes the row background and text without recoloring the glyph. Disabled icons
retain the existing opacity contract. The obsolete contrast-tinting delegate has
been removed with its callers.

IconTests compares Normal and Selected pixels across enabled/checked states,
light/dark palettes, fractional rendering and device scales. Native selected row
checks cover both active and inactive selection, including explicit red icons.
