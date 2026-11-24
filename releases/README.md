# Demo images

Images for testing the serial update. Use them with the commands in the main README, section
[Manual update](../README.md#manual-update-test-revert-confirm). The base is **0.2.0**: flash it over SWD, then
upload each `.bin` over SMP.

| File | Version | Case | Expected result |
|---|---|---|---|
| `mcuboot.hex` | — | Bootloader with our public key | Flashed once over SWD |
| `drone_telemetry-0.2.0.signed.hex` | 0.2.0 | Base image | Flashed over SWD after `mcuboot.hex` |
| `drone_telemetry-0.2.0.signed.bin` | 0.2.0 | Base image, for SMP | Same image as the `.hex` |
| `drone_telemetry-0.3.0.signed.bin` | 0.3.0 | Valid upgrade | Test swap, `BIN IMAGE CONFIRMED`, stays after a reset |
| `drone_telemetry-0.1.0.signed.bin` | 0.1.0 | Downgrade | Accepted for now; rejected once downgrade prevention is enabled |
| `drone_telemetry-0.13.0.signed.bin` | 0.13.0 | One byte modified | MCUboot rejects it (hash mismatch); 0.2.0 keeps running |
| `drone_telemetry-0.14.0.signed.bin` | 0.14.0 | Signed with another key | MCUboot rejects it (signature); 0.2.0 keeps running |
| `drone_telemetry-0.15.0.signed.bin` | 0.15.0 | Does not confirm itself | Test swap and the image runs, with no `BIN IMAGE CONFIRMED`. Only the **next** reset reverts to the previous image |
| `drone_telemetry-0.16.0.signed.bin` | 0.16.0 | Fails its health check | Test swap, then after the first tick `BIN IMAGE NOT CONFIRMED` and a reboot. MCUboot reverts at once |

The hashes below are the image hashes (the SHA256 TLV), which `state-read` shows and `state-write` takes:

| Version | Image hash |
|---|---|
| 0.1.0 | `cc691bad12f4d513668dcd9588c5c5da0a9d1424ae3663256cfdd4e7b0f65904` |
| 0.2.0 | `34cd663a43811bb4a87510ce17f87da9c3c5a7c8a57ea1578ff6bb235fe06738` |
| 0.3.0 | `d27bc8d6b545210cee6dd65d91f479e009ba7dd8ff39192b9768936162e2ea3e` |
| 0.13.0 | `8cb64ea9511c8624ac5baeb843fc3a441d37e5adcf538a4bac8d348c8082db82` (the hash of the image before the byte was changed) |
| 0.14.0 | `5f363f2eabc195e7ca72f28b400fb3fd85549a63242c6dd1a1b52ec9b2b7a733` |
| 0.15.0 | `5e9f880448f656cb5b485b14043c305e22df9559ec32aeb83048fb67a30dd955` |
| 0.16.0 | `fa1abdf7586c4a08f76dc9932dca8eacba7261ba0491c15bd8799bf4cc271d26` |

## Flash the base (0.2.0)
From `drone_telemetry/`. This erases the whole flash, then writes the bootloader and 0.2.0:

```bash
openocd -s "$OPENOCD_DEFAULT_PATH" \
    -f ../zephyr/boards/st/nucleo_wl55jc/support/openocd.cfg \
    -c "reset_config srst_only srst_nogate connect_assert_srst" \
    -c init -c "reset halt" -c "stm32l4x mass_erase 0" \
    -c "flash write_image releases/mcuboot.hex" \
    -c "flash write_image releases/drone_telemetry-0.2.0.signed.hex" \
    -c "verify_image releases/drone_telemetry-0.2.0.signed.hex" \
    -c "reset run" -c shutdown
```

## How they were generated
All images were built on branch `feat/serial_update` from commit `29f43a7`, except 0.15.0 and 0.16.0. Each version is set in
`VERSION` (`VERSION_MINOR`) and built in its own directory:

```bash
west build --sysbuild -p always -b nucleo_wl55jc . -d <dir> -- \
    -DEXTRA_DTC_OVERLAY_FILE=boards/common_anode.overlay
```

This is the common-anode RGB LED build. All images are signed with our key (`root-ec-p256.pem`), except 0.14.0. The
specific steps:

- **0.1.0, 0.2.0, 0.3.0:** plain builds. `mcuboot.hex` and the base `.hex` come from the 0.2.0 build
  (`<dir>/mcuboot/zephyr/zephyr.hex` and `<dir>/drone_telemetry/zephyr/zephyr.signed.hex`). The MCUboot image is
  identical in every build, since only the app version changes.
- **0.13.0:** a plain build, then the byte at offset `0x1000` (inside the code, after the 512-byte header) is inverted
  (`0x14` → `0xeb`). The hash stored in the TLV no longer matches the content.
- **0.14.0:** signed with a throwaway key that is not in the repo:
  ```bash
  python3 ../bootloader/mcuboot/scripts/imgtool.py keygen -t ecdsa-p256 -k <tmp>/other-ec-p256.pem
  west build ... -- -DEXTRA_DTC_OVERLAY_FILE=boards/common_anode.overlay \
      "-DSB_CONFIG_BOOT_SIGNATURE_KEY_FILE=\"<tmp>/other-ec-p256.pem\""
  ```
  The quotes are needed: it is a Kconfig string option.
- **0.15.0:** built from commit `37243bd`, the one before the health check in `src/main.c` (a `git worktree` of that
  commit). It is the same code without the self-confirmation, so it never calls `boot_write_img_confirmed()`.
- **0.16.0:** built from a `git worktree` of `29f43a7`, plus the `log_flush()` before `sys_reboot()` (so the messages
  are sent before the reboot), with the health-check condition in `src/main.c` inverted. A working UART then takes
  the failure path (print, flush, `sys_reboot()`):
  ```diff
  -			if (device_is_ready(uart_mcumgr_dev)) {
  +			if (!device_is_ready(uart_mcumgr_dev)) {
  ```
  The change is not committed: it exists only in this image.

Check an image against our key (OK + version + hash, or the reason it fails):

```bash
python3 ../bootloader/mcuboot/scripts/imgtool.py verify -k ../root-ec-p256.pem releases/<file>
```
