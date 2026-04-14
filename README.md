# Water Level Monitor

Monitors water depth using a pressure transducer connected to a Raspberry Pi Pico 2W.
Sends a Bluetooth Low Energy (BLE) alert to a phone and prints to the USB serial console when the level drops 4 cm or more from the baseline reading taken at startup.

---

## Hardware required

| Part | Notes |
|---|---|
| Raspberry Pi Pico 2W | RP2350 |
| Pressure sensor | G1/4, 0–80 PSI, 5 V supply, 0.5–4.5 V output (e.g. Amazon B07KJHJNFQ) |
| Resistors | 3.3 kΩ and 7.5 kΩ (voltage divider — see wiring below) |
| Micro-USB cable | Data cable, not charge-only |
| Breadboard + jumper wires | |

### Wiring

The sensor outputs up to 4.5 V but the Pico ADC maximum is 3.3 V.
A resistor voltage divider scales the signal down safely.

```
Sensor 5 V supply ──── VSYS  (pin 39 on Pico)
Sensor GND        ──── GND   (any GND pin)

                   ┌─[R1  3.3 kΩ]─── Sensor OUT (signal wire)
                   │
GPIO 26 (ADC0) ────┤
                   │
                   └─[R2  7.5 kΩ]─── GND
```

At the maximum sensor output of 4.5 V the ADC pin sees **3.12 V** — safely under the 3.3 V limit.

---

## Prerequisites

> **Windows 11 users:** skip this entire Prerequisites section and the Build
> section. Run `setup_windows.ps1` instead — it handles everything automatically.
> See the **Windows 11** section below.

### 1 — Install build tools

**macOS**
```bash
# Install Homebrew if not already installed
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"

brew install cmake ninja git python3 minicom
brew install --cask gcc-arm-embedded          # ARM cross-compiler toolchain
```

**Ubuntu**
```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build git python3 \
    gcc-arm-none-eabi libnewlib-arm-none-eabi \
    libstdc++-arm-none-eabi-newlib minicom
```

Verify the compiler is installed:
```bash
arm-none-eabi-gcc --version
# Expected: arm-none-eabi-gcc 12.x or 13.x
```

### 2 — Get the Pico SDK

```bash
mkdir -p ~/pico
cd ~/pico
git clone https://github.com/raspberrypi/pico-sdk.git
cd pico-sdk
git submodule update --init --recursive   # pulls in TinyUSB and other dependencies
```

Add the SDK path to your shell profile so CMake can find it:

**macOS** (`~/.zshrc`) / **Ubuntu** (`~/.bashrc`):
```bash
echo 'export PICO_SDK_PATH=$HOME/pico/pico-sdk' >> ~/.zshrc   # macOS
echo 'export PICO_SDK_PATH=$HOME/pico/pico-sdk' >> ~/.bashrc  # Ubuntu
source ~/.zshrc   # or source ~/.bashrc
```

---

## Configuration

`config.h` is pre-configured with sensible defaults. You can adjust two values
if needed:

```c
#define ALERT_DROP_CM      4.0f    /* trigger alert after this many cm drop  */
#define SAMPLE_INTERVAL_MS 10000   /* how often to read the sensor (ms)      */
```

No network or email setup is required. Alerts are sent over Bluetooth to your
phone and printed to the USB serial console.

---

## Build

**macOS / Ubuntu** — run the setup script:
```bash
./setup.sh
```

**Windows 11** — see the Windows 11 section below.

A successful build produces `water_monitor.uf2` inside the `build/` directory.

---

## Windows 11

The build tools are Linux-based, so on Windows we use **WSL2** (Windows
Subsystem for Linux) — a built-in Windows 11 feature that runs a small Ubuntu
Linux environment in the background. You do not need to know anything about
Linux; the script handles it.

### One-time setup

1. Open the **Start Menu**, search for **PowerShell**, right-click it and
   choose **Run as Administrator**

2. In the blue window, paste this and press Enter — it allows running local
   scripts:
   ```
   Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
   ```
   Type **Y** and press Enter when prompted.

3. Navigate to the project folder, e.g.:
   ```
   cd C:\Users\YourName\Downloads\water_monitor
   ```

4. Run the setup script:
   ```
   .\setup_windows.ps1
   ```

5. **If it says WSL2 needs to be installed:** it will install it and then tell
   you to restart. Restart your computer. After restarting, Ubuntu will open
   automatically and ask you to choose a Linux username and password — these
   can be anything, they are only used inside the Linux environment. Once you
   see a `$` prompt, close that window, then run `.\setup_windows.ps1` again.

6. **On all subsequent runs** (e.g. after editing `config.h`) you do not need
   Administrator — just open a normal PowerShell, navigate to the folder, and
   run `.\setup_windows.ps1` again.

### Flashing on Windows

When the build finishes the script tells you exactly where `water_monitor.uf2`
is. To flash it:

1. Hold **BOOTSEL** on the Pico, plug in the USB cable, release BOOTSEL
2. A drive called **RPI-RP2** appears in File Explorer
3. Drag and drop `water_monitor.uf2` onto that drive
4. The drive disappears automatically — the Pico is now running the firmware

