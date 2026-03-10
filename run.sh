#!/bin/bash

# Unified Run Script for WPE Simple GL Example
# This script starts Weston and auto-launches the WPE application.

# 1. Setup Environment
REAL_USER=${SUDO_USER:-$USER}
export XDG_RUNTIME_DIR="/run/user/$(id -u)"
if [ "$EUID" -eq 0 ]; then
    export XDG_RUNTIME_DIR="/run/user/0"
fi
mkdir -p "$XDG_RUNTIME_DIR"
chmod 0700 "$XDG_RUNTIME_DIR"

# 2. Locate WPE Backend
export LD_LIBRARY_PATH="/usr/local/lib:/usr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH"

WPE_BACKEND_LOCATIONS=(
    "/usr/local/lib/libWPEBackend-fdo-1.0.so"
    "/usr/local/lib/aarch64-linux-gnu/libWPEBackend-fdo-1.0.so"
    "/usr/local/lib/aarch64-linux-gnu/libWPEBackend-fdo-1.0.so.1"
    "/usr/lib/aarch64-linux-gnu/libWPEBackend-fdo-1.0.so"
)
EXPORT_WPE_BACKEND_LIBRARY=""
for loc in "${WPE_BACKEND_LOCATIONS[@]}"; do
    if [ -e "$loc" ]; then
        EXPORT_WPE_BACKEND_LIBRARY="$loc"
        break
    fi
done

# Create symlink for default backend (needed by some libwpe versions)
if [ -n "$EXPORT_WPE_BACKEND_LIBRARY" ]; then
    ln -sf "$EXPORT_WPE_BACKEND_LIBRARY" "$(pwd)/build/libWPEBackend-default.so"
fi

# 3. Prepare Application Wrapper (for autolaunch)
APP_DIR="$(pwd)"
WIDTH=${1:-1024}
HEIGHT=${2:-768}
CONTENT=${3:-build/index.html}

# Absolute path to content
CONTENT_PATH="$APP_DIR/$CONTENT"

# Place wrapper and ini in APP_DIR to avoid noexec issues in /run/user/0
WRAPPER_SCRIPT="$APP_DIR/wpe-wrapper.sh"
WESTON_INI="$APP_DIR/weston-wpe.ini"

cat <<EOF > "$WRAPPER_SCRIPT"
#!/bin/sh
export LD_LIBRARY_PATH="/usr/local/lib:/usr/lib/aarch64-linux-gnu:\$LD_LIBRARY_PATH"
export WPE_BACKEND_LIBRARY="$EXPORT_WPE_BACKEND_LIBRARY"
export XDG_RUNTIME_DIR="$XDG_RUNTIME_DIR"
export WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1
export WEBKIT_INSPECTOR_HTTP_SERVER=0.0.0.0:9222
# Wait for Weston to settle
sleep 2
cd "$APP_DIR/build"
exec ./wpe-simple-gl $WIDTH $HEIGHT "$CONTENT_PATH"
EOF
chmod +x "$WRAPPER_SCRIPT"

# 4. Prepare Weston Config (Black Background + Autolaunch)
cat <<EOF > "$WESTON_INI"
[core]
idle-time=0
require-input=false

[shell]
locking=false
panel-position=none
background-color=0xff000000

[autolaunch]
path=$WRAPPER_SCRIPT
EOF

echo "--- WPE Standalone Run ---"
echo "Starting Weston with Autolaunch..."
echo "Content: $CONTENT ($WIDTH x $HEIGHT)"
echo "Wrapper: $WRAPPER_SCRIPT"
echo "--------------------------"

# 5. Launch
WESTON_MAJOR_VERSION=$(weston --version | cut -d' ' -f2 | cut -d'.' -f1)

# Using drm-backend for direct rendering without X11
# --tty=1 is needed on RPi but fails on Ubuntu 24.04 (amd64)
# --continue-without-outputs prevents Weston from exiting if no monitor is connected
WESTON_ARGS="--config=$WESTON_INI -B drm-backend.so"

if [ "$WESTON_MAJOR_VERSION" -ge 11 ]; then
    WESTON_ARGS="$WESTON_ARGS --continue-without-outputs"
fi

if [[ "$(uname -m)" == "aarch64" ]]; then
    WESTON_ARGS="$WESTON_ARGS --tty=1"
fi

exec weston $WESTON_ARGS
