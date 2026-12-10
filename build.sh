#!/bin/bash

echo "Using Ninja..."

# Get the build configuration (support command-line parameters or interactive input)
CONFIG="$1"
if [ "$CONFIG" != "Debug" ] && [ "$CONFIG" != "Release" ]; then
    echo "========================================"
    echo "Choose build configuration:"
    echo "[1] Debug"
    echo "[2] Release"
    echo "========================================"
    read -p "Enter 1 or 2: " BUILD_CONFIG
    
    if [ "$BUILD_CONFIG" == "1" ]; then
        CONFIG="Debug"
    else
        CONFIG="Release"
    fi
fi

echo ""
echo "Selected configuration: $CONFIG"

# Convert the configuration to CMake parameters
if [ "$CONFIG" == "Debug" ]; then
    BUILD_TYPE="Debug"
    CMAKE_BUILD_TYPE="-DCMAKE_BUILD_TYPE=Debug"
else
    BUILD_TYPE="Release"
    CMAKE_BUILD_TYPE="-DCMAKE_BUILD_TYPE=Release"
fi

# Set the build directory (align with Windows' out/Ninja_xxx)
BUILD_DIR="out/Ninja_$BUILD_TYPE"
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR" || exit

# Generate build files
echo "Generating project files with Ninja ($BUILD_TYPE)..."
cmake ../.. -G Ninja $CMAKE_BUILD_TYPE -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
if [ $? -ne 0 ]; then
    echo "CMake failed!"
    exit 1
fi

# Copy compile_commands.json to the out directory (align with Windows)
if [ ! -f "compile_commands.json" ]; then
    echo "Error: compile_commands.json was not generated!"
    exit 1
fi
cp -f compile_commands.json ../../out/compile_commands.json
echo "compile_commands.json generated and copied to the out directory."

# Start compiling
echo "Building project with Ninja ($BUILD_TYPE)..."
cmake --build .
if [ $? -ne 0 ]; then
    echo "Build failed!"
    exit 1
fi

echo "Build completed successfully!"
# Calculate the project root directory (since we're currently in out/Ninja_Debug, we need to go back two levels)
PROJECT_ROOT=$(cd ../.. && pwd)
echo "Output directory: $PROJECT_ROOT/Binary/$BUILD_TYPE"
echo "compile_commands.json: $PROJECT_ROOT/out/compile_commands.json"
exit 0