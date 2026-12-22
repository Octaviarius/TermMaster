# Termaster icon variants

## Application icon

The [vector mark](Logo.svg) depicts a jellyfish wearing a tilted sombrero.
The pale blue jellyfish (`#DFEFF5`) has three separate tentacles with a longer
center tentacle. The straw hat (`#F4C368`) has a terracotta band (`#C54630`).
The charcoal tile (`#303237`) has rounded corners and transparent margins.

The [Qt icon](ApplicationIcon.png) uses the complete SVG artwork.
The [Windows icon](ApplicationIcon.ico) supplies the same artwork to Termaster and
ConsoleHost. The offline help image is a byte-for-byte copy of the Qt icon.
See [application integration](../docs/application.md#application-icon).

Render the complete SVG at 1024 × 1024 with Qt SVG.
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
