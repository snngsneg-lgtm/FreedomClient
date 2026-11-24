# Entity tile rounding

The client can round the contours of solid/nohook, freeze/unfreeze, death, and numbered teleporter regions. This affects rendering only: map tile IDs, collision, and prediction are unchanged.

## Settings

The controls are in TClient settings under **Tile Outlines**. They are also available in the console and saved in the client configuration:

| Setting | Default | Values |
| --- | --- | --- |
| `bc_entities_rounding` | `0` | `0`–`100` percent; `0` disables the new contour renderer |
| `bc_entities_rounding_mode` | `2` | `0`: outer corners, `1`: inner corners, `2`: both |

At 100%, an isolated tile is circular with outer corners enabled. Connected regions keep continuous edges. Existing outline enable, color, width, and entities-only settings remain in effect. Teleporter labels are scaled consistently across a rounded region.

The existing `fc_freeze_rounding` setting remains available. Its legacy atlas-based rounding is used when `bc_entities_rounding` is `0`; enabling the new contour renderer avoids applying both rounding paths to freeze artwork.

## Rendering

The shared entity-region map is used by tile meshes and outlines, preserving existing layer and entity-category priorities. Rendering supports buffered and unbuffered tile paths; buffered floating-point UVs are used by OpenGL and Vulkan. Tile geometry and texture UVs change only at render time.

## Tests

Focused geometry, region, and boundary-index tests are in `src/test/rounded_tiles_test.cpp`. When the test runner is built with GTest, run:

```text
testrunner --gtest_filter=RoundedTiles.*:EntityRegions.*:EntityOutlineIndex.*
```
