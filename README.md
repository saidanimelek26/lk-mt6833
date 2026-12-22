# MediaTek MT6853 Little Kernel Port for Samsung Galaxy A22 5G (SM-A226B)

A heavily re-engineered MediaTek Little Kernel (LK) implementation for the Samsung Galaxy A22 5G (SM-A226B), powered by the MediaTek MT6853 (Dimensity 800U).

This project represents a successful platform port based on the existing MT6583 LK source tree, extensively adapted through reverse engineering, low-level hardware analysis, and substantial platform-level modifications to support the MT6853 architecture and Samsung Galaxy A22 hardware.

The resulting implementation successfully boots the stock Samsung Android kernel and system. The modem reaches the READY state, and Android completes its boot process with:

```text
sys.boot_completed=1
```

**Developed by Melek Saidani.**

---

## 1. Project Overview

The original source tree used for this project did not provide a dedicated MT6853 platform implementation. Instead of starting from a native MT6853 LK platform, development began with the existing MT6583 platform codebase.

However, this was not a direct or conventional source-code port.

The MT6583 platform was used as an initial structural foundation. Achieving compatibility with MT6853 required extensive reverse engineering, architectural investigation, hardware analysis, and significant modifications throughout the original Little Kernel implementation.

Large portions of the original platform code were reworked, adapted, replaced, or reconstructed to accommodate the MT6853 hardware architecture and the specific requirements of the Samsung Galaxy A22.

The development covered several major areas:

- Platform initialization and hardware configuration.
- DRAM detection and memory management.
- MMU configuration and address mapping.
- GPIO and PMIC initialization.
- Display controller and DSI panel initialization.
- Storage controllers and GPT partition handling.
- Samsung-specific boot flow and image loading.
- Modem initialization and CCCI integration.
- Secure-world communication and image verification.
- Kernel handoff and Android boot compatibility.

The result is a functional MT6853 LK implementation that preserves the required Samsung stock boot behavior while introducing a custom boot menu and additional functionality.

## 2. Platform Origin and Reusability

An important aspect of this project is its platform origin.

The MT6853 implementation was developed using the existing MT6583 LK platform as its initial codebase because a dedicated MT6853 implementation was not available in the source tree used for development.

Consequently, the current implementation is not an original MediaTek MT6853 platform or an untouched vendor implementation. It is the result of extensive engineering work, reverse engineering, and substantial platform reconstruction.

The successful port demonstrates that the adapted codebase can serve as a practical foundation for further MediaTek LK development.

### Reusing This Project for Other MediaTek Platforms

This project may also be useful as a reference and starting point for developers working on other MediaTek platforms, including MT6833 and related SoCs.

The underlying platform work, hardware initialization analysis, boot-flow reconstruction, memory handling, and peripheral integration can provide valuable reference material for additional porting efforts.

However, successful reuse requires understanding that the current implementation contains extensive MT6853 and Samsung Galaxy A22-specific modifications.

Developers attempting to port this codebase to another SoC or device should review and adapt the following components:

- SoC-specific register definitions and hardware initialization.
- DRAM configuration and memory mapping.
- MMU configuration and address translation.
- Interrupt controller and timer implementation.
- GPIO and pin configuration.
- PMIC and power-management interfaces.
- Storage controller configuration.
- Display controller, DSI, and panel drivers.
- Modem memory layouts and CCCI configuration.
- Secure boot, image authentication, and secure-world integration.
- Device-specific boot tags, DTB handling, and kernel handoff.
- Target configuration, board definitions, and build settings.

**The purpose of making this project available is to provide developers with a working, extensively re-engineered LK foundation that can be studied, adapted, and extended for other MediaTek platforms.**

It should be considered a reusable engineering reference, not a universal drop-in LK implementation.

## 3. Target Hardware

