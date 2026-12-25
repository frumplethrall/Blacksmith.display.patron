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

## Installation & Build

- **Blacksmith App:** Install and update `display.patron` from the **Patrons** tab in [Blacksmith.app](https://github.com/frumplethrall/Blacksmith). Blacksmith verifies the release archive against [`blacksmith-source.json`](blacksmith-source.json) before installing into `~/Library/Application Support/Blacksmith/Patrons/`.
- **Building from Source:** Requires Apple Silicon macOS and an installed [Blacksmith SDK](https://github.com/frumplethrall/Blacksmith.sdk) (`BLACKSMITH_SDK`, default `~/Library/Application Support/Blacksmith/SDK`):
  ```sh
  make          # Build signed display.patron (MH_BUNDLE + bundled DXGI bridge)
  make audit    # Verify bundle structure, single export, isolation, and codesign
  make test     # Run display, DXGI, and input event dispatch tests
  make install  # Install into ~/Library/Application Support/Blacksmith/Patrons/
  ```

---

## Licensing

- **Blacksmith Display & DXGI Patron (`frumplethrall/Blacksmith.display.patron`):** [MIT License](LICENSE).
