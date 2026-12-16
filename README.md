Created by Claude AI (Anthropic) for AJ45.

# SeatSelector

Pick a vehicle seat from a menu instead of hunting for each seat's "Get in" spot.

Look at a vehicle you're standing next to (or sit in one) and press **Y**. The key can be rebound under
Keybindings > Vehicle.

- **Scroll style** (default): a prompt in vanilla's look shows one seat at a time. Scroll the mouse wheel to go
  through the seats you can take, then press Y again to get in. Esc cancels.
- **List style**: every seat is listed with its state, with numbered markers on the vehicle. Click a seat to take it.
  Esc or Y closes the list.

Inside a vehicle, the same key switches seats.

Getting in, switching seats and opening doors all use the vanilla actions. The server checks them like any vanilla
get-in, so other mods' rules still apply, such as vehicle claims, car locks and custom door points. Nothing can be
entered through walls: a solid object between you and the seat's door blocks it.

## Server settings

On first start the server writes `SeatSelector/SeatSelector.json` in its profile folder (the `-profiles=` folder).
Each setting has a description right above it in the file. The server rewrites the file on every start, keeping your
values, so the descriptions are always there. The defaults:

```json
{
    "Info": "SeatSelector settings. Each setting has a description above it. Restart the server after changing anything.",
    "Version_Info": "Settings file version. Do not change it.",
    "Version": 1,
    "MenuStyle_Info": "0 = scroll: a prompt like vanilla's shows one seat at a time; scroll the mouse wheel, press the seat key to get in. 1 = list: every seat in a list with numbered markers on the vehicle; click a seat.",
    "MenuStyle": 0,
    "SeatsShown_Info": "0 = only the seats whose door you are standing at (within DoorReach). 1 = any free seat, from anywhere within VehicleReach of the vehicle.",
    "SeatsShown": 0,
    "VehicleReach_Info": "How close to the side of the vehicle you must be for the menu to work, in metres (0.5 to 10).",
    "VehicleReach": 2.0,
    "DoorReach_Info": "When SeatsShown is 0: how close to a seat's door you must be, in metres (0.5 to 10). Vanilla uses 1.0.",
    "DoorReach": 1.5,
    "AutoOpenDoors_Info": "1 = picking a seat behind a closed door opens the door, then gets you in. Locked doors stay shut, and the door must be within 2 m. 0 = off.",
    "AutoOpenDoors": 0
}
```

| Setting | Values | What it does |
|---|---|---|
| `MenuStyle` | `0` / `1` | `0`: scroll, a vanilla-style prompt, one seat at a time, mouse wheel. `1`: list, every seat with markers, click to pick. |
| `SeatsShown` | `0` / `1` | `0`: only the seats whose door you're standing at (within `DoorReach`). `1`: pick any free seat from anywhere within `VehicleReach` of the vehicle (Arma-style). |
| `VehicleReach` | metres, 0.5 to 10 | How close to the vehicle's hull you must be for the menu to work. |
| `DoorReach` | metres, 0.5 to 10 | When `SeatsShown` is `0`, how close to a seat's door you must be. Vanilla's own get-in uses 1.0. |
| `AutoOpenDoors` | `0` / `1` | `1`: a seat behind a closed door can be picked. The door opens first, using vanilla's open-door action, then you get in. Locked doors (from car-lock mods that hook the vanilla open-door action) stay shut. The door must be within vanilla's reach (2 m) to open, so with `SeatsShown` `1` a closed door on the far side still has to be opened by hand. |

Any value other than 0 or 1 counts as 0, and distances are kept between 0.5 and 10 m. The server log shows the values
it loaded (`[SeatSelector] MenuStyle ...`). Clients get the server's values when they connect; the server always checks
with its own copy. Restart the server after editing the file.

## Compatibility

- Works with vanilla cars, boats and modded vehicles built on the vanilla classes.
- RFFS helicopters are recognised by name (pilot / co-pilot labels); there is no dependency.
- Long vehicles (helicopters with many seats) work: reach is measured from the hull, not the centre.
- No synced variables, no persistence, nothing running every frame. One RPC: the settings, server to client, on connect.

## License

CC BY-NC 4.0: use, change and share it for anything non-commercial; give credit. See `LICENSE` and
https://creativecommons.org/licenses/by-nc/4.0/

Author: AJ45