| Component | Specification |
|---|---|
| SoC | MediaTek MT6853 |
| SoC Platform | Dimensity 800U |
| Device | Samsung Galaxy A22 5G |
| Model | SM-A226B |
| Device Codename | `a22x` |
| LK Project | `k6833v1_64_6360` |
| Storage | UFS and eMMC support |
| Kernel | Stock Samsung 64-bit kernel |
| DTB | Stock Samsung `lk_main_dtb` |
| DTB Source | `main_dtb_header.bin` |

The stock `lk_main_dtb` is preserved and appended to the LK image. Its contents are byte-identical to the corresponding stock DTB.

## 4. Main Features

### 4.1 Platform and Boot Initialization

- Reworked MT6583-based LK platform adapted to MT6853.
- Stock-compatible Preloader handoff.
- DRAM bank parsing from Preloader boot tags.
- MMU initialization and memory mapping.
- GPIO default-state initialization through DTB.
- PMIC and SPMI initialization.
- Platform-specific hardware initialization.
- 64-bit kernel image loading and handoff.
- Stock Samsung boot-flow compatibility.

### 4.2 Custom Boot Menu

The project includes a custom boot interface named **Sunset Arcade**.

Available options:

- `RECOVERY`
- `FASTBOOT`
- `NORMAL BOOT`

Features include:

- Volume-key navigation.
- Seven-second automatic boot countdown.
- Automatic selection of Normal Boot when the countdown expires.
- Direct integration into the LK boot flow.

### 4.3 Samsung Display Support

The implementation supports six Samsung 90 Hz C-PHY display panels and one virtual display configuration.

Panel selection follows the stock Samsung `mt6833_which_lcd_module_triple()` identification table.

Supported DT LCD IDs:

`0, 1, 4, 5, 6, 9`

Supported panel drivers:

1. `nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_tianma`
2. `ili7807s_fhdp_wt_dsi_vdo_cphy_90hz_txd`
3. `ft8722_fhdp_wt_dsi_vdo_cphy_90hz_truly`
4. `hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_txd`
5. `nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_djn`
6. `hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_jdi`
7. `virtual_dsi_vdo_default`

Display implementation includes:

- Panel timing configurations reconstructed from stock LK.
- PLL and DSI timing parameters.
- HS-ZERO and HS-TRAIL configuration.
- 90 Hz vertical and horizontal porch values.
- LCD bias power initialization through I2C6 at address `0x3e`.
- Panel-specific `init_power` sequences.
- Direct framebuffer display path.
- Corrected OVL local-layer cascade.
- Per-pixel alpha blending for the custom boot menu.

### 4.4 Offline Charging

Kernel Power-Off Charging (KPOC) support is enabled.

The charging entry path follows the stock Samsung boot behavior.

Charger-attach boot reasons:

- `BR_POWER_EXC`
- `BR_POWER_LOSS`

These conditions no longer force an unconditional bypass into Normal Boot.

Power-key and watchdog crash-loop force-boot behavior remain unchanged.

The charging interface and power-off behavior are handled by the stock kernel charging implementation.

### 4.5 Modem and CCCI Integration

The project implements the modem loading path through MediaTek CCCI.

Implemented components include:

- NC shared-memory layout.
- Cacheable shared-memory layout.
- MD bank0, bank1, and bank4 hardware remapping.
- MPU region configuration.
- Modem memory initialization.
- Kernel `lk_info` tag publication.

Published modem information includes:

- `smem_layout`
- `ccb_info`
- `nc_smem_info_ext`
- `md_mpu_inf`
- `hdr_count`
- `hdr_tbl_inf`
- `retrieve_num`
- `free_in_kernel`
- MD SIB information.

The modem successfully reaches the READY state during the stock Android boot process.

### 4.6 Secure-World Integration

Secure-world integration was reconstructed through analysis of the original Samsung LK implementation.

Implemented components:

- TZAR loading through `mt_tzar.c`.
- ICCC platform reporting through `mt_iccc.c`.
- AVB raw-boot fallback through `load_vfy_boot.c`.

Trusty (MTEE0) operates normally on the tested firmware.

