# Drone Telemetry - Group E

Hands-on lab for Embedded Platforms and Communications for IoT.


## Members
- Omar Piñeiro
- Carlos Egea

## Gitflow conventions
- Follow standard gitflow for features
- `develop` is the default branch.
- To make changes a Pull Request to `develop` must be opened.

## Features to develop
- feat/architecture : app architecture, sync meths
- feat/gps: driver
- feat/imu: driver
- feat/attitude: compute imu axis into pitch/roll/ yaw dimensions
- feat/t&h: driver 
- feat/light: ldr from previous ex + calibration
- feat/fsm:
    - feat/button_modes: button + rgb changes from previous ex
    - feat/state: idle, flying, problem
    - feat/test-mode: 2s data cadence
    - feat/normal-mode: 5s data cadence
- feat/simu: data frame for $SIMU1
- feat/errors: err flags, last value
- feat/low-power

## Build and flash

### Workspace topologies
For multimodule architecture, Zephyr allows a manifest to define the application. In this application we will use the T2 topology.

For that we need to create a workspace that would contain all the dependencies and modules. In the image it is shown how the dirs get distributed.
![alt text](docs/proj_structure.png)

So the steps to build the workspace are:

1. Create the workspace dir
```bash
mkdir drone-ws
cd drone-ws
```

2. clone the application repo that contains the application manifest `west.yml`.
```bash
git clone https://github.com/master-iot-embedded-group-e/drone_telemetry
```

3. Initialize the workspace and get all the modules and dependencies.
```bash
west topdir # must fail at this point ("no west workspace found")
west init -l drone_telemetry
west topdir # should say {path-to-workspace}/drone-ws
west update # takes a few minutes as it gets all zepyr dependencies.
```

After all that we can start working in a workspace that has all the repositories, and can even work on them.


