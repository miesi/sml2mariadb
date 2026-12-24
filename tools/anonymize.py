#!/usr/bin/env python3
"""Remove the meter identity from a recorded SML file.

Usage: anonymize.py IN OUT NUMBER

The script changes these data and keeps the length of each item:
  - the server ID (OBIS 0.0.9 and the serverId of each message):
    the last 5 bytes become 00 00 00 00 NUMBER
  - the public key (OBIS 129-129:199.130.5): all bytes become 00
Then it calculates the CRC of each SML message and of each frame again.
The values of the meter (power, energy) do not change.
"""
import sys

ESC = b"\x1b\x1b\x1b\x1b"
START = ESC + b"\x01\x01\x01\x01"
PUBKEY_OBIS = bytes.fromhex("8181c78205ff")


def crc_x25(data):
    fcs = 0xFFFF
    for b in data:
        fcs ^= b
        for _ in range(8):
            fcs = (fcs >> 1) ^ 0x8408 if fcs & 1 else fcs >> 1
    fcs ^= 0xFFFF
    # sml_crc16_calculate() of libsml swaps the bytes
    return ((fcs & 0xFF) << 8) | (fcs >> 8)


def tl(buf, pos):
    """Read a type-length field. Return (type, length, header_len)."""
    b = buf[pos]
    typ = (b >> 4) & 0x07
    length = b & 0x0F
    n = 1
    while b & 0x80:
        b = buf[pos + n]
        length = (length << 4) | (b & 0x0F)
        n += 1
    return typ, length, n


def walk(buf, pos, nodes):
    """Parse one element. Add (start, data_start, end, type, children) to nodes."""
    if buf[pos] == 0x01:  # optional element is not there
        nodes.append((pos, pos + 1, pos + 1, None, []))
        return pos + 1
    typ, length, n = tl(buf, pos)
    if typ == 0x07:  # list: length is the number of elements
        children = []
        p = pos + n
        for _ in range(length):
            p = walk(buf, p, children)
        nodes.append((pos, pos + n, p, typ, children))
        return p
    nodes.append((pos, pos + n, pos + length, typ, []))
    return pos + length


def anonymize_payload(p, server_id, new_id):
    p = bytearray(p.replace(server_id, new_id))
    pos = 0
    while pos < len(p) and p[pos] != 0x00:
        msg = []
        end = walk(p, pos, msg)
        start, _, _, _, elems = msg[0]
        body = elems[3]
        # body: list (tag, choice). Find val_list entries with the public key.
        stack = [body]
        while stack:
            node = stack.pop()
            kids = node[4]
            if len(kids) == 7 and kids[0][3] == 0 and \
                    bytes(p[kids[0][1]:kids[0][2]]) == PUBKEY_OBIS:
                v = kids[5]
                p[v[1]:v[2]] = bytes(v[2] - v[1])
            stack.extend(kids)
        crc_elem = elems[4]
        crc = crc_x25(bytes(p[start:crc_elem[0]]))
        p[crc_elem[1]] = crc >> 8
        p[crc_elem[1] + 1] = crc & 0xFF
        pos = end + 1  # end of message: 0x00
    return bytes(p)


def main():
    src, dst, number = sys.argv[1], sys.argv[2], int(sys.argv[3])
    data = open(src, "rb").read()
    out = bytearray()
    pos = data.find(START)
    frames = 0
    server_id = None
    while pos >= 0:
        end = data.find(ESC + b"\x1a", pos + 8)
        if end < 0 or end + 8 > len(data):
            break
        frame = data[pos:end + 8]
        pad = frame[-3]
        payload = frame[8:-8]
        if ESC in payload:
            sys.exit("escape sequence in payload, not supported")
        if server_id is None:
            i = payload.find(bytes.fromhex("0b06454d48"))
            server_id = payload[i + 1:i + 11]
            new_id = server_id[:5] + bytes(4) + bytes([number])
        body = anonymize_payload(payload[:len(payload) - pad], server_id, new_id)
        frame = START + body + bytes(pad) + ESC + bytes([0x1A, pad])
        crc = crc_x25(frame)
        out += frame + bytes([crc >> 8, crc & 0xFF])
        frames += 1
        pos = data.find(START, end + 8)
    open(dst, "wb").write(out)
    print("%s: %d frames, server ID %s -> %s" % (dst, frames, server_id.hex(), new_id.hex()))


if __name__ == "__main__":
    main()