GenieZone (MTEE1) remains inactive due to the Preloader behavior described in the limitations section.

### 4.7 Storage Support

The project configuration enables both UFS and eMMC support.

Implemented storage features include:

- UFS initialization.
- eMMC initialization.
- GPT partition handling.
- RPMB shared-memory initialization.
- Fastboot partition access.
- Fastboot flashing support.

## 5. Build Environment

### Requirements

- Linux or WSL.
- Debian tested.
- `arm-none-eabi` toolchain.
- Python 3.
- `make`.
- `dtc` where applicable.
- Standard dependencies required by the legacy LK build system.

The toolchain prefix can be configured through `TOOLCHAIN_PREFIX`.

Default:

```bash
arm-none-eabi-
```

Some legacy build scripts may fall back to Python 2 where required.

### Build Commands

Clean previous build outputs:

```bash
./build.sh clean
```

Build the project:

```bash
./build.sh
```

Build artifacts are generated inside the `out/` directory.

## 6. Build Outputs

| File | Description |
|---|---|
| `out/lk.img` | Final LK image with official certificate records applied |
| `out/lk-bin.img` | LK binary before certificate application |
| `out/lk-no-mtk-header.bin` | LK payload without the MTK image header |
| `out/lk` | Linked ELF for symbol analysis and disassembly |

### Certificate Application

Every build automatically processes the official MT6833 certificate records stored in:

```text
certs/mt6833_ref/
```

The build process uses:

```text
scripts/apply_official_cert_override.py
```

This step transplants the reference `cert1` and `cert2` records and applies the cert2 override.

On the tested SM-A226B firmware, this certificate handling is required because the Preloader rejects the `wrap` verification path with:

```text
[SBC] cert verify, part = lk ... fail, ret = 0x102006
```

The resulting `out/lk.img` is the intended flashable build artifact.

The other generated files are intermediate development artifacts and must not be substituted for the final image.

## 7. Project Structure

```text
app/mt_boot/
    Boot application, image loading, AVB,
    fastboot, and boot menu flow.

build.sh
    Main build entry point.

certs/mt6833_ref/
    Official certificate records used by the build.

dev/lcm/
    Display panel drivers.

dev/md_com/
    Modem common devices.

dev/video/
    Video and DSI helpers.

platform/common/
    Shared boot, modem, CCCI, PMIC,
    storage, and AVB implementation.

platform/mt6833/
    Platform initialization, display,
    charging, modem, TZAR, and ICCC.

project/k6833v1_64_6360.mk
    Target project configuration.

scripts/
    Image generation, signing,
    and certificate application.

target/k6833v1_64_6360/
    Target board configuration.

main_dtb_header.bin
    Stock Samsung lk_main_dtb.
```

## 8. Configuration Notes

The primary target configuration is located in:

```text
project/k6833v1_64_6360.mk
```

Important configuration options:

**Storage support**

```makefile
MTK_UFS_SUPPORT = yes
MTK_EMMC_SUPPORT = yes
```

**Kernel Power-Off Charging**

```makefile
MTK_KERNEL_POWER_OFF_CHARGING = yes
```

**Display configuration**

`CUSTOM_LK_LCM` contains the six Samsung WT 90 Hz panel drivers and `virtual_dsi_vdo_default`.

**Trusty configuration**

```makefile
MTK_GOOGLE_TRUSTY_SUPPORT = no
```

The stock DTB Trusty node handling on this firmware remains unchanged from the generic tree.

**GenieZone configuration**

```makefile
MTK_ENABLE_GENIEZONE = yes
```

This enables the modem MTEE shared-memory path in LK.

On the tested SM-A226B firmware, the Preloader reports:

```text
load nebula failed
```

before LK starts and provides zero modem MTEE shared-memory parameters through boot tag `0x88610024`.

As verified against the stock LK binary, the tag offsets `+0x18` and `+0x20` and the corresponding non-zero activation gate are identical. Consequently, GenieZone remains inactive under the observed firmware conditions, matching the stock implementation.

