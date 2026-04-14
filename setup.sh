#!/usr/bin/env bash
# setup.sh — one-shot build script for the water level monitor
#
# Supports macOS (Homebrew) and Ubuntu/Debian.
# Run once to install tools and clone the SDK, then again any time you
# edit config.h and want to rebuild.
#
# Usage:
#   chmod +x setup.sh
#   ./setup.sh

set -euo pipefail

# ── Colour helpers ─────────────────────────────────────────────────────────────
RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'; NC='\033[0m'
info()  { echo -e "${GREEN}[setup]${NC} $*"; }
warn()  { echo -e "${YELLOW}[setup]${NC} $*"; }
error() { echo -e "${RED}[setup]${NC} $*" >&2; exit 1; }

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SDK_DIR="$HOME/pico/pico-sdk"
SDK_TAG="2.2.0"

# ── Detect OS ──────────────────────────────────────────────────────────────────
if [[ "$OSTYPE" == darwin* ]]; then
    OS=mac
elif [[ "$OSTYPE" == linux-gnu* ]]; then
    OS=ubuntu
else
    error "Unsupported OS: $OSTYPE — only macOS and Ubuntu are supported."
fi
info "Detected OS: $OS"

# ── Step 1: Install build tools ────────────────────────────────────────────────
info "Checking build tools..."

if [[ "$OS" == mac ]]; then
    if ! command -v brew &>/dev/null; then
        info "Installing Homebrew..."
        /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
        # Add brew to PATH for Apple Silicon Macs
        eval "$(/opt/homebrew/bin/brew shellenv 2>/dev/null || /usr/local/bin/brew shellenv)"
    fi
    for pkg in cmake ninja git python3 minicom; do
        brew list "$pkg" &>/dev/null || brew install "$pkg"
    done
    if ! command -v arm-none-eabi-gcc &>/dev/null; then
        info "Installing ARM toolchain (gcc-arm-embedded)..."
        brew install --cask gcc-arm-embedded
    fi
else
    sudo apt-get update -qq
    sudo apt-get install -y \
        build-essential cmake ninja-build git python3 \
        gcc-arm-none-eabi libnewlib-arm-none-eabi \
        libstdc++-arm-none-eabi-newlib minicom
fi

arm-none-eabi-gcc --version | head -1 || error "ARM toolchain not found after install."
info "Build tools OK."

# ── Step 2: Clone Pico SDK ─────────────────────────────────────────────────────
if [[ ! -d "$SDK_DIR/.git" ]]; then
    info "Cloning Pico SDK $SDK_TAG (this takes a few minutes)..."
    mkdir -p "$HOME/pico"
    git clone --branch "$SDK_TAG" \
        https://github.com/raspberrypi/pico-sdk.git "$SDK_DIR"
    info "Initialising submodules (mbedTLS, lwIP, TinyUSB...)..."
    git -C "$SDK_DIR" submodule update --init --recursive
else
    info "Pico SDK already present at $SDK_DIR — skipping clone."
fi

export PICO_SDK_PATH="$SDK_DIR"

# ── Step 3: Apply SDK patches ──────────────────────────────────────────────────
#
# Pico SDK 2.2.0 ships with altcp_tls_mbedtls.c that directly accesses
# mbedTLS 3.6 struct members which are now private:
#
#   out_left        — use MBEDTLS_PRIVATE() accessor instead
#   session.start   — only exists when MBEDTLS_HAVE_TIME is defined;
#                     guard it with #if so it compiles without a RTC
#
# These patches are idempotent: re-running setup.sh won't double-apply them.

ALTCP="$SDK_DIR/src/rp2_common/pico_lwip/altcp_tls_mbedtls.c"

info "Checking SDK patches..."

# Patch 1 — out_left (3 occurrences)
if grep -q "ssl_context\.out_left" "$ALTCP"; then
    warn "Applying patch 1: ssl_context.out_left → MBEDTLS_PRIVATE(out_left)"
    # sed -i works differently on macOS vs GNU; use a .bak file for portability
    sed -i.bak \
        's/ssl_context\.out_left/ssl_context.MBEDTLS_PRIVATE(out_left)/g' \
        "$ALTCP"
    rm -f "${ALTCP}.bak"
else
    info "Patch 1 already applied."
fi

# Patch 2 — session->data.start (Python handles the multiline replacement cleanly)
if grep -q "session->data\.start" "$ALTCP" && \
   ! grep -q "MBEDTLS_HAVE_TIME" "$ALTCP"; then
    warn "Applying patch 2: guard session->data.start with MBEDTLS_HAVE_TIME"
    python3 - "$ALTCP" <<'PYEOF'
import sys
with open(sys.argv[1], 'r') as f:
    src = f.read()
old = (
    '    if (session->data.start)\n'
    '      ret = mbedtls_ssl_set_session(&state->ssl_context, &session->data);'
)
new = (
    '    /* session->data.start only exists when MBEDTLS_HAVE_TIME is defined.\n'
    '     * Without it, skip the staleness check and always attempt restoration. */\n'
    '#if defined(MBEDTLS_HAVE_TIME)\n'
    '    if (session->data.start)\n'
    '#endif\n'
    '      ret = mbedtls_ssl_set_session(&state->ssl_context, &session->data);'
)
if old in src:
    src = src.replace(old, new)
    with open(sys.argv[1], 'w') as f:
        f.write(src)
    print("Patch 2 applied.")
else:
    print("Patch 2: pattern not found — may already be applied.")
PYEOF
else
    info "Patch 2 already applied."
fi

# ── Step 4: Verify config.h is filled in ──────────────────────────────────────
CONFIG="$SCRIPT_DIR/config.h"
if grep -q "TODO" "$CONFIG"; then
    echo ""
    warn "────────────────────────────────────────────────────────"
    warn "  config.h still contains TODO placeholders."
    warn "  Open config.h and fill in:"
    warn "    • WIFI_SSID / WIFI_PASSWORD"
    warn "    • SENDGRID_API_KEY"
    warn "    • ALERT_FROM_EMAIL (must be verified in SendGrid)"
    warn "    • ALERT_RECIPIENTS[]"
    warn ""
    warn "  Then re-run: ./setup.sh"
    warn "────────────────────────────────────────────────────────"
    echo ""
    exit 0
fi

# ── Step 5: Build ──────────────────────────────────────────────────────────────
info "Building water_monitor..."
BUILD_DIR="$SCRIPT_DIR/build"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

cmake .. -DPICO_BOARD=pico2_w -G Ninja > /dev/null
ninja -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu)"

echo ""
info "────────────────────────────────────────────────────────"
info "  Build complete!  Firmware: build/water_monitor.uf2"
info ""
info "  To flash:"
info "    1. Hold BOOTSEL on the Pico, plug in USB, release."
if [[ "$OS" == mac ]]; then
info "    2. cp build/water_monitor.uf2 /Volumes/RPI-RP2/"
else
info "    2. cp build/water_monitor.uf2 /media/\$USER/RPI-RP2/"
fi
info ""
info "  To monitor serial output:"
if [[ "$OS" == mac ]]; then
info "    minicom -b 115200 -D /dev/tty.usbmodem\$(ls /dev/tty.usbmodem* 2>/dev/null | head -1 | grep -o '[0-9]*')"
else
info "    minicom -b 115200 -D /dev/ttyACM0"
fi
info "────────────────────────────────────────────────────────"
