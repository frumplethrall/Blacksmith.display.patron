# Blacksmith Display & DXGI Patron (`frumplethrall/Blacksmith.display.patron`)

[![Latest Release](https://img.shields.io/github/v/release/frumplethrall/Blacksmith.display.patron?display_name=tag&label=Release)](https://github.com/frumplethrall/Blacksmith.display.patron/releases/latest)

**Blacksmith Display & DXGI Patron (`display.patron`)** bridges macOS native displays, monitor geometry, unaccelerated raw mouse capture, keyboard events, cursor clip and visibility, multi-controller gamepad input, and renderer-agnostic DXGI into Windows titles running under [Blacksmith Forge](https://github.com/frumplethrall/Blacksmith.forge).

Built strictly against the [Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk) with zero Apple framework coupling, `display.patron` routes host window and input state through Forge's event pipeline while respecting higher-priority overlay capture so modal overlay interactions never leak into the underlying game.

- **Capabilities Provided:** `driver.display`, `driver.dxgi`, `guest.rpc.dxgi`
- **Dependencies:** Standalone (requires no other Patron)
- **License:** [MIT License](LICENSE)

---

## How It Works

```mermaid
flowchart LR
    Mac["macOS Window Shell\nDisplays · Raw Mouse · Keyboard · Gamepads"]
    Forge["Blacksmith Forge\nWindow Doorway & Prioritized Event Pipeline"]
    Dsp["display.patron (MH_BUNDLE)\nDisplay, Focus, Input State & DXGI Host"]
    Ing["Shopkeep Ingress\nDisplay & Guest DXGI Channels"]
    Wine["Windows Guest & Wine Driver\nInput · Display Modes · Bundled dxgi.dll"]

    Mac --> Forge
    Forge --> Dsp
    Dsp --> Ing
    Ing --> Wine
```

- **Prioritized Input Isolation:** Runs below overlay priority in Forge's event pipeline, allowing overlay plugins to consume pointer or keyboard input cleanly before events reach the guest title.
- **Renderer-Agnostic DXGI:** Ships a bundled DXGI Wine guest bridge for adapter enumeration, display outputs, and swapchain coordination independent of any specific graphics driver Patron.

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
