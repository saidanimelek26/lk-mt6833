# MediaTek MT6833 Little Kernel for Samsung Galaxy A22 (SM-A226B)

A rebuilt Little Kernel (LK) for the MediaTek MT6833 platform, adapted to the Samsung Galaxy A22 (SM-A226B, `a22x`) hardware. The tree is based on the generic MediaTek LK source and reworked from reverse engineering of the stock Samsung LK: panel bring-up, board power keys, charging detection, modem image loading, and secure-world handoff all follow the stock implementation.

The resulting image boots the stock Android kernel and system on SM-A226B hardware, with the modem reaching READY state and Android reporting `sys.boot_completed=1`.

Developed by Melek Saidani.

## Target

| Item | Value |
|---|---|
| SoC | MediaTek MT6833 (Dimensity 700) |
| Device | Samsung Galaxy A22 (SM-A226B) |
| LK project | `k6833v1_64_6360` |
| Storage | UFS and eMMC (GPT scheme) |
| Kernel | Stock Samsung `boot.img` (64-bit) |
| DTB | Stock `lk_main_dtb` (`main_dtb_header.bin`, byte-identical to stock) |

## Features

- Full stock boot flow: Preloader handoff, DRAM bank parsing from PL boot tags, MMU setup, GPIO default state from DTB, PMIC/SPMI init, storage init, image verification, and jump to the 64-bit kernel.
- Boot menu UI with `Recovery Mode`, `Fastboot Mode`, `Download Mode` (Samsung ODIN), and `Normal Boot` options, volume-key navigation (`VOL+` move, `VOL-` select), and direct `VOL+` + `VOL-` Download Mode key combo.
- Portable Samsung ODIN Download Mode (`app/mt_boot/odin.c`, `odin.h`) with USB CDC-ACM descriptors (`0x04e8:0x685d`) in both `mt_musb` and `mt_ssusb`: supports `ODIN -> LOKE`, `DVIF`, session control (`0x64`), PIT read/write with live GPT-to-PIT synthesis fallback (`0x65`), raw and multi-sequence Android sparse image flashing (`0x66`), reboot/power-off (`0x67`), and Download Mode AT commands (`AT`, `AT+DEVCONINFO`, `AT+PRECONFG`, `AT+VERSNAME`, `AT+DVIF`, `AT+PARTLIST`, `AT+REBOOT`, `AT+POWEROFF`, etc.).
- Six Samsung 90 Hz C-PHY display panels plus the virtual panel, selected through the stock `mt6833_which_lcd_module_triple()` table (DT lcd ids 0, 1, 4, 5, 6, 9):
  - `nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_tianma`
  - `ili7807s_fhdp_wt_dsi_vdo_cphy_90hz_txd`
  - `ft8722_fhdp_wt_dsi_vdo_cphy_90hz_truly`
  - `hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_txd`
  - `nt36672c_fhdp_wt_dsi_vdo_cphy_90hz_djn`
  - `hx83112f_fhdp_wt_dsi_vdo_cphy_90hz_jdi`
  - `virtual_dsi_vdo_default`
- Panel timings, PLL values, HS-ZERO/HS-TRAIL, and 90 Hz porch values matched to the stock LK `get_params` data; LCD bias power over I2C6 at `0x3e` enabled per stock `init_power` sequences.
- Direct framebuffer display path with correct OVL local-layer cascade and per-pixel alpha menu layer.
- Offline charging entry through the kernel power-off charging path: charger-attach boot reasons (`BR_POWER_EXC`, `BR_POWER_LOSS`) no longer force a bypass into normal boot, while power-key and watchdog crash-loop force-boot paths are unchanged.
- Modem loading through the CCCI path: NC and cacheable share-memory layouts, MD bank0/bank1/bank4 HW remapping, MPU region configuration, and `lk_info` tag publication for the kernel (`smem_layout`, `ccb_info`, `nc_smem_info_ext`, `md_mpu_inf`, `hdr_count`, `hdr_tbl_inf`, `retrieve_num`, `free_in_kernel`, MD SIB info).
- Secure-world integration implemented from stock analysis: TZAR loading (`mt_tzar.c`), ICCC platform reporting (`mt_iccc.c`), and AVB raw-boot fallback (`load_vfy_boot.c`).
- UFS and eMMC support with RPMB share-memory init, GPT partitioning, and fastboot flashing.

