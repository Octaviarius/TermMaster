# Termaster icon variants

## Application icon

The [vector mark](Logo.svg) depicts a jellyfish wearing a tilted sombrero.
The bell is scaled to 85% about (217, 150). A narrow gap separates its
scalloped edge from three identical tentacles. The outer two rotate outward
by 10 degrees to keep the tips separated at small sizes.
The mark fills 95% of the tile width.

The [Qt icon](ApplicationIcon.png) uses the white mark on a charcoal rounded square.
The [Windows icon](ApplicationIcon.ico) supplies the same artwork to Termaster and
ConsoleHost. The offline help image is a byte-for-byte copy of the Qt icon.
See [application integration](../docs/application.md#application-icon).

To reproduce the tile, render the paths in white with the SVG view box
`0 0 355 355` over a matching rectangle filled with `#222326` and corner
radius 62. Export at 1024 × 1024 with transparent corners using Qt SVG.
Encode the PNG with Pillow as an ICO with 16, 24, 32, 48, 64, 128 and 256 px
frames. Both Windows resource objects depend explicitly on the ICO so that
incremental Ninja builds pick up changes to the artwork.

## Earlier concepts

The [exploration sheet](LogoExploration.png) includes the former orange
application icon concept (16). The [blue mark](IconBlue.png) and its
[Windows icon](IconBlue.ico) remain unused design references.

## Character exploration

[Stoic mascot](MascotStoic.png) preserves a humorous Chuck Norris-inspired
interpretation: a sombrero, narrowed blue eyes and a graphic russet beard
integrated into the jellyfish bell, with exactly three tentacles. It is an
illustrative exploration, not a replacement for the application icon.

Generated with the built-in imagegen tool. Prompt intent: a cohesive simplified
jellyfish character with an understated action-hero expression, smooth graphic
beard patch, orange/navy palette and transparent background. The PNG was decoded
and verified byte-for-byte against the generated original.
