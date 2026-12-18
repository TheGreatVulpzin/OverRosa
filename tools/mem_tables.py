"""Ranks the global tables of the client by the memory they really use (slice S13).

Run the game with SR_MEM_PAGES=100 (it writes mem_pages.bin in the folder of the program), then:
    python -I tools/mem_tables.py build/hook/overrosa_client_native_smoke.map path/to/mem_pages.bin
The link map gives the address of each variable. The size of a variable is the distance to the next one, so a table that is followed by padding
looks a little bigger than it is.
"""
import re
import struct
import sys


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    syms, section = [], None
    for line in open(sys.argv[1], errors="replace"):
        m = re.match(r"\s*0003:([0-9a-f]{8})\s+(\S+)\s+([0-9a-f]{8})", line)
        if m:
            syms.append((int(m.group(1), 16), m.group(2)))
        m = re.match(r"\s*0003:00000000\s+([0-9a-f]{8})H", line)
        if m and section is None:
            section = int(m.group(1), 16)
    syms.sort()
    data = open(sys.argv[2], "rb").read()
    rva, size = struct.unpack_from("<II", data, 0)
    pages = data[8:]
    rows = []
    for i, (start, name) in enumerate(syms):
        end = syms[i + 1][0] if i + 1 < len(syms) else section
        first, last = start // 4096, (end - 1) // 4096
        used = sum(1 for p in range(first, min(last, len(pages) - 1) + 1) if pages[p] == 1)
        # Count only whole pages inside the variable, plus the part of the border pages, so two neighbors do not both own a page.
        rows.append((used * 4096 if last > first else (end - start) * (pages[first] == 1), end - start, name))
    rows.sort(reverse=True)
    print("%-44s %10s %10s %6s" % ("table", "size MB", "own RAM MB", "%"))
    for used, total, name in rows[:25]:
        print("%-44s %10.1f %10.1f %5.0f%%" % (name[:44], total / 1048576, used / 1048576, 100.0 * used / max(total, 1)))
    resident = sum(1 for b in pages if b == 1) * 4096
    shared = sum(1 for b in pages if b & 2) * 4096
    print("section .data: %.1f MB reserved, %.1f MB own pages in RAM (%.0f%%), %.1f MB shared pages" % (size / 1048576, resident / 1048576, 100.0 * resident / size, shared / 1048576))
    return 0


if __name__ == "__main__":
    sys.exit(main())
