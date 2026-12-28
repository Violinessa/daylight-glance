# Daylight Glance v0.1 - Pebble Time 2 (emery)

First-pass **source project**, not a compiled or emulator-tested PBW. Based on Sandra's requested light watchface concept.

## Currently implemented
- Large local clock, day/date, watch battery percentage.
- Today's steps from Pebble Health and a left-edge goal fill bar (10,000-step default).
- A 24-hour solar arc colored from computed solar altitude (night, civil twilight, daylight) and a right-edge bar that follows solar altitude from civil dawn through noon and sunset to civil dusk.
- Current temperature, today's high/low, sunrise and sunset from Open-Meteo via phone geolocation and PebbleKit JS.
- Sunrise/sunset, solar noon, and solar declination use a NOAA-style solar-position calculation for the phone's local date/time zone and current location (apparent sunrise altitude -0.833°, civil twilight -6°). Polar day/night are shown explicitly; unavailable location clears solar data rather than implying it is current.
- Weather values are cached on the phone and labeled when cached, stale (after 30 minutes), or unavailable; the watch face keeps its minute-level redraw cadence and requests a solar refresh when the local date changes.
- Two agenda lines with honest placeholders; calendar sync is NOT implemented.

## Not yet implemented
- Calendar access and two actual events; needs an explicit calendar integration/permissions design.
- Weather icons/condition names, rain chance, heart-rate history, active calories, phone battery, gesture view.
- Preferences/configuration, localization, error/retry UI and real-device validation.

## Build (requires Pebble SDK)
From this folder: `pebble build` then `pebble install --emulator emery`.
The Pebble CLI/SDK and emery emulator are not installed in this environment, so this iteration's PBW build and emulator rendering have not been verified. Import the CloudPebble source ZIP, or build with the Pebble SDK; this project retains the standard Pebble C + PebbleKit JS layout.

## Data & privacy
Weather requires phone location permission and calls api.open-meteo.com. Calendar is not accessed. The time and step count come from the watch.
