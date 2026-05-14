#!/bin/bash
# Aegis64 Universal Build Script

echo "Aegis64: Building for all platforms..."

# 1. Check for dependencies
if ! command -v x86_64-elf-gcc &> /dev/null
then
    echo "x86_64-elf-gcc not found. Please install cross-compiler."
    exit 1
fi

# 2. Build kernel and utilities
make clean
make all

# 3. Create ISO
make iso

echo "Build complete! aegis64.iso is ready."
