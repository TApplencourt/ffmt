"""Small read-only ELF64 and Clang offload-bundle parser for APP resources."""

import struct
from pathlib import Path

MAGIC = b"__CLANG_OFFLOAD_BUNDLE__"


class Elf64:
    def __init__(self, data):
        self.data = bytes(data)
        if self.data[:6] != b"\x7fELF\x02\x01":
            raise ValueError("Expected little-endian ELF64")
        self.machine = struct.unpack_from("<H", self.data, 18)[0]
        offset = struct.unpack_from("<Q", self.data, 40)[0]
        stride, count, names_index = struct.unpack_from("<HHH", self.data, 58)
        headers = [
            struct.unpack_from("<IIQQQQIIQQ", self.data, offset + i * stride) for i in range(count)
        ]
        pos, size = headers[names_index][4:6]
        names = self.data[pos : pos + size]
        self.sections = {}
        self.section_headers = {}
        for index, header in enumerate(headers):
            name = names[header[0] :].split(b"\0", 1)[0].decode()
            self.sections[name] = self.data[header[4] : header[4] + header[5]]
            self.section_headers[name] = {
                "index": index,
                "type": header[1],
                "flags": header[2],
                "size": header[5],
                "link": header[6],
                "entsize": header[9],
            }
        self.symbols = []
        for name, header in self.section_headers.items():
            if header["type"] != 2:
                continue
            blobs = self.sections[name]
            strings = self.sections[self.section_names_by_index()[header["link"]]]
            for offset in range(0, len(blobs), header["entsize"] or 24):
                symbol = struct.unpack_from("<IBBHQQ", blobs, offset)
                symbol_name = strings[symbol[0] :].split(b"\0", 1)[0].decode(errors="replace")
                self.symbols.append(
                    {
                        "name": symbol_name,
                        "info": symbol[1],
                        "other": symbol[2],
                        "section_index": symbol[3],
                        "value": symbol[4],
                        "size": symbol[5],
                    }
                )

    def section_names_by_index(self):
        return {header["index"]: name for name, header in self.section_headers.items()}

    def executable_text_bytes(self):
        return sum(
            header["size"]
            for header in self.section_headers.values()
            if header["flags"] & 0x4 and header["type"] == 1
        )

    def named_symbol(self, name):
        return [
            symbol
            for symbol in self.symbols
            if symbol["name"] == name and (symbol["info"] & 0xF) == 2
        ]


def read(path):
    return Elf64(Path(path).read_bytes())


def hip_fatbin(host_image, target=b"hip-amdgcn-amd-amdhsa--gfx942"):
    section = host_image.sections[".hip_fatbin"]
    if not section.startswith(MAGIC):
        raise ValueError("Missing Clang offload bundle magic")
    count = struct.unpack_from("<Q", section, len(MAGIC))[0]
    offset = len(MAGIC) + 8
    bundles = {}
    for _ in range(count):
        position, size, name_size = struct.unpack_from("<QQQ", section, offset)
        offset += 24
        name = section[offset : offset + name_size]
        offset += name_size
        bundles[name] = section[position : position + size]
    matches = [data for name, data in bundles.items() if name == target]
    if len(matches) != 1:
        raise ValueError(f"Expected one {target!r} bundle, found {list(bundles)}")
    return matches[0]