## 9. Development and Reverse Engineering

A substantial part of this project involved analyzing the original Samsung LK implementation and reconstructing the platform behavior required to reproduce its boot sequence.

The development process included:

- Analysis of the original MT6583 LK source structure.
- Reverse engineering of Samsung stock LK.
- Identification and reconstruction of MT6853-specific hardware initialization.
- Analysis of Samsung display selection and panel initialization.
- Reconstruction of memory and modem shared-memory layouts.
- Investigation of PMIC and power-management behavior.
- Analysis of secure-world integration and image verification.
- Adaptation of the boot flow to the MT6853 platform.
- Hardware testing and serial debugging.
- Validation against the original Samsung firmware.

The stock Samsung LK served as the primary reference for device-specific hardware behavior.

The result is a significantly modified platform implementation rather than a simple configuration change or a straightforward compilation of the original MT6583 source.

## 10. Verified Results

The following functionality has been verified on the Samsung Galaxy A22 5G (SM-A226B):

| Component | Result |
|---|---|
| LK initialization | Working |
| Stock Preloader handoff | Working |
| Stock kernel loading | Working |
| Android system boot | Working |
| `sys.boot_completed=1` | Verified |
| Modem initialization | READY |
| Samsung display initialization | Implemented |
| 90 Hz panel configurations | Implemented |
| UFS/eMMC support | Implemented in configuration |
| Fastboot | Implemented |
| KPOC entry path | Implemented |
| TZAR/ICCC integration | Implemented |
| Trusty | Operating normally |

These results refer to the tested SM-A226B firmware and hardware configuration. They should not be interpreted as universal validation across all MT6853 or MT6833 devices.

## 11. Known Limitations

### Recovery Boot

Recovery entry through the custom boot menu can trigger an assertion in:

```text
boot_info.c
```

The assertion involves:

```text
g_boot_info.hdr_loaded
```

This occurs following AVB recovery verification failure.

Normal boot and fastboot paths are unaffected.

### Offline Charging

Offline charging enters the kernel KPOC path.

Charging animation and power-off behavior are subsequently handled by the stock kernel charging driver.

### GenieZone / Nebula

GenieZone (MTEE1) remains inactive on the tested firmware because the Preloader reports `load nebula failed` and does not provide the required modem MTEE shared-memory parameters.

Trusty (MTEE0) operates normally.

### Cross-Device Porting

The current implementation is specifically adapted to the SM-A226B.

Additional work is required before using it on another device or SoC. Hardware initialization, memory configuration, peripheral drivers, boot parameters, and security integration must be adapted to the target platform.

## 12. Safety and Usage

- Only modify devices you own or have authorization to service.
- Keep a complete backup of the original firmware before flashing.
- Always preserve a backup of the original LK partition.
- Do not flash the generated image on another device without proper platform adaptation and validation.
- Review display, GPIO, PMIC, DRAM, storage, modem, and security configurations before attempting another port.
- An incompatible LK image may prevent the device from booting.

**Flash only:**

```text
out/lk.img
```

Do not flash:

```text
out/lk-bin.img
out/lk-no-mtk-header.bin
```

These are intermediate artifacts and do not contain the complete certificate processing required by this build.

If the Preloader rejects the generated image, restore the original LK using an appropriate recovery method such as Fastboot or BROM tooling, depending on the device state and available access.

## 13. License and Credits

This project is based on the MediaTek Little Kernel source tree and includes extensive modifications and reverse-engineered implementations for the Samsung Galaxy A22 and MT6853 platform.

Refer to the following files for upstream licensing information:

```text
LICENSE
NOTICE
```

All applicable upstream license terms remain relevant to the redistributed source code.

**Developer:** Melek Saidani

**Target Device:** Samsung Galaxy A22 5G (SM-A226B)

**Platform:** MediaTek MT6853 (Dimensity 800U)