### Monitoring serial output on Windows

Install **PuTTY** (free, from putty.org), then:

1. Open **Device Manager** → **Ports (COM & LPT)**
   Note the COM number listed for the Pico, e.g. `COM3`
2. Open PuTTY → set **Connection type** to **Serial**
3. Set **Serial line** to `COM3` (or whatever your number is) and **Speed** to
   `115200`, then click **Open**

---

## Flash to the Pico 2W

1. Hold the **BOOTSEL** button on the Pico
2. While holding it, plug the Micro-USB cable into your computer
3. Release BOOTSEL — the Pico mounts as a USB drive named **RPI-RP2**
4. Copy the firmware:

**macOS**
```bash
cp build/water_monitor.uf2 /Volumes/RPI-RP2/
```

**Ubuntu**
```bash
cp build/water_monitor.uf2 /media/$USER/RPI-RP2/
```

The drive disappears automatically once the copy is complete and the Pico reboots into the new firmware.

---

## Monitor serial output

The Pico prints status messages over USB serial at 115200 baud.
Find the serial port first:

**macOS**
```bash
ls /dev/tty.usbmodem*
# e.g. /dev/tty.usbmodem1101
```

**Ubuntu**
```bash
ls /dev/ttyACM*
# e.g. /dev/ttyACM0
# If permission denied: sudo usermod -aG dialout $USER  (then log out and back in)
```

Connect with minicom:
```bash
# macOS
minicom -b 115200 -D /dev/tty.usbmodem1101

# Ubuntu
minicom -b 115200 -D /dev/ttyACM0
```

Press **Ctrl-A then X** to quit minicom.

### Expected output

```
=== Water Level Monitor ===
[sensor] baseline depth = 42.30 cm
[BLE] advertising as "WaterMonitor"
[sensor] depth = 42.28 cm  |  drop from baseline = 0.02 cm
[sensor] depth = 42.31 cm  |  drop from baseline = -0.01 cm
...
[BLE] phone connected (handle 0x0040)
[sensor] depth = 38.10 cm  |  drop from baseline = 4.20 cm
[alert] 4.2 cm drop detected
```

The phone simultaneously receives over BLE:
```
depth=38.10 cm  drop=4.20 cm
*** WATER LEVEL ALERT: dropped 4.2 cm ***
Please conserve water until the level recovers.
```

---

## Connect with a phone

The Pico advertises over BLE as **WaterMonitor**.  Use a free BLE terminal app
to receive live depth readings and alerts on your phone.

**Android — Serial Bluetooth Terminal** (by Kai Morich)
1. Install the app from the Play Store
2. Open the app → tap the menu icon → **Devices**
3. Switch to the **Bluetooth LE** tab and tap **Scan**
4. Tap **WaterMonitor** in the list, then tap **Connect**
5. Enable notifications when the app prompts you

**iOS — LightBlue** (by Punch Through)
1. Install the app from the App Store
2. Tap **WaterMonitor** in the scan list
3. Scroll to the characteristic whose UUID ends in **…0003**
4. Tap it, then tap **Listen for notifications**

Readings arrive every 10 seconds.  When an alert fires, it is appended to the
reading message so you see both in one notification.

---

## Testing the alert without draining the tank

You can trigger a test alert by briefly lowering the sensor in the water until
the depth reading drops 4 cm, or by temporarily shorting R2 to simulate a
lower pressure voltage.

Alternatively, reduce `ALERT_DROP_CM` in `config.h` to `0.5f` for a quick
bench test, then restore it to `4.0f` for deployment.

---

## Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| No serial output | Charge-only cable | Use a data-capable Micro-USB cable |
| Depth reads 0 cm | Voltage divider wired wrong | Verify R1/R2 orientation; measure ADC pin voltage with a multimeter |
| "WaterMonitor" not visible in app | BLE not advertising yet | Wait a few seconds after power-on; check serial output for `[BLE] advertising` |
| Phone connects but no readings arrive | Notifications not enabled | In the app, explicitly enable / subscribe to notifications on the TX characteristic |
| Windows: script won't run | Execution policy blocked | Run `Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser` in PowerShell first |
| Windows: `wsl` not found | WSL2 not installed | Run `setup_windows.ps1` as Administrator — it installs WSL2 |
| Windows: RPI-RP2 drive doesn't appear | Wrong cable or BOOTSEL not held | Hold BOOTSEL *before* plugging in; try a different cable |
| Windows: COM port not in Device Manager | Driver missing | Go to Device Manager → Action → Scan for hardware changes |

---

## Project structure

```
water_monitor/
├── CMakeLists.txt        # build configuration
├── config.h              # alert thresholds and hardware settings — edit this
├── btstack_config.h      # BTstack BLE feature flags (no editing needed)
├── water_monitor.gatt    # BLE GATT service definition (no editing needed)
├── main.c                # application logic
├── pseudocode.md         # plain-English walkthrough of the program logic
├── setup.sh              # automated build script (macOS / Ubuntu)
├── setup_windows.ps1     # automated build script (Windows 11)
└── README.md             # this file
```
