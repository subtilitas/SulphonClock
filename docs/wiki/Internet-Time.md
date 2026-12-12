# Internet time

The firmware has no other time source than the network. Until the first sync the clock shows `--:--` and alarms do not run.

## Sync sequence

1. The Wi-Fi task connects to the stored network.
2. `doNtp()` asks up to four servers in order: the configured server, `time.google.com`, `time.cloudflare.com`,
   `time.nist.gov`. A name that appears twice is asked once. DNS timeout 4 s, reply timeout 2.5 s per server.
3. Request: 48 bytes, SNTP version 4, mode 3, with 8 random bytes as transmit timestamp.
4. A reply is accepted if all of these hold: at least 48 bytes; mode 4; leap indicator not 3; stratum 1 to 15;
   origin timestamp equals the 8 random bytes; resulting time between 2023-11-14 and 2100-01-01.
   Rejected datagrams are logged and the wait continues.
5. If no server answers: HTTP request to `api.open-meteo.com` port 80, the `Date` header sets the clock (1 s resolution).
6. The clock is set with `settimeofday`. Running deadlines (timer, focus, snooze, stopwatch) move by the same offset.

The transmit timestamp of the reply is used as the time of arrival. The network delay is not compensated; the error
equals the one-way delay, typically below 100 ms. It is not measured.

## Configuration

| Where | How |
|---|---|
| Build time | `DEFAULT_NTP`, `NTP_FALLBACK_1` to `_3`, `NTP_EVERY_S` in `s_config.h` |
| Web panel | card "Internet time": server name, "Sync now" |
| Console | `ntp` prints the server, `ntp <host>` sets it and syncs, `sync` syncs |

Valid names: 1 to 47 characters, letters, digits, `.` and `-`. The name is stored under the flash key `ntp`.

## Intervals

| Board | `NTP_EVERY_S` |
|---|---|
| ES3C28P | 3600 s |
| ESP32-C3 SuperMini | 21600 s |

After a learned drift correction the interval doubles. A failed attempt is repeated after the smaller of 2 h and `NTP_EVERY_S`.

## Drift correction

During light sleep the chip's slow clock drifts. Each NTP sync measures the error accumulated over the time slept.
If the sleep time exceeds 1800 s and the previous sync was also an NTP sync, the correction in parts per million is
updated by 0.7 times the residual and limited to +-60000 ppm. HTTP and phone time (`/settime`) do not update it.

## Time zones

`S.tz` holds a POSIX TZ string. Supported form: `STD offset [DST [offset] [,Mm.w.d[/time],Mm.w.d[/time]]]`.
Without a rule, DST runs from the second Sunday of March to the first Sunday of November. Julian-day rules
(`Jn`, `n`) are not supported by the offset calculation: sunrise, chime and world-clock offsets then use standard time.
