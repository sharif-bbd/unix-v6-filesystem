# Unix V6 Filesystem

A fully functional implementation of the **UNIX Version 6 filesystem** written in C. The project covers the full filesystem stack from raw sector I/O up to FUSE-based mounting, allowing the resulting filesystem image to be browsed like any native directory.

## Overview

UNIX V6 (1975) uses a compact on-disk layout that remains a reference design for teaching operating systems. This project re-implements its core subsystems from scratch, with a focus on correctness, low-level memory management, and POSIX integration via FUSE.

## Features

| Layer | Description |
|---|---|
| **Sector I/O** | Raw 512-byte sector reads from disk image files |
| **Superblock** | Filesystem metadata parsing and validation |
| **Inodes** | Inode read/write, size computation, small/large file distinction |
| **File layer** | Sequential and offset-based file content reads across indirect blocks |
| **Directories** | Directory entry traversal, path resolution, recursive listing |
| **Bitmap allocator** | Efficient free-block and free-inode tracking with a cursor-based allocator |
| **Write support** | Inode and block allocation, file creation, and content writing |
| **FUSE integration** | Mount a `.uv6` disk image as a real filesystem (`getattr`, `readdir`, `read`) |

## Architecture

```
done/
├── sector.c/h        # Disk I/O: read raw 512-byte sectors
├── mount.c/h         # Mount/unmount filesystem, load superblock & bitmaps
├── inode.c/h         # Inode access, size helpers, allocation
├── filev6.c/h        # File open/read/write via inode + sector chain
├── direntv6.c/h      # Directory entry parsing and path lookup
├── bmblock.c/h       # Bitmap block allocator for blocks and inodes
├── u6fs_fuse.c/h     # FUSE callbacks (getattr, readdir, read)
├── u6fs_utils.c/h    # Filesystem dump and diagnostic utilities
└── u6fs.c            # CLI entry point
```

## Build & Run

**Requirements:** `clang`, `libfuse` (FUSE 2.x), `pkg-config`

```bash
# Build
make

# List filesystem contents
./u6fs <disk.uv6> tree

# Mount as a real directory (requires FUSE)
mkdir mnt
./u6fs <disk.uv6> fuse mnt
ls mnt/
fusermount -u mnt   # unmount
```

## Technical Highlights

- **Indirect block support:** large files use a single level of indirection (up to 7 × 256 × 512 B ≈ 917 KB), faithfully replicating the original V6 layout.
- **Bitmap allocator:** a `uint64_t`-array bitmap with a rolling cursor minimises allocation scans for both blocks and inodes.
- **FUSE mount:** the filesystem image can be explored with standard tools (`ls`, `cat`, `find`) once mounted, validating the full implementation end-to-end.
- **Address sanitizer enabled by default** in the build for memory-safety verification.

## Skills Demonstrated

- Systems programming in C (pointers, manual memory management, bit manipulation)
- Operating systems concepts: filesystems, inodes, bitmaps, POSIX file API
- FUSE userspace filesystem development
- Low-level debugging with AddressSanitizer and Valgrind
