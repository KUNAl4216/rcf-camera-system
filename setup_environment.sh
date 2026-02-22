#!/bin/bash
# ============================================================
# RCF Camera System - Environment Setup Script
# ============================================================
# Run on a fresh Ubuntu 22.04+ or Raspberry Pi OS machine.
# Usage: chmod +x setup_environment.sh && ./setup_environment.sh
# ============================================================

set -e  # Exit on any error

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

log_info()  { echo -e "${GREEN}[INFO]${NC} $1"; }
log_warn()  { echo -e "${YELLOW}[WARN]${NC} $1"; }
log_error() { echo -e "${RED}[ERROR]${NC} $1"; }

PROJECT_ROOT="$(cd "$(dirname "$0")" && pwd)"

echo "============================================================"
echo "  RCF Camera System - Environment Setup"
echo "============================================================"
echo "  Project root: $PROJECT_ROOT"
echo "  Platform:     $(uname -s) $(uname -m)"
echo "  OS:           $(lsb_release -ds 2>/dev/null || cat /etc/os-release | grep PRETTY_NAME | cut -d= -f2)"
echo "============================================================"
echo ""

# ── 1. System Update ──────────────────────────────────────────
log_info "Step 1/9: Updating system packages..."
sudo apt update -y
sudo apt upgrade -y

# ── 2. Core Build Tools ──────────────────────────────────────
log_info "Step 2/9: Installing compiler toolchain..."
sudo apt install -y \
    build-essential \
    g++ \
    make \
    pkg-config

# Verify compiler
if g++ --version >/dev/null 2>&1; then
    GCC_VERSION=$(g++ -dumpversion)
    log_info "GCC version: $GCC_VERSION"
    MAJOR=$(echo "$GCC_VERSION" | cut -d. -f1)
    if [ "$MAJOR" -lt 11 ]; then
        log_warn "GCC $GCC_VERSION detected. C++17 requires GCC 11+."
        log_warn "Consider: sudo apt install g++-13"
    fi
else
    log_error "g++ not found after installation!"
    exit 1
fi

# ── 3. Required Libraries ────────────────────────────────────
log_info "Step 3/9: Installing required libraries..."

# H.264 software encoding (libx264)
sudo apt install -y libx264-dev

# Verify x264
if pkg-config --exists x264 2>/dev/null; then
    X264_VER=$(pkg-config --modversion x264)
    log_info "libx264 version: $X264_VER"
else
    log_error "libx264-dev installation failed!"
    exit 1
fi

# JPEG compression (libjpeg-turbo) — needed by rcf-network-server MJPEG streamer
sudo apt install -y libjpeg-dev

# Verify libjpeg
if dpkg -s libjpeg-dev >/dev/null 2>&1; then
    JPEG_VER=$(dpkg -s libjpeg-dev | grep Version | awk '{print $2}')
    log_info "libjpeg-dev version: $JPEG_VER"
else
    log_error "libjpeg-dev installation failed!"
    exit 1
fi

# ── 4. Optional Tools ────────────────────────────────────────
log_info "Step 4/9: Installing optional tools..."
sudo apt install -y \
    cmake \
    v4l-utils \
    ffmpeg \
    git \
    gdb \
    valgrind \
    || log_warn "Some optional packages failed (non-critical)"

# ── 5. Raspberry Pi Specific ─────────────────────────────────
log_info "Step 5/9: Checking for Raspberry Pi..."
if [ -f /proc/device-tree/model ]; then
    PI_MODEL=$(cat /proc/device-tree/model)
    log_info "Raspberry Pi detected: $PI_MODEL"

    # Pi-specific packages
    sudo apt install -y libraspberrypi-dev 2>/dev/null || true

    # Check hardware encoder
    if [ -e /dev/video11 ]; then
        log_info "Hardware encoder found at /dev/video11"
    else
        log_warn "Hardware encoder not found at /dev/video11"
        log_warn "  Check: v4l2-ctl --list-devices"
    fi
else
    log_info "Not a Raspberry Pi (using software encoding)"
fi

# ── 6. Camera Access ─────────────────────────────────────────
log_info "Step 6/9: Configuring camera access..."

# Add user to video group
if groups "$USER" | grep -q video; then
    log_info "User '$USER' is already in 'video' group"
else
    sudo usermod -aG video "$USER"
    log_warn "Added '$USER' to 'video' group. Logout and login for it to take effect."
fi

# Check for camera devices
if ls /dev/video* >/dev/null 2>&1; then
    log_info "Camera devices found:"
    ls -la /dev/video* 2>/dev/null | while read line; do echo "  $line"; done
    if command -v v4l2-ctl >/dev/null 2>&1; then
        echo ""
        v4l2-ctl --list-devices 2>/dev/null | while read line; do echo "  $line"; done
    fi
else
    log_warn "No camera devices found at /dev/video*"
fi

# ── 7. Build Directory ───────────────────────────────────────
log_info "Step 7/9: Preparing build directories..."
mkdir -p "$PROJECT_ROOT/build/lib"
mkdir -p "$PROJECT_ROOT/build/bin"
mkdir -p "$PROJECT_ROOT/build/obj"

# ── 8. Verification ──────────────────────────────────────────
log_info "Step 8/9: Checking network port availability..."

# Check if port 8554 is free (used by mediaserver.app)
if command -v ss >/dev/null 2>&1; then
    if ss -tlnp 2>/dev/null | grep -q ':8554'; then
        log_warn "Port 8554 is already in use. mediaserver.app uses port 8554."
        log_warn "  Check: ss -tlnp | grep 8554"
    else
        log_info "Port 8554 is available for mediaserver.app"
    fi
fi

# ── 9. Verification ──────────────────────────────────────────
log_info "Step 9/9: Verifying setup..."

echo ""
echo "============================================================"
echo "  Setup Verification"
echo "============================================================"

check_tool() {
    if command -v "$1" >/dev/null 2>&1; then
        VERSION=$($1 --version 2>&1 | head -1)
        echo -e "  ${GREEN}[OK]${NC}  $1: $VERSION"
    else
        echo -e "  ${RED}[MISS]${NC} $1: not found"
    fi
}

check_tool g++
check_tool make
check_tool pkg-config
check_tool cmake
check_tool ffmpeg
check_tool ffplay
check_tool ffprobe
check_tool v4l2-ctl
check_tool git
check_tool gdb

echo ""
echo "  Libraries:"
if pkg-config --exists x264 2>/dev/null; then
    echo -e "  ${GREEN}[OK]${NC}  libx264:   $(pkg-config --modversion x264)"
else
    echo -e "  ${RED}[MISS]${NC} libx264:   not found (needed for H.264 software encoding)"
fi

if dpkg -s libjpeg-dev >/dev/null 2>&1; then
    JPEG_VER=$(dpkg -s libjpeg-dev | grep Version | awk '{print $2}')
    echo -e "  ${GREEN}[OK]${NC}  libjpeg:   $JPEG_VER"
else
    echo -e "  ${RED}[MISS]${NC} libjpeg:   not found (needed for MJPEG streaming)"
fi

echo ""
echo "============================================================"
echo "  Setup complete!"
echo "============================================================"
echo ""
echo "  Quick start:"
echo "    cd $PROJECT_ROOT"
echo "    make all              # Build everything"
echo "    ./mediaserver.app     # Run live camera → browser"
echo "    # Open: http://localhost:8554"
echo ""
echo "  Individual targets:"
echo "    make test_camera      # Camera capture test"
echo "    make test_encoder     # H.264 encoding test (saves output.h264)"
echo "    make all BUILD=release # Optimized release build"
echo ""
