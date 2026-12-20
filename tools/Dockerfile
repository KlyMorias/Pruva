# Only development tools live in this image. Build with an empty context
# so a local worktree, SSH credentials and VM disks cannot enter its layers.
FROM debian:13-slim@sha256:353279db7fe205451ab3aaf24621c31ce51c344b72fc8a1e9e8003dc03833747 AS base
ENV LANG=C.UTF-8 LC_ALL=C.UTF-8 PYTHONDONTWRITEBYTECODE=1 HOME=/tmp
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential binutils nasm xorriso python3 python3-pil \
    librsvg2-2 libgdk-pixbuf-2.0-0 qemu-system-x86 qemu-utils ovmf \
    mtools dosfstools exfatprogs ipxe-qemu seabios \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /pruva
CMD ["make", "-j4"]

FROM base AS full
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    libasound2-dev ffmpeg poppler-utils python3-numpy python3-cryptography \
    python3-docx python3-xlsxwriter python3-openpyxl python3-icalendar \
    python3-fonttools python3-reportlab python3-pypdf python3-fitz \
    && rm -rf /var/lib/apt/lists/*
