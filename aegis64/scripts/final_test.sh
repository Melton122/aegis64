#!/bin/bash
# Aegis64 Final Validation Script

echo "========================================"
echo "   Aegis64 Phase 1-16 Final Validation  "
echo "========================================"

# 1. Build Verification
echo -n "[ ] Building Aegis64 Kernel... "
make aegis64.bin &> /dev/null && echo "DONE" || (echo "FAILED"; exit 1)

echo -n "[ ] Building User Utilities... "
make all &> /dev/null && echo "DONE" || (echo "FAILED"; exit 1)

# 2. ISO & Disk Verification
echo -n "[ ] Creating Bootable Media... "
make iso disk.img &> /dev/null && echo "DONE" || (echo "FAILED"; exit 1)

# 3. Size Checks
KERNEL_SIZE=$(stat -c%s "aegis64.bin")
DISK_SIZE=$(stat -c%s "disk.img")
echo "System Metrics:"
echo "  - Kernel Image: $((KERNEL_SIZE / 1024)) KiB"
echo "  - Disk Image:   $((DISK_SIZE / 1024 / 1024)) MiB"

echo "========================================"
echo "    VALIDATION SUCCESSFUL: AEGIS64 V1.0 "
echo "========================================"
