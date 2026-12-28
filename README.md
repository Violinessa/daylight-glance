# Daylight Glance v0.1 - Pebble Time 2 (emery)

First-pass **source project**, not a compiled or emulator-tested PBW. Based on Sandra's requested light watchface concept.

## Currently implemented
- Large local clock, day/date, watch battery percentage.
- Today's steps from Pebble Health and a left-edge goal fill bar (10,000-step default).
- Right-edge **placeholder** progress bar showing percentage of 24-hour day (NOT true daylight progress yet).
- Current temperature, today's high/low, sunrise and sunset from Open-Meteo via phone geolocation and PebbleKit JS.
- Two agenda lines with honest placeholders; calendar sync is NOT implemented.

## Not yet implemented
- Calendar access and two actual events; needs an explicit calendar integration/permissions design.
- Accurate daylight progress, sun arc, weather icons/condition names, rain chance, heart-rate history, active calories, phone battery, gesture view.
- Preferences/configuration, localization, error/retry UI and real-device validation.

## Build (requires Pebble SDK)
From this folder: `pebble build` then `pebble install --emulator emery`.
The Pebble SDK/CLI was not available in the authoring environment, so compilation has not been verified. The project follows the standard Pebble C + PebbleKit JS layout, but may need adjustments against your installed SDK.

## Data & privacy
Weather requires phone location permission and calls api.open-meteo.com. Calendar is not accessed. The time and step count come from the watch.
