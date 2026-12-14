# RunCounter

Geode mod for Geometry Dash 2.2091 (Android64).

## Features

- Saves the best recorded segment for each starting percentage.
- Records a segment when a run ends and when a level is completed.
- Updates the segment start after a level restart or checkpoint load.
- Builds a greedy 0–100% coverage chain and lists uncovered percentage ranges.
- Adds a button to the level information screen to view or reset the saved runs.
- Stores results using Geode saved values.

## Build

The GitHub Actions workflow builds the mod for Android64. Push the project to GitHub, then open **Actions → Build RunCounter (Android64)**. The `.geode` package will be available in the workflow's Artifacts section after a successful build.

## Compatibility

- Geometry Dash Android: `2.2091`
- Geode SDK: `v6.0.0-beta.2`

This project has not been compiled in this environment. The first GitHub Actions build is the compatibility check; if it reports an SDK/API error, use the build log to make the final adjustment.
