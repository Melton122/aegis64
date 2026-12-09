#!/bin/sh
# Aegis64 Package Build System
# Usage: pkg_build.sh <name> <version> <sources...>

NAME=$1
VERSION=$2
shift 2

if [ -z "$NAME" ] || [ -z "$VERSION" ]; then
    echo "Usage: pkg_build.sh <name> <version> <sources...>"
    exit 1
fi

echo "Building package: $NAME v$VERSION"
echo "Sources: $@"

# Create build directory
mkdir -p "pkg/$NAME"

# Create package metadata
cat > "pkg/$NAME/PKGINFO" << EOF
name=$NAME
version=$VERSION
description=Aegis64 package
author=Aegis64 User
EOF

# Compile sources
for src in "$@"; do
    echo "  Compiling $src"
    x86_64-elf-gcc -ffreestanding -O2 -Wall -c "$src" -o "pkg/$NAME/$(basename $src .c).o"
done

echo "Package $NAME v$VERSION built successfully."
