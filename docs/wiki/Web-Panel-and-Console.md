# Web panel and console

## Web panel

HTTP on port 80, host name `sulphon.local` (mDNS). Open while Settings > Web panel is active; closes after 10 minutes
without requests. No authentication, no TLS. Only `GET` is served. Up to 4 connections, 3000 bytes per request,
64 query parameters.

| Path | Header `X-Sulphon: 1` | Effect |
|---|---|---|
| `/` | no | panel page |
| `/api` | no | JSON status: firmware version, battery, weather, next alarm |
| `/screen.bmp` | no | current frame, 16-bit BMP, panel resolution |
| `/set` | required | settings: alarms `a0..a3`, `ntp`, `theme`, `face`, `tz`, `lat` + `lon`, `timer`, and others |
| `/settime?ep=<unix seconds>` | required | sets the clock; accepted range 1700000001 to 4102444799 |
| `/act` | required | `wx=1` weather fetch, `ntp=1` time sync, `tap=1..3`, `hold=1/-1`, `test=1`, `close=1` |
| `/find` | required | 6 s tone and LED rainbow |
| `/doodle` | required | drawing, 4 parts of 640 bytes |

Status codes: 403 without the header, 405 for other methods, 400 for invalid values or more than 64 parameters.

## Serial console

115200 baud, newline terminated. `help` lists the commands.

| Command | Effect |
|---|---|
| `status` | time, time server, battery, power counters, Wi-Fi, alarms |
| `ntp [host]` | show or set the time server |
| `sync` | time sync now |
| `alarm <1-4> <hh:mm> [on\|off]` | set an alarm |
| `wifi <ssid> <pass>` | store Wi-Fi credentials |
| `wifimode <0-2>` | 0 off, 1 smart, 2 always on |
| `tz <posix>` / `loc <lat> <lon>` | time zone, location (-90..90, -180..180) |
| `page <0-15>` / `face <0-11>` / `theme <0-6>` | navigation and look |
| `tap <1-3>` | simulate taps |
| `snap` | frame dump: `SNAP w h`, then w x h x 2 bytes |
| `pin <gpio> <0\|1>` | drive an output pin; limited to backlight, sound and LED pins |
| `factory` | erase settings, Wi-Fi credentials and diagnostics, restart |
