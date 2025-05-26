FROM ubuntu:22.04

# Install dependencies
RUN apt update && apt install -y \
    build-essential cmake \
    libsdl2-dev libsdl2-image-dev \
    libgl1-mesa-dev libx11-dev \
    git wget unzip pkg-config \
    libfreetype6-dev

# Set up working directory
WORKDIR /app

# Copy project files into container
COPY . .

# Build the project
RUN cmake -S . -B build && cmake --build build

# GUI support
ENV DISPLAY=:0

# Default run
CMD ["./build/ImageClickViewer"]
