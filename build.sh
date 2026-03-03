#!/bin/bash

# LPV Simulator Build Script
# Builds the ACAP application for aarch64 (default) or armv7hf

set -e

ARCH="${1:-aarch64}"
VERSION="12.5.0"
UBUNTU_VERSION="24.04"
REPO="axisecp"

echo "Building LPV Simulator for architecture: $ARCH"

# Create build directory
mkdir -p build

# Build with Docker
docker build \
    --build-arg ARCH=$ARCH \
    --build-arg VERSION=$VERSION \
    --build-arg UBUNTU_VERSION=$UBUNTU_VERSION \
    --build-arg REPO=$REPO \
    -t lpv_simulator:$ARCH \
    .

# Extract the built EAP file with correct ownership
docker run --rm \
    -v "$(pwd)/build:/output" \
    --user "$(id -u):$(id -g)" \
    lpv_simulator:$ARCH \
    sh -c "cp /opt/app/*.eap /output/ 2>/dev/null || true && \
           cp /opt/app/*.eap.sha256 /output/ 2>/dev/null || true"

echo ""
echo "Build complete! Output files in ./build/"
ls -la build/
