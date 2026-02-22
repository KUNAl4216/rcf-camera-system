#!/bin/bash
# Script to view captured YUYV frames

if [ $# -lt 1 ]; then
    echo "Usage: $0 <frame_file.raw>"
    echo "Example: $0 frame_0.raw"
    exit 1
fi

FRAME_FILE=$1

if [ ! -f "$FRAME_FILE" ]; then
    echo "Error: File '$FRAME_FILE' not found"
    exit 1
fi

# Check if ffplay is installed
if ! command -v ffplay &> /dev/null; then
    echo "Error: ffplay not found. Install with: sudo apt-get install ffmpeg"
    exit 1
fi

# Get frame size (default: 640x480 from current test)
WIDTH=${2:-640}
HEIGHT=${3:-480}

echo "Playing $FRAME_FILE as ${WIDTH}x${HEIGHT} YUYV..."
echo "Press ESC or Q to close player"

ffplay -f rawvideo -pixel_format yuyv422 -video_size ${WIDTH}x${HEIGHT} "$FRAME_FILE"