## Build

Requirements:

- Linux or WSL (Debian tested)
- `arm-none-eabi` toolchain (`TOOLCHAIN_PREFIX`, default `arm-none-eabi-`)
- `python3` (build scripts fall back to `python2` where the legacy tree requires it)
- Standard LK build dependencies (`make`, `dtc` where applicable)

Build commands:

```sh
./build.sh clean
./build.sh
```

Outputs are written to `out/`:

| File | Description |
|---|---|
| `out/lk.img` | Final flashable LK image with official certificates applied |
| `out/lk-bin.img` | LK binary image before certificate application |
| `out/lk-no-mtk-header.bin` | LK payload without the MTK image header |
| `out/lk` | Linked ELF for symbol/disassembly work |

Every build automatically transplants the official MT6833 `cert1` and `cert2` records from `certs/mt6833_ref/` after the built LK payload and applies the cert2 `override`, through `scripts/apply_official_cert_override.py`. This step is required on SM-A226B: the Preloader rejects `wrap` for this device (`[SBC] cert verify, part = lk ... fail, ret = 0x102006`).

## Project Layout

```text
app/mt_boot/              Boot application: image loading, AVB, fastboot, ODIN download mode, boot menu flow
build.sh                  Build entry point (clean/build, cert application)
certs/mt6833_ref/         Official cert1/cert2 records used by the build
dev/lcm/                  LCM panel drivers (six WT 90 Hz panels + virtual)
dev/md_com/               Modem common devices
dev/video/                Video/DSI helpers
platform/common/          Shared platform code (boot, md/CCCI, pmic, storage, avb)
platform/mt6833/          MT6833 platforminit, display, charging, modem, TZAR/ICCC
project/k6833v1_64_6360.mk  Target configuration
scripts/                  mkimage, signing, cert application
target/k6833v1_64_6360/   Target board files
main_dtb_header.bin       Stock lk_main_dtb appended to the LK image
```

## Configuration Notes

Target switches live in `project/k6833v1_64_6360.mk`. Notable settings:

- `MTK_UFS_SUPPORT = yes`, `MTK_EMMC_SUPPORT = yes` — combo storage.
- `SAMSUNG_ODIN_SUPPORT := yes` — enables Samsung ODIN Download Mode, USB CDC-ACM, Download Mode UI, and AT commands (set to `no` to exclude ODIN completely from the build; portable across MediaTek platforms).
- `SAMSUNG_ODIN_MODEL := SM-A226B` — optional model identifier reported in `DVIF`, `AT+DEVCONINFO`, and the Download Mode screen (falls back to `PROJECT` when omitted).
- `MTK_KERNEL_POWER_OFF_CHARGING = yes` — kernel KPOC offline charging enabled.
- `CUSTOM_LK_LCM` lists the six WT panels plus `virtual_dsi_vdo_default`.
- `MTK_GOOGLE_TRUSTY_SUPPORT = no` — the stock DTB Trusty node handling on this firmware is unchanged from the generic tree.
- `MTK_ENABLE_GENIEZONE = yes` — enables the modem MTEE share-memory path in LK. On current SM-A226B firmware the Preloader reports `load nebula failed` before LK starts and delivers zero modem MTEE share-memory parameters in boot tag `0x88610024`, so the feature stays inactive exactly as on stock LK (verified in the stock binary: identical tag offsets `+0x18`/`+0x20` and identical non-zero gate).

## Known Limitations

- Recovery entry through the boot menu can hit an assertion in `boot_info.c` (`g_boot_info.hdr_loaded`) after AVB recovery verification failure. Normal boot and fastboot paths are unaffected.
- Offline charging enters the kernel KPOC path; charging animation and power-off behavior then follow the stock kernel charger driver.
- GenieZone/nebula (MTEE1) remains inactive on this firmware for the Preloader reason described above; Trusty (MTEE0) operates normally.

## Safety

- Only modify devices you own.
- Keep a backup of the stock `lk` partition before flashing a rebuilt image.
- Flash `out/lk.img` only; `lk-bin.img` and `lk-no-mtk-header.bin` are intermediate artifacts without the required certificates.
- If the Preloader rejects the image, restore the stock LK through fastboot or BROM tooling before trying another build.

## License

Based on the MediaTek Little Kernel tree. See `LICENSE` and `NOTICE` in this repository for the upstream license terms.
