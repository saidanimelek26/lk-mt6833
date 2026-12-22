# MediaTek MT6833 Little Kernel Port for Samsung Galaxy A22 (SM-A226B)

A heavily reworked MediaTek Little Kernel (LK) implementation for the Samsung Galaxy A22 5G (SM-A226B, `a22x`), targeting the MediaTek MT6833 (Dimensity 700) platform.

## Project Overview

This project brings up a custom LK implementation for the MediaTek MT6833 platform, adapted specifically for the Samsung Galaxy A22.

Since this source tree does not include a dedicated MT6833 platform implementation, the project started from the existing MT6853 platform codebase. The original platform was used as a structural foundation and reference, not as a drop-in solution.

A substantial amount of reverse engineering, low-level debugging, platform analysis, and code modification was required to adapt the original implementation to the MT6853 architecture and Samsung's hardware requirements.

The port involved extensive changes across platform initialization, memory handling, hardware interfaces, display initialization, power management, storage, modem integration, secure boot flow, and kernel handoff.

The resulting implementation is heavily customized for the SM-A226B and should not be considered a generic MT6833 LK platform.

The rebuilt LK successfully boots the stock Samsung Android kernel and system. The modem reaches the READY state, and Android completes the boot process with:

```text
sys.boot_completed=1
```

**Developed by Melek Saidani.**

## Important Porting Notice

This project is specifically adapted to the Samsung Galaxy A22 (SM-A226B). Although the target SoC is MT6833, the implementation contains numerous device-specific modifications based on reverse engineering of Samsung's stock LK and firmware.

Anyone intending to use this project as a starting point for porting LK to another MT6833 device must understand that:

- The original MT6583 platform code has been extensively modified to accommodate MT6833 hardware and initialization requirements.
- Samsung-specific hardware configurations, initialization sequences, register settings, and boot-flow behavior are integrated throughout the implementation.
- Display drivers, panel identification, GPIO configurations, PMIC settings, storage configuration, modem memory layouts, and secure-world integration are tailored to the SM-A226B.
- The existing project configuration, device definitions, hardware parameters, and initialization routines cannot be assumed to work on another MT6833 device.
- A new device port requires reviewing and updating the relevant platform and target configurations according to the target device's hardware, firmware, bootloader implementation, and partition layout.

**This is not a universal MT6833 LK implementation. It is a device-specific MT6833 port built upon a heavily modified MT6583-based source tree.**

## Target Hardware

| Component | Specification |
|---|---|
| SoC | MediaTek MT6833 (Dimensity 700) |
| Device | Samsung Galaxy A22 5G |
| Model | SM-A226B |
| Device codename | `a22x` |
| LK project | `k6833v1_64_6360` |

## Main Features

- Reworked MT6583-based LK platform adapted for MT6833.
- Stock-compatible Preloader handoff and boot flow.
- DRAM bank parsing from Preloader boot tags.
- MMU initialization and GPIO configuration through DTB.
- PMIC/SPMI initialization.
- UFS and eMMC storage support.
- GPT partition handling and fastboot flashing.
- Stock Samsung image verification and kernel handoff.
- Custom Sunset Arcade boot menu with Recovery, Fastboot, and Normal Boot options.
- Volume-key navigation and automatic boot countdown.
- Support for six Samsung 90 Hz C-PHY display panels and the virtual display panel.
- Direct framebuffer display with corrected OVL layer handling and alpha blending.
- Samsung-specific LCD bias power initialization over I2C6.
- Kernel Power-Off Charging (KPOC) integration.
- CCCI modem loading and memory configuration.
- Modem MPU configuration and kernel boot-tag publication.
- TZAR and ICCC integration based on stock LK analysis.
- AVB raw-boot fallback implementation.

## Build

### Build Commands

```bash
./build.sh clean
./build.sh
```

Build outputs are generated in the `out/` directory.

## Development and Reverse Engineering

A significant part of this project involved analyzing the original Samsung LK implementation and identifying the platform-specific behavior required to reproduce its boot sequence.

The work included:

- Reverse engineering stock LK initialization routines.
- Identifying hardware-specific display configurations and panel selection logic.
- Reconstructing platform initialization requirements.
- Adapting memory and modem shared-memory layouts.
- Analyzing secure-world handoff and image verification behavior.
- Matching stock hardware initialization sequences.
- Debugging boot failures and validating compatibility against the original Samsung firmware.

The stock Samsung implementation served as the primary hardware behavior reference throughout development.

## Known Limitations

- Recovery entry through the custom boot menu may trigger an assertion in `boot_info.c` following AVB recovery verification failure.
- Offline charging relies on the stock kernel charging implementation.
- GenieZone/nebula remains inactive due to the Preloader behavior observed on the current firmware.
- The current implementation is not tested as a generic port for other MT6833 devices.

## Safety and Usage

- Use this project only on hardware you own or are authorized to modify.
- Always keep a complete backup of your original firmware, especially the LK partition.
- Do not flash the generated image on another MT6833 device without adapting and validating the platform configuration.
- Device-specific display, PMIC, GPIO, storage, memory, modem, and security configurations must be reviewed before attempting another port.
- Flashing an incompatible LK image may prevent the device from booting.

## License and Credits

This project is based on the MediaTek Little Kernel source tree and includes extensive platform modifications and reverse-engineered Samsung-specific implementations.

Refer to `LICENSE` and `NOTICE` for applicable upstream licensing terms.

**Developer:** Melek Saidani
