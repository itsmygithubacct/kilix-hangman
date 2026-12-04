# Alpine airmail artwork

The built-in image generator created five original illustrations for Kilix Hangman. The exact input for each illustration is in [prompts.json](prompts.json). The artwork ships under the project's MIT license.

| Source illustration | Runtime PNGs | Preparation |
| --- | --- | --- |
| title | title | Full-bleed RGB cover at 1920 × 1080 |
| landscapes | sky_meadow, sky_sunset, sky_night | One panoramic strip per altitude band, trimmed at the seams and center-cropped to 16:9 at 1920 × 1080 RGB |
| crew | kilix_idle, kilix_worried, kilix_cheer, kilix_umbrella, mochi_idle | Five individual RGBA cutouts fitted by height and aligned to the bottom of 512 × 512 canvases |
| crew | yarn, avatar_kilix, avatar_mochi, icon | Isolated yarn at 128 × 128 and face details on 256 × 256 ochre medallions |
| balloons | balloon_1 through balloon_9 | Nine color variants trimmed from a three-by-three transparent sheet and centered at 180 × 220 RGBA |
| clouds | cloud_a, cloud_b, cloud_c | Three engraved wind banks, individually trimmed and centered on 512 × 256 transparent canvases |

All resampling used Lanczos filtering. Titles, controls, letters and animation effects are drawn at runtime.
