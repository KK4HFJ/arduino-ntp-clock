# Arduino Internet Time Client (NTP clock)

Arduino + Ethernet shield that sets itself from internet time (NTP) and shows time and date on a 16x2 I2C LCD. Switch for 12/24 h; daylight saving time now handled automatically.

Instructable: [Arduino Internet Time Client](https://www.instructables.com/Arduino-Internet-Time-Client/)
Author: Steve Spence, KK4HFJ — <https://kk4hfj.com/>. NTP request code originated at openreefs.com.

## Contents

| Path | What it is |
|---|---|
| `firmware/NtpClock/NtpClock.ino` | Cleaned-up sketch, same wiring. Compiles in CI. |
| `legacy/ntp_clock_lcd_2014.ino` | Step 6 sketch as published (Ethernet + I2C LCD), unchanged. |

## Hardware (unchanged)

| Part | Connection |
|---|---|
| Arduino Uno + W5100/W5500 Ethernet shield | stacked; shield uses D4, D10–D13 |
| 16x2 LCD with I2C backpack (PCF8574) | SDA A4, SCL A5, +5 V, GND |
| 12/24 h switch | D5 to GND — open = 24 h, closed = 12 h |
| DST switch (optional) | D6 to GND — only read when `AUTO_DST` is 0 |

Libraries: Ethernet, Time (provides `TimeLib.h`), LiquidCrystal I2C (Frank de Brabander / johnrickman). The original used the older fmalpartida "New LiquidCrystal" library; the new sketch uses the one in the Library Manager. Set the LCD address (`0x27` or `0x3F`) in the sketch.

## Settings

| Constant | Default | Meaning |
|---|---|---|
| `NTP_HOST` | `pool.ntp.org` | Looked up by DNS on each sync |
| `STD_OFFSET` | −5 h | Your standard-time offset from UTC |
| `AUTO_DST` | 1 | US rule: 2nd Sunday of March to 1st Sunday of November, 02:00 local |
| `SYNC_EVERY_S` | 3600 | Re-sync interval once the first sync has worked |

An `*` after AM/PM means the last sync failed and the clock is running on the Arduino's crystal.

## Review findings (published code)

| # | Issue | Effect | Fix |
|---|---|---|---|
| 1 | 12 h display prints `"0"` before `hour()-12` | 10 PM and 11 PM show as `010` and `011` | `hourFormat12()` |
| 2 | `hour() > 12` decides PM | Noon shows `12 AM`; midnight shows `00 AM` | `isPM()`, 12 for midnight/noon |
| 3 | Hard-coded NTP server IP `216.23.247.62` | Pool addresses rotate, so a hard-coded one eventually stops answering | Hostname `pool.ntp.org`, resolved each sync |
| 4 | `unsigned long sendNTPpacket()` has no `return` | Undefined behaviour; warning on current compilers | Request built inline in `getNtpTime()` |
| 5 | `#include <Time.h>` | Current Time library uses `TimeLib.h`; `Time.h` clashes with the system header on some platforms | `TimeLib.h` |
| 6 | DHCP failure → `for(;;);` | Clock dead until reset after a router reboot | Keeps retrying, shows status on the LCD |
| 7 | DST by editing code, or a switch read only at boot (step 8) | Wrong for half the year unless someone remembers | Automatic US rule; switch kept as an option |
| 8 | `Udp.begin()` on every sync, fixed 1 s `delay()` | Harmless with the current Ethernet library (it closes the old socket first), but unnecessary; the 1 s wait is a blind guess | One `Udp.begin()`, 1.5 s poll for the reply |
| 9 | Offset baked into the clock at sync time | (new design) DST would change up to an hour late | Clock keeps UTC; offset applied when displayed |

## License

MIT — see [LICENSE](LICENSE).
