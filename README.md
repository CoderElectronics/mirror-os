# mirror-OS

A delightful OS for my ultra-long-battery-life reflective LCD smart watch built using Zephyr. Comes with an effecient face and app runtime based on UVM32 and all the essentials you need for a daily driver watch.

<p align="center">
  <img src=".images/analog.png" width="31%" alt="Analog watch face">
  <img src=".images/home.png" width="31%" alt="Home menu with Faces, Apps and Settings">
  <img src=".images/slides.png" width="31%" alt="Slides watch face">
</p>
<p align="center">
  <img src=".images/timers.png" width="31%" alt="Timers app">
  <img src=".images/alarm.png" width="31%" alt="New alarm time picker">
  <img src=".images/elevation.png" width="31%" alt="Elevation app showing altitude and conditions">
</p>

## Setup and build

First, clone this repo into an empty folder with all submodules. West will pull the zephyr workspace and other things into the folder above the repo.
```sh
# setup env and all deps
just setup

# build firmware normally
just build

# build debug firmware
just debug

# flash firmware to device
just flash # jlink
just flash-usb # nRF MCUboot flash
just flash-cmsis # CMSIS DAP
```

## Repo layout

| Path | Contents |
| --- | --- |
| `app/` | The firmware application: Zephyr `prj.conf`, `debug.conf`, Kconfig, `VERSION` and the sysbuild config. |
| `app/sysbuild/` | MCUboot bootloader config and devicetree overlay used by sysbuild. |
| `app/src/` | Application source, split by subsystem (below). |
| `boards/vendor/mirror_watch/` | Board definition for the watch: devicetree, pinctrl, defconfig and flash settings. |
| `dts/bindings/` | Custom devicetree bindings (e.g. the Sharp VCOM driver). |
| `tools/icon_font/` | Scripts that turn pixel-art PNG icons into the `Mirror_Icons12` icon font header. |
| `storage/` | Reserved for storage data. Currently empty. |
| `zephyr/` | `module.yml`, which lets Zephyr treat this repo as a module. |
| `.github/workflows/` | CI build workflow. |
| `.images/` | Screenshots used in this README. |
| `justfile` | Shortcuts for setup, build, debug and flash (see below). |
| `west.yml` | West manifest that pulls in Zephyr and its modules. |
| `build_requirements.txt` | Python packages needed by the build. |


## `app/src/`

| Path | Contents |
| --- | --- |
| `main.c`, `global_events.[ch]`, `global_config.h` | Startup, the global event group (button presses, RTC minute tick) and shared config. |
| `home_menu.[ch]` | The watch face and main menu. |
| `apps/` | Built-in apps (`activity`, `elevation`, `stopwatch`, `timers`, plus demos) and the app and service registries. |
| `lcd/` | Reflective LCD driver and VCOM toggling, drawing primitives, the `mixel` UI tree and scroller, shared layouts (menus, toggles, pickers) and fonts. |
| `input/` | Button input HAL with debouncing. |
| `haptics/` | Haptic motor (DRV2605) HAL. |
| `ext_rtc/` | External RTC HAL. |
| `pmic/` | Power management and battery HAL and service. |
| `sensing/` | Motion sensing, with step and sleep detection algorithms. |
| `settings/` | Settings menu pages (time, battery, storage, firmware, NFC, about) and the config store. |
| `tick_engine/` | Runtime for third-party watch apps, built on the `uvm32` VM and the `tick-headers` submodule. |
| `usb/` | USB management (MCUmgr) handlers. |
| `storage_helpers.[ch]` | Helpers for flash storage. |
