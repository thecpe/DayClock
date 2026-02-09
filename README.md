# DayClock

E-ink day clock that shows sunrise/sunset times for San Francisco, calculated on-device using solar equations. Displays a 4-day forecast and a sine wave visualization of the current day.

## Display Layout (296x128 e-ink)

```
 14:37              SAT FEB 8  87%     <- current time, date, battery
────────────────────────────────────
 ^ 7:06a  v 5:41p  day 10h35m         <- today's sunrise/sunset/day length
────────────────────────────────────
 ~~~●~~~~~~~~ sine wave ~~~~~~~~~~~~   <- day visualization with sun position
 0h            12h            24h
────────────────────────────────────
 Feb  9  ^7:05a  v5:42p  10h37m       <- 4-day forecast
 Feb 10  ^7:04a  v5:43p  10h39m
 Feb 11  ^7:03a  v5:44p  10h41m
 Feb 12  ^7:02a  v5:45p  10h43m
```

## Hardware

- Adafruit ThinkInk 2.9" grayscale e-ink display (IL0373 driver)
- DS3231 RTC module (I2C)
- Feather-compatible board with LiPo battery monitoring on A7

## Wiring

| DS3231 | Feather |
|--------|---------|
| VCC    | 3V      |
| GND    | GND     |
| SDA    | SDA     |
| SCL    | SCL     |

## Dependencies

Install via Arduino Library Manager:

- **Adafruit ThinkInk** (includes GFX)
- **RTClib** by Adafruit

## Features

- Reads real time from DS3231 RTC
- Calculates sunrise/sunset using the sunrise equation (no internet needed)
- Hardcoded to San Francisco (37.7749N, 122.4194W)
- Automatic US DST detection (PST/PDT)
- Refreshes display once per minute
- Recalculates solar data on day rollover
- Sets RTC to compile time on first power-up

## Customization

To use a different location, change `SF_LAT` and `SF_LON` at the top of the sketch. For non-US timezones, update the `isDST()` function or replace it with your local DST rules.