The board overlay `boards/nucleo_wl55jc.overlay` is applied automatically, because Zephyr loads
`boards/<BOARD>.overlay` when it exists
([howtos.rst](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/build/dts/howtos.rst?plain=1#L242)).
It describes a **common-cathode** RGB LED.

```sh
# Common-cathode RGB LED (default)
west build --sysbuild -p auto -b nucleo_wl55jc . -d build

# Carlos board (common-anode RGB LED, LDR calibration): add the extra overlay
west build --sysbuild -p auto -b nucleo_wl55jc . -d build -- \
    -DEXTRA_DTC_OVERLAY_FILE=boards/carlos.overlay

# Flash
west flash -d build -r openocd --cmd-pre-init "reset_config srst_only srst_nogate connect_assert_srst"
```

- `-r openocd`: the board's `board.cmake` selects `stm32cubeprogrammer` as the
  default flash runner. We use OpenOCD instead. With sysbuild, `-DBOARD_FLASH_RUNNER=openocd` at
  build time does not reach the images, so the runner is chosen when flashing.
- `connect_assert_srst`: OpenOCD connects while holding the MCU in reset, so it reaches the core
  whatever the firmware is doing. With `CONFIG_PM=y` the core must be kept out of Stop mode (see
  [Power management](#power-management-config_pm)); this flag is a safety net for the debug connection. STMCubeProgrammer has a similar flag.
- In the repo there are no `.vscode/tasks` because we used very different setups to compile and flash even though we were using both Debian.

## Power management (`CONFIG_PM`)

`prj.conf` enables system and device power management:

```
CONFIG_PM=y
CONFIG_PM_POLICY_DEFAULT=y
CONFIG_PM_DEVICE=y
CONFIG_PM_DEVICE_RUNTIME=y
```

With `CONFIG_PM=y` the kernel enters low-power states when every thread is blocked, and drivers suspend
their devices. To keep the sensors, GPS and debugger working with `CONFIG_PM=y`, the following must be avoided:

1. **Stop modes.** Stop gates the UART and I2C clocks, so GPS bytes are lost and IMU transactions fail.
   Lock the suspend-to-idle state so the CPU only enters WFI sleep with the peripheral clocks running:
   ```c
   pm_policy_state_lock_get(PM_STATE_SUSPEND_TO_IDLE, PM_ALL_SUBSTATES);
   ```
2. **Runtime PM on the I2C bus.** The I2C driver suspends the bus after every transfer, which breaks sensor
   init. Disable runtime PM on `arduino_i2c` before the sensor drivers initialise: 
   `SYS_INIT(..., POST_KERNEL, 60)` and `pm_device_runtime_disable(DEVICE_DT_GET(DT_NODELABEL(arduino_i2c)))`.
3. **A `sleep` pinctrl state on the I2C pins.** On suspend it switches SDA/SCL to analog pins, and the MPU6050
   at `0x68` stops answering. Do not define `pinctrl-1` / `pinctrl-names = "default", "sleep"` on `&arduino_i2c`
   in the board overlay; keep only the `default` state.
4. **Stop mode and the debug port.** In Stop the debug port stops answering (`DBG_STOP` stays disabled unless
   `CONFIG_STM32_ENABLE_DEBUG_SLEEP_STOP=y`). Keeping the CPU out of Stop (point 1) avoids this.

Items 1 and 2 are implemented in `pm_setup()` in [main.c](src/main.c). The LDR ADC keeps using runtime PM
(see [LDR](#ldr)); only `arduino_i2c` has it disabled.

## Hardware components
### LDR

Powered through a GPIO pin so it is only energized while a measurement is being taken. This minimizes power consumption and reduces unnecessary current draw when the sensor is idle. Additionally, the ADC is managed by the Device Runtime Power Management to power off the ADC when not in use in order to save energy.

| LDR pinout | Board pinout |
|---|---|
| `-` | GND |
| `+` | D2 |
| `S` | A0 |

A pull-down resistor (about 100 kΩ) must be placed between A0 and GND. Without it, A0 floats when the LDR breakout is disconnected and the ADC reads an arbitrary value. With the pull-down, a disconnected sensor reads close to 0 V, which the firmware reports as an invalid reading.

The ADC uses 12-bit resolution, so the raw value goes from 0 to 4095. The light percentage is a
linear interpolation between two calibration points measured on each board, `ldr-dark-raw` (0 %)
and `ldr-bright-raw` (100 %) in the `/zephyr,user` node of the board overlay:
`% = (raw - dark) * 100 / (bright - dark)`, clamped to 0-100. A reading outside the calibrated
range is clamped and raises SIMU flag bit 2. Without calibration points the full scale (0-4095) is
used and SIMU flag bit 5 (calibration pending) is raised. In this circuit the raw value falls as the
light rises (Carlos's board: 3747 dark, 512 bright), so without calibration the percentage is inverted.

### RGB

Powered through GPIO pins. 

| LED | Board pinout |
|---|---|
| Red | D4 |
| Green | D7 |
| Blue | D8 |

#### How to have agnostic hardware logic
Omar has a common-cathode RGB LED and Carlos a common-anode RGB LED. How can we configure this abstraction?

The answer is the devicetree. The application code only sets a LED *active* or *inactive*
(`gpio_pin_set_dt()` works with logical levels). Which voltage "active" means is described by the
GPIO flags in the overlay:

- `boards/nucleo_wl55jc.overlay`: `GPIO_ACTIVE_HIGH` (common cathode).
- `boards/carlos.overlay`: overrides the three LED pins with `GPIO_ACTIVE_LOW`, and adds the LDR
  calibration of that board.

The second overlay is added with [EXTRA_DTC_OVERLAY_FILE](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/build/dts/howtos.rst?plain=1#L220-L320), so each member only changes the build command (see [Build and flash](#build-and-flash)). The same source code drives both LEDs.

### Si7021 (temperature and humidity)

Adafruit Si7021 breakout, address `0x40`. Driver: [zephyr-si7021-module](https://codeberg.org/cegea/zephyr-si7021-module), pinned in `west.yml`.

| Si7021 pinout | Board pinout |
|---|---|
| `VIN` | 3V3 |
| `GND` | GND |
| `SCL` | D15 (PA12) |
| `SDA` | D14 (PA11) |

### MPU6050 (IMU)

MPU6050 breakout at address `0x68`, on the same I2C bus as the Si7021 (D14/D15). Driver:
[zephyr-mpu6050-module](https://github.com/master-iot-embedded-group-e/zephyr-mpu6050-module), pinned in `west.yml`.
Axes: X towards the nose (roll), Y to the left (pitch), Z up (yaw).

![IMU axes on the board](docs/imu-axes.jpg)

### PA6H (GPS)

Adafruit Ultimate GPS breakout (PA6H) on USART1 at 9600 baud. Driver:
[zephyr-pa6h-gps-module](https://github.com/master-iot-embedded-group-e/zephyr-pa6h-gps-module), pinned in `west.yml`.

| PA6H pinout | Board pinout |
|---|---|
| `TX` | D0 (PB7, USART1 RX) |
| `RX` | D1 (PB6, USART1 TX) |
| `GND` | GND |

### Button

Button B1 is integrated in the board and in the devicetree it is the `0` alias, configured as `GPIO_ACTIVE_LOW | GPIO_PULL_UP`, so a logical `1` means *pressed*.

## Architecture

`main` runs the control (FSMs, LED, reports) and three threads read the sensors. Each sensor keeps its last reading in
a snapshot protected by a `k_mutex`, and `main` copies it with `*_snapshot_get()` when it needs it: nothing goes
through queues.

![Threads and snapshots](docs/threads.jpg)

## FSM

### Mode

```mermaid
stateDiagram-v2
    [*] --> TEST
    TEST --> NORMAL: B1
    NORMAL --> SIMU: B1
    SIMU --> TEST: B1
```

### Drone state

![Drone state machine](docs/drone-fsm.jpg)

`mov`: the IMU detects motion. `prob`: a crash, roll or pitch above 60°, or a sensor without data.

## Interfaces

| Peripheral | Device | Pins |
|---|---|---|
| I2C2 (`arduino_i2c`) | Si7021 (`0x40`), MPU6050 (`0x68`) | D15 SCL (PA12), D14 SDA (PA11) |
| USART1, 9600 baud | PA6H GPS | D1 TX (PB6), D0 RX (PB7) |
| ADC1 channel 5 | LDR | A0 |
| GPIO | LDR power; RGB LED; button | D2 (PB12); D4 (PB5), D7 (PC1), D8 (PC2); B1 (PA0) |
| LPUART1, 115200 baud | console and MCUmgr, through the ST-LINK virtual COM port | PA2 TX, PA3 RX |

## Bootloader + signed binary

Zephyr includes tools to configure the bootloader and also allows the bootloader to only accept signed images.

### Enable MCUboot

`SB_CONFIG_BOOTLOADER_MCUBOOT=y` in `sysbuild.conf` makes sysbuild build MCUboot as a second image next to the application. `sysbuild.conf` is only read when building with `west build --sysbuild` (see [Build and flash](#build-and-flash)).

### Declare the flash partitions

Our board already defines the flash partitions in the `zephyr/boards/st/nucleo_wl55jc/nucleo_wl55jc.dts` device tree, and those are the ones we use in this project:

```
&flash0 {
	partitions {
		compatible = "fixed-partitions";
		#address-cells = <1>;
		#size-cells = <1>;

		boot_partition: partition@0 {
			label = "mcuboot";
			reg = <0x00000000 DT_SIZE_K(48)>;
			read-only;
		};

		slot0_partition: partition@c000 {
			label = "image-0";
			reg = <0x0000c000 DT_SIZE_K(98)>;
		};

		slot1_partition: partition@24800 {
			label = "image-1";
			reg = <0x00024800 DT_SIZE_K(100)>;
		};

		storage_partition: partition@3d800 {
			label = "storage";
			reg = <0x0003d800 DT_SIZE_K(10)>;
		};
	};
};
```

### Upgrade mode
The upgrade mode is `swap-using-offset`. It is the sysbuild default, so we do not need to change anything.

### What to flash
The build produces two images, flashed in the order of `flash_order` in `build/domains.yaml`: the bootloader
(`build/mcuboot/zephyr/zephyr.hex`) and then the signed application (`build/drone_telemetry/zephyr/zephyr.signed.hex`).
`west flash` writes both; the commands below write them one at a time.

### Generate key for sysbuild
The key needs to be assigned in `sysbuild.conf` in `SB_CONFIG_BOOT_SIGNATURE_KEY_FILE`. How to:

```bash
python3 ../bootloader/mcuboot/scripts/imgtool.py keygen -t ecdsa-p256 -k ../root-ec-p256.pem
```

### Version
Follow [Application version management, VERSION file](https://docs.zephyrproject.org/4.4.2/build/version/index.html#version-file)

### Command to erase memory
```bash
openocd -s "$OPENOCD_DEFAULT_PATH" \
    -f ../zephyr/boards/st/nucleo_wl55jc/support/openocd.cfg \
    -c "reset_config srst_only srst_nogate connect_assert_srst" \
    -c init -c "reset halt" -c "stm32l4x mass_erase 0" -c shutdown
```

### Command to flash the bootloader
```bash
west flash -d build --domain mcuboot -r openocd \
    --cmd-pre-init "reset_config srst_only srst_nogate connect_assert_srst"
```

### Command to flash the signed image
```bash
west flash -d build --domain drone_telemetry -r openocd \
    --cmd-pre-init "reset_config srst_only srst_nogate connect_assert_srst"
```

## Serial update (MCUmgr)

### Configuration
The MCUmgr configuration in `prj.conf` and the `zephyr,uart-mcumgr` chosen node in `boards/nucleo_wl55jc.overlay` follow the [smp_svr sample](https://docs.zephyrproject.org/4.4.2/samples/subsys/mgmt/mcumgr/smp_svr/README.html) (its `prj.conf` + `serial.conf`) and the [SMP transport over UART and console](https://docs.zephyrproject.org/4.4.2/services/device_mgmt/smp_transport.html#uart-serial-and-console).

### Check the image state
```bash
smpmgr --port /dev/ttyACM0 image state-read
```

### Manual update: test, revert, confirm
Build the new version in its own directory (e.g. `VERSION_MINOR = 2` → `-d build/v0.2.0`), then follow the steps below.

The console and SMP share `/dev/ttyACM0`, so close `tio` before each `smpmgr` command: two programs reading one port split the bytes between them. To see the whole boot log, reset with the black RESET button while `tio` is open.

```bash
# 1. tio closed. Upload to slot 1 and mark it for test (HASH of slot 1 from state-read).
smpmgr --port /dev/ttyACM0 image upload build/v0.2.0/drone_telemetry/zephyr/zephyr.signed.bin
smpmgr --port /dev/ttyACM0 image state-read
smpmgr --port /dev/ttyACM0 image state-write <HASH>

# 2. Open the console (exit: Ctrl-t q) and press RESET.
#    MCUboot: "Swap type: test", swap, "Image version: v0.2.0".
#    The app confirms itself after the first tick: "BIN IMAGE CONFIRMED".
tio /dev/ttyACM0

# 3. tio closed. state-read: new image in slot 0, active and confirmed.
smpmgr --port /dev/ttyACM0 image state-read

# 4. Open tio and press RESET: "Swap type: none", the new image stays.
tio /dev/ttyACM0
```

An image that does not confirm itself is reverted on the next reset ("Swap type: revert"). It can still be confirmed by hand with `smpmgr --port /dev/ttyACM0 image state-write --confirm`.

## References

All Zephyr links point to the version this project is built with, **v4.4.2**.

### Zephyr workspace topologies
- [Zephyr topologies](https://docs.zephyrproject.org/latest/develop/west/workspaces.html#topologies-supported)

### Zephyr kernel
- [Threads](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/kernel/services/threads/index.rst?plain=1): `K_THREAD_DEFINE`, priorities, start delay.
- [Scheduling](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/kernel/services/scheduling/index.rst?plain=1): preemptive vs. cooperative priorities.
- [Workqueue threads](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/kernel/services/threads/workqueue.rst?plain=1): `k_work_delayable`, `k_work_reschedule` (button debounce and long press).
- [Message queues](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/kernel/services/data_passing/message_queues.rst?plain=1): `K_MSGQ_DEFINE`, `k_msgq_put` / `k_msgq_get`.
- [Polling API](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/kernel/services/polling.rst?plain=1): `k_poll`, `K_POLL_MODE_NOTIFY_ONLY`, resetting `state` after each call.
- [Events](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/kernel/services/synchronization/events.rst?plain=1): `K_EVENT_DEFINE`, `k_event_post` / `k_event_clear` / `k_event_wait`.
- [Kernel API header](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/include/zephyr/kernel.h): function-level documentation of all the above.
- [Common multithreading problems and their fixes](https://www.zephyrproject.org/common-multithreading-problems-and-their-fixes/) (Zephyr Project blog).

### Zephyr drivers, devicetree and power management
- [GPIO](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/hardware/peripherals/gpio.rst?plain=1): `gpio_dt_spec`, logical levels, pin interrupts and callbacks.
- [ADC](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/hardware/peripherals/adc.rst?plain=1): `adc_dt_spec`, `adc_sequence`, `adc_read_dt`.
- [Devicetree how-tos](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/build/dts/howtos.rst?plain=1#L220-L320): board overlays and `EXTRA_DTC_OVERLAY_FILE`.
- [Device runtime power management](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/services/pm/device_runtime.rst?plain=1): `pm_device_runtime_get` / `put` for the ADC.
- [System power management](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/services/pm/system.rst?plain=1): Stop modes entered from the idle thread (`CONFIG_PM`).
- [Logging](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/services/logging/index.rst?plain=1): modules, levels, deferred mode, rate-limited macros.

### Zephyr board, tools and samples
- [NUCLEO-WL55JC board page](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/boards/st/nucleo_wl55jc/doc/nucleo_wl55jc.rst?plain=1): pinout, supported features, flashing.
- [Building, flashing and debugging with west](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/doc/develop/west/build-flash-debug.rst?plain=1): `west build`, `west flash`, runners.
- [Button sample](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/samples/basic/button/README.rst?plain=1): GPIO interrupt with a callback.
- [ADC devicetree sample](https://github.com/zephyrproject-rtos/zephyr/blob/v4.4.2/samples/drivers/adc/adc_dt/README.rst?plain=1): ADC channel defined in the devicetree.
- [Threads sample](https://docs.zephyrproject.org/latest/samples/basic/threads/README.html): statically defined threads.

### MCUboot and serial update
- [Sysbuild](https://docs.zephyrproject.org/4.4.2/build/sysbuild/index.html): MCUboot built as a second image next to the application.
- [Device Firmware Upgrade](https://docs.zephyrproject.org/4.4.2/services/device_mgmt/dfu.html): MCUboot and MCUmgr in Zephyr.
- [Signing binaries](https://docs.zephyrproject.org/4.4.2/develop/west/sign.html): how the build signs the application with `imgtool`.
- [MCUmgr](https://docs.zephyrproject.org/4.4.2/services/device_mgmt/mcumgr.html): device management over SMP.
- [SMP transport, UART/serial and console](https://docs.zephyrproject.org/4.4.2/services/device_mgmt/smp_transport.html#uart-serial-and-console): SMP frames sharing the console UART.
- [SMP image management group](https://docs.zephyrproject.org/4.4.2/services/device_mgmt/smp_groups/smp_group_1.html): image state, upload, test and confirm (`smpmgr image …`).
- [smp_svr sample](https://docs.zephyrproject.org/4.4.2/samples/subsys/mgmt/mcumgr/smp_svr/README.html): reference for the MCUmgr configuration.
- [MCUboot design](https://docs.mcuboot.com/design.html): slots, swap using offset, test/confirm/revert.
- [MCUboot with Zephyr](https://docs.mcuboot.com/readme-zephyr.html): building and using MCUboot on a Zephyr board.
- [imgtool](https://docs.mcuboot.com/imgtool.html): key generation, signing, `verify`.

### STMicroelectronics documentation
- UM2592 Rev 3, *STM32WL Nucleo-64 board (MB1389)* user manual: board layout, push-buttons (§6.6.2), pin assignment.
- DS13293 Rev 5, *STM32WL55xx/54xx* datasheet.
- RM0453 Rev 6, *STM32WL5x* reference manual: ADC, GPIO, power modes, `DBGMCU`.
- ES0500 Rev 6, *STM32WL55xx/54xx* device errata.
- PM0214 Rev 10, *STM32 Cortex-M4 MCUs and MPUs* programming manual.

### Course and conventions
- *EPC for IoT – Zephyr OS, 4th week: Hands-on lab, exercise specification* (`05_EmbeddedSystems_Hands-on_Exercise_2026_27.pdf`, Moodle).
- [Conventional Commits 1.0.0](https://www.conventionalcommits.org/en/v1.0.0/).
