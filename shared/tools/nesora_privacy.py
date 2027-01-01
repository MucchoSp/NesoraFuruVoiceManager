# SPDX-License-Identifier: MIT
"""Check the bytes to be published, never edit the source tree."""
import hashlib
import json
import re

# Keep character exports consistent with src/DistributionPrivacy.cpp.
LOCAL = re.compile(r"(?<![a-z])[a-z]:[\\/]|\\\\|file:/|%(?:userprofile|localappdata|appdata|temp|tmp)%"
                   r"|(?:^|[\s\"' (])/(?:users/|home/|mnt/|/)", re.I | re.ASCII)
SECRET = re.compile(r"password=|token=|api_key=|-----begin private key-----", re.I)
PRIVATE_KEYS = {"password", "token", "access_token", "apikey", "api_key",
                "privatenote", "privatememo", "private_note", "private_memo"}
CONTACT = re.compile(r"[\w.+-]{1,64}@[\w.-]{1,253}\.[a-zA-Z]{2,}|(?<!\d)0\d{1,4}[-‐]\d{1,4}[-‐]\d{4}(?!\d)")
# Inspect path strings in both narrow and wide MSVC diagnostics, including
# __FILE__ in linked libraries built outside a Windows user profile.
_PATH_PATTERN = r'[a-z]:(?!//)[\\/](?:users[\\/]|[^:\x00-\x1f<>*?|"]{1,1536}\.(?:pdb|cpp|h|hpp|c|cc|hxx)\b)'
BUILD_PATH = re.compile(_PATH_PATTERN.encode("ascii"), re.I)
WIDE_DRIVE = re.compile(rb'[a-z]\0:\0[\\/]\0', re.I)
WIDE_PATH = re.compile(_PATH_PATTERN, re.I | re.ASCII)


def has_build_path(data):
    # Control bytes in binary tables cannot be part of a Windows path. Check
    # UTF-16 as characters, since those same bytes can occur inside valid kanji.
    if BUILD_PATH.search(data):
        return True
    for drive in WIDE_DRIVE.finditer(data):
        start = drive.start()
        if WIDE_PATH.match(data[start:start + 4096].decode("utf-16le", "replace")):
            return True
    return False


def unique_object(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("Duplicate JSON key")
    return result


def check(value, name):
    """Return whether a possible public contact needs review. Never echo matched text."""
    contact = False
    if isinstance(value, str):
        if LOCAL.search(value) or SECRET.search(value) or "\x00" in value:
            raise ValueError(f"Check local path, credential or NUL in {name}")
        return bool(CONTACT.search(value))
    if isinstance(value, dict):
        for key, child in value.items():
            if key.lower() in PRIVATE_KEYS and child not in (None, "", [], {}):
                raise ValueError(f"Check private field in {name}")
            contact |= check(key, name)
            contact |= check(child, name)
    elif isinstance(value, list):
        for child in value:
            contact |= check(child, name)
    return contact


def check_character(relative, data, value, reviews):
    # Approval covers only contact details, only in this exact outbound file.
    contact = check(relative, relative) | check(value, relative)
    if contact and reviews.get(relative) != hashlib.sha256(data).hexdigest():
        raise ValueError(f"Review contact information in {relative} before adding its SHA-256 to reviewedContacts")


def check_package(archive):
    """Run both on individual output and on ZIPs selected for a full release."""
    for entry in archive.infolist():
        name = entry.filename
        if name.lower().endswith((".exe", ".dll")):
            with archive.open(entry) as source:
                tail = b""
                while True:
                    chunk = source.read(1024 * 1024)
                    if not chunk:
                        break
                    data = tail + chunk
                    if has_build_path(data):
                        raise ValueError(f"Local user or build path in {name}. Rebuild the Release target.")
                    tail = data[-4096:]
        elif name == "README.txt" or name.lower().endswith(".json"):
            if entry.file_size > 16 * 1024 * 1024:
                raise ValueError(f"Oversized distribution document: {name}")
            text = archive.read(entry).decode("utf-8-sig")
            value = text if name == "README.txt" else json.loads(text, object_pairs_hook=unique_object)
            if check(value, name):
                raise ValueError(f"Review contact information in {name}")


def clean_image(data, name):
    """Strip descriptive chunks, thumbnails and trailing data. Keep compressed pixels."""
    def require(ok):
        if not ok:
            raise ValueError(f"Invalid PNG or JPEG structure: {name}")

    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        out = bytearray(data[:8])
        pos, pixels = 8, False
        while pos + 12 <= len(data):
            size = int.from_bytes(data[pos:pos+4], "big")
            end = pos + size + 12
            tag = data[pos+4:pos+8]
            require(end <= len(data) and (pos != 8 or (tag == b"IHDR" and size == 13)))
            pixels |= tag == b"IDAT"
            if tag not in (b"tEXt", b"iTXt", b"zTXt", b"eXIf", b"tIME"):
                out.extend(data[pos:end])
            pos = end
            if tag == b"IEND":
                require(pixels and not size)
                return bytes(out)
        require(False)

    require(data.startswith(b"\xff\xd8"))
    out = bytearray(data[:2])
    pos, scanning, pixels = 2, False, False
    while pos < len(data):
        if scanning:
            end = data.find(b"\xff", pos)
            require(end >= 0)
            out.extend(data[pos:end])
            pos = end
        start = pos
        require(data[pos] == 255)
        while pos < len(data) and data[pos] == 255:
            pos += 1
        require(pos < len(data))
        tag = data[pos]
        pos += 1
        if tag == 0xd9 and pixels:
            return bytes(out) + b"\xff\xd9"
        if scanning and (tag == 0 or 0xd0 <= tag <= 0xd7):
            out.extend(data[start:pos])
            continue
        require(tag != 0 and not 0xd0 <= tag <= 0xd9 and pos + 2 <= len(data))
        size = int.from_bytes(data[pos:pos+2], "big")
        end = pos + size
        require(size >= 2 and end <= len(data))
        payload = data[pos+2:end]
        if ((tag != 0xfe and not 0xe0 <= tag <= 0xef) or
                (tag == 0xe0 and len(payload) == 14 and payload.startswith(b"JFIF\0")) or
                (tag == 0xe2 and payload.startswith(b"ICC_PROFILE\0")) or
                (tag == 0xee and len(payload) == 12 and payload.startswith(b"Adobe"))):
            out.extend(data[start:end])
        scanning = tag == 0xda
        pixels |= scanning
        pos = end
    require(False)
