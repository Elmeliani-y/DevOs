# DevOS — A Custom x86 Operating System

A real, compiled 32-bit x86 OS featuring a multi-window GUI desktop, interrupt-driven mouse and keyboard handling, memory management, and built-in apps like a terminal and a code editor.

## Prerequisites (Linux / Linux VM / WSL2)

To compile this OS on Linux (like Ubuntu, Debian, or WSL2), you must install the build dependencies and emulator. Run this in your Linux terminal:

```bash
sudo apt update
sudo apt install build-essential gcc-multilib nasm xorriso qemu-system-x86 grub-pc-bin grub-common
```

*(Note: `gcc-multilib` is required to compile `i686` 32-bit code on a 64-bit Linux host without needing a custom cross-compiler!)*

## Building & Running

1. Open a terminal and navigate to this project folder.
2. Build the OS to create `devos.iso`:
   ```bash
   make
   ```
3. Run the OS in the QEMU emulator:
   ```bash
   make run
   ```

## Controls inside DevOS

- **Window Dock:** Click the icons at the bottom (Term, Code, Files) to open new apps.
- **Move Windows:** Click and drag the top gradient title-bar of any window.
- **Close/Minimise:** Click the Red/Yellow circles on the right side of the title bar.
- **Interact:** Click inside the Code Editor to type code, or click in the Terminal.
- **Terminal commands:** Try `ls`, `cat hello.c`, `help`, `free`, `uname`.

### Troubleshooting
- **No Mouse?** In QEMU, your host mouse gets captured. Press `Ctrl + Alt` to release the mouse cursor back to your host machine.
- **Boot loop?** Ensure you installed `gcc-multilib` so Linux doesn't accidentally link 64-bit GCC libraries.
