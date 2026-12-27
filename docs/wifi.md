# Wi-Fi

Preferences > Wi-Fi joins the device to a network, so a sync
([sync.md](sync.md)) needs no cable and no serial command. It follows Palm
OS's Network panel in spirit: one switch, the network in use, and a list to
choose from, in this firmware's own controls. **The radio has run on the device**
(2026-12-26): `wifi probe` and the joins a web fetch makes, with a network
already saved
([hardware-journal.md](hardware-journal.md#2026-12-26--web-fetch-the-browser-and-covers)).
The panel's own scan and join have not been driven there by a developer;
the simulator models the radio and the networks in range
(`sim/wifi_model.cpp`). What to try on the device is at the end.

## The panel

Under Connection on Preferences' first screen, where its row shows Off,
On or Joined (never the network's name). From the top:

- **Wi-Fi**, a toggle, No or Yes. Yes scans at once. No hides
  the list and stops nothing in flight; the Sync app does not turn the
  radio on while it is No ([sync-app.md](sync-app.md)). Kept in NVS
  (`wifi-on`); before there was a switch, a network set by serial meant
  On, so a build that finds no `wifi-on` key reads On if a network is set.
- **Network:** the network remembered, or None. Bold in the list too.
- **Two status lines**, always the same height, so nothing below moves when
  the state changes (design axiom 3): "Scanning…", "Joining Placeholder
  Net…", "Joined Placeholder Net. Signal: excellent.", "3 networks in
  range. Choose one to join.", or why a join failed.
- **Scan, Other…, Forget.** Forget shows only when a network is remembered,
  in the third place, so Scan and Other… never move.
- **The networks in range**, strongest first, each name once: four signal
  bars, the name, and a lock for a secured one. 56 px a line. Tapping one:
  the remembered network rejoins with its saved password; another secured
  one asks for its password; an open one joins.

Paging is Preferences' own: when the panel is taller than its window (above
the keyboard, or turned), Up and Down page it.

### Joining

The password dialog is "Password / For Placeholder Net", a field, and Join
and Cancel, with the keyboard open below it (or the strip beside it,
turned), as a memo's title is edited. Other… asks first for the network's
name ("Other Network", Next), for a network that does not announce itself,
then for its password; an empty password joins an open network.

A join is remembered only once it works: a wrong password leaves the
network that was remembered as it was. The failure sentences
(`joinFailureText()` in `src/ui/wifi.cpp`):

| Driver result | Sentence |
|---|---|
| refused, or disconnect reason 2, 15, 23, 202, 204 | Wrong password. Choose the network to try again. |
| disconnect reason 201 (no AP found) | Not found. It is out of range, or its name is not right. |
| timed out, any other reason | Out of range: the network did not answer in time. |
| the radio did not start | The radio did not start. Try again. |

### The password

- **Shown as typed** in the dialog. It is typed on a small touch keyboard
  with no feedback but the field, where a typo behind dots costs a join of
  several seconds; this is the device's owner on their own device. The
  field shows the typed text's tail when it is longer than the field.
- **Kept only in NVS** (`wifi-password`, 64 bytes at most), where the
  serial command `wifi password` also puts it. Not in the settings record,
  the card's `settings.txt`, a snapshot, a backup or the sleep record.
- **Never logged.** Keys typed in the dialog log `ui: kb key=*`, and
  the taps on them `ui: tap seq=N kb=1` with no place, which would be the
  key ([serial-log.md](serial-log.md#what-is-not-in-it)); the join
  logs `secured=0|1`, never the name or the password. The dialog's text is
  wiped when it closes. `sim_test.sh` counts zero lines holding a model
  password or network name in every Wi-Fi run.

## The radio's work: a worker, and the screen meanwhile

A scan takes about two seconds and a join up to twenty. Neither runs on the
main loop: `net::WifiService` (`src/net/wifi_service.*`) queues the job and
a FreeRTOS task (`src/net/wifi_worker_esp32.cpp`, "wifi", core 0) runs it,
as the card's copy does ([storage.md](storage.md)). The panel shows the job
at once ("Scanning…", one fast refresh), taps go on working, and a tap that
asks for more radio work while one runs queues behind it, so no tap is
lost. When the job ends the service publishes on the main loop
(`WifiService::service()`), and the panel redraws once. There is no busy
alert: the panel stays usable, and the status line says what is going on.

The radio is off except during a job: every scan and every join, failed or
not, ends with the radio off (`radioOff()`). A sync turns it on for its own
session; a sync asked for while a panel job runs fails with
`reason=radio_busy`. A web fetch ([web.md](web.md)) joins on its own task
and turns the radio off after; while it runs a panel job waits
(`WifiService::setHold()`), and a fetch asked for while a panel job runs
is refused with `reason=radio_busy`.

In the simulator the worker's `work()` runs from the main loop and the
model reports how long the job took; the service shows the job for that
long on the simulator's clock before publishing, so screenshots catch the
scanning and joining states.

The model's networks (placeholders): Placeholder Net (-48 dBm, password
"secret"), Corner Cafe (-71, open), Upstairs (-84, "upstairs"), and Back
Office (-60, "office"), which does not announce its name. `--wifi
no-network` puts none in range.

## Logs

| Line | When |
|---|---|
| `ui: wifi enabled=0\|1` | the switch |
| `ui: wifi scan start`, `ui: wifi scan done ok= networks= ms=` | a scan |
| `ui: wifi join start secured=0\|1`, `ui: wifi join done ok= reason= disconnect_reason= address_ms= rssi= ms=` | a join |
| `ui: wifi forgotten` | Forget |
| `ui: wifi changed` | the panel redrawn after a job |
| `ui: wifi worker started=1 core= stack=` | at boot |

## What to try on the device

1. Preferences > Wi-Fi, Wi-Fi: On. The list should show the networks in
   range within a few seconds, strongest first, locks on secured ones.
2. Choose your network, type a wrong password, Join: "Wrong password."
   Then the right one: "Joined … Signal: …", and the name in Bold.
3. Restart: the network is still there, Wi-Fi still On.
4. Other…: type a name that is not in range: "Not found." (Expect up to 20
   seconds.)
5. Forget, then turn the device: the panel pages with Up and Down.
6. Watch the log for `wifi off` after each job, and for no line holding the
   password.

The radio calls are in `src/net/wifi_esp32.cpp`: `WiFi.scanNetworks()`
(blocking, on the worker) and the join the serial `wifi probe` already uses.
