# Blacksmith Display & Input Patron (`frumplethrall/Blacksmith.display.patron`)

The **Display & Input Patron (`display.patron`)** bridges macOS native displays, monitor geometry, unaccelerated raw mouse capture (`GCMouse`), keyboard events, cursor clip/visibility, and up to 4 hardware gamepads into Windows games running under Blacksmith.

- **Patron Version:** `0.2.0.1` (Minimum Blacksmith SDK: `0.4.2.0`, `sdk_abi = 1`)
- **Provides:** `driver.display`
- **Requires:** None (Blacksmith Forge Runtime only)
- **Category:** Windowing & Input *(Recommended)*

---

## How `display.patron` Works

```mermaid
flowchart LR
    MAC["macOS Window Shell (window/)\nNSWindow · Display Modes · GCMouse · 4x GCController"]
    FG["Blacksmith Forge\nhost.window.v1 + Input/Window/Gamepad Events"]
    DSP["display.patron (MH_BUNDLE)\ndriver.display · Focus, Cursor & Raw Mouse State"]
    ING["Shopkeep Ingress\nDisplay Wire Packets (bs_display_cmd_t)"]
    WINE["Wine Display Driver & Guest Game\n(wineblacksmith.so · WM_INPUT · EnumDisplaySettings)"]

    MAC --> FG
    FG --> DSP
    DSP --> ING
    ING --> WINE
```

- **Respects Overlay Priority:** Because `overlay.patron` runs at higher `event_priority` (`BS_FORGE_PRIO_OVERLAY`), clicks or modal menus captured by an overlay cleanly stop before reaching `display.patron` — preventing stray mouse clicks or keyboard shots from leaking into the game.
- **Zero Apple Framework Coupling:** Uses only Forge's `"host.window.v1"` doorway and pure-C23 `bs_abi_window_types.h` / `bs_abi_display_cmd_wire.h` types.

---

## Installing (Players)

- **Recommended (1-Click):** Open [Blacksmith](https://github.com/frumplethrall/Blacksmith) → **03 PATRONS** → install **Blacksmith Display & Input Patron**.
- **Manual:** Download `display.patron.zip` from [Releases](https://github.com/frumplethrall/Blacksmith.display.patron/releases), unzip `display.patron`, and drop it into `~/Library/Application Support/Blacksmith/Patrons/`.

---

## Building, Auditing & Testing (Developers)

Built strictly against an installed **[Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk)** (`BLACKSMITH_SDK`, default `~/Library/Application Support/Blacksmith/SDK`):

```sh
make          # build signed build/display.patron (MH_BUNDLE)
make audit    # verify MH_BUNDLE, 1 export, 0 frameworks, 0 globals, deep codesign
make test     # run display & input event dispatch tests
make release  # stage verified Release Build/Patrons/display.patron
make install  # install into ~/Library/Application Support/Blacksmith/Patrons/
```

---

## Valid Source & Releases

Ships a verified `blacksmith-source.json` (`kind = "patron"`) stamped with live SHA-256 checksums on every GitHub Release for one-click updates in Blacksmith.
