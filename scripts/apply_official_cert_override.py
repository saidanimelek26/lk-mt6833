from __future__ import annotations

import hashlib
import struct
import sys
from dataclasses import dataclass
from pathlib import Path


MAGIC = 0x58881688
EXT_MAGIC = 0x58891689
HEADER_SIZE = 512
IMAGE_HASH_ALIGNMENT = 16


@dataclass
class Tlv:
    tag: bytes
    first_tag: int
    start: int
    content_start: int
    content_end: int
    end: int


@dataclass
class Record:
    name: str
    header: bytearray
    data: bytes
    alignment: int
    is_extended: bool
    image_list_end: int


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def align_up(value: int, alignment: int) -> int:
    if alignment <= 1:
        return value
    return (value + alignment - 1) & ~(alignment - 1)


def effective_alignment(raw_alignment: int, is_extended: bool) -> int:
    alignment = raw_alignment if is_extended else 8
    if alignment <= 1 or alignment > 0x100000:
        return 1
    return alignment


def parse_records(data: bytes) -> tuple[list[Record], bytes]:
    records: list[Record] = []
    pos = 0
    consumed = 0
    while pos + HEADER_SIZE <= len(data) and len(records) < 256:
        if u32(data, pos) != MAGIC:
            break
        is_extended = u32(data, pos + 48) == EXT_MAGIC
        header_size = u32(data, pos + 52) if is_extended else HEADER_SIZE
        if header_size < HEADER_SIZE or header_size > 0x100000 or pos + header_size > len(data):
            raise ValueError("invalid MKIMG header size")
        data_size = u32(data, pos + 4)
        if is_extended:
            data_size |= u32(data, pos + 72) << 32
        data_start = pos + header_size
        data_end = data_start + data_size
        if data_end > len(data):
            raise ValueError("MKIMG partition exceeds image size")
        name = data[pos + 8 : pos + 40].split(b"\x00", 1)[0].decode("ascii", "replace").strip()
        alignment = effective_alignment(u32(data, pos + 68), is_extended)
        records.append(
            Record(
                name=name,
                header=bytearray(data[pos : pos + header_size]),
                data=bytes(data[data_start:data_end]),
                alignment=alignment,
                is_extended=is_extended,
                image_list_end=u32(data, pos + 64),
            )
        )
        consumed = align_up(data_end, alignment)
        if is_extended and (u32(data, pos + 64) & 0xFFFFFFFF) == 1:
            pos = consumed
            break
        pos = consumed
    else:
        pos = consumed
    return records, bytes(data[pos:]) if pos < len(data) else b""


def emit_record(record: Record) -> bytes:
    header = bytearray(record.header)
    struct.pack_into("<I", header, 4, len(record.data) & 0xFFFFFFFF)
    if record.is_extended:
        struct.pack_into("<I", header, 72, (len(record.data) >> 32) & 0xFFFFFFFF)
    struct.pack_into("<I", header, 64, record.image_list_end & 0xFFFFFFFF)
    padding = (-len(record.data)) % record.alignment if record.alignment > 1 else 0
    return bytes(header) + record.data + b"\x00" * padding


def serialize_records(records: list[Record], trailing: bytes) -> bytes:
    return b"".join(emit_record(record) for record in records) + trailing


def read_reference_record(path: Path, expected_name: str) -> Record:
    data = path.read_bytes()
    records, trailing = parse_records(data)
    if trailing or len(records) != 1:
        raise ValueError(f"invalid reference record file: {path}")
    record = records[0]
    if record.name != expected_name:
        raise ValueError(f"unexpected reference record name in {path}")
    return record


def encode_length(length: int) -> bytes:
    if length < 0x80:
        return bytes([length])
    body = length.to_bytes((length.bit_length() + 7) // 8, "big")
    return bytes([0x80 | len(body)]) + body


def encode_tlv(tag: bytes, content: bytes) -> bytes:
    return tag + encode_length(len(content)) + content


def bitstring(payload: bytes) -> bytes:
    return encode_tlv(b"\x03", b"\x00" + payload)


def read_tlv(data: bytes, pos: int, end: int) -> Tlv:
    if pos >= end:
        raise ValueError("unexpected end of DER data")
    start = pos
    first = data[pos]
    pos += 1
    if (first & 0x1F) == 0x1F:
        while True:
            if pos >= end:
                raise ValueError("truncated DER tag")
            current = data[pos]
            pos += 1
            if not (current & 0x80):
                break
    tag = bytes(data[start:pos])
    if pos >= end:
        raise ValueError("truncated DER length")
    length_byte = data[pos]
    pos += 1
    if length_byte & 0x80:
        count = length_byte & 0x7F
        if count == 0 or count > 4 or pos + count > end:
            raise ValueError("invalid DER length")
        length = int.from_bytes(data[pos : pos + count], "big")
        pos += count
    else:
        length = length_byte
    content_end = pos + length
    if content_end > end:
        raise ValueError("DER element exceeds buffer")
    return Tlv(tag, first, start, pos, content_end, content_end)


def parse_children(data: bytes, start: int, end: int) -> list[Tlv]:
    children = []
    pos = start
    while pos < end:
        node = read_tlv(data, pos, end)
        children.append(node)
        pos = node.end
    if pos != end:
        raise ValueError("DER children do not fill element")
    return children


def bitstring_octets(data: bytes, node: Tlv) -> bytes:
    if node.first_tag != 0x03 or node.content_end - node.content_start < 1:
        raise ValueError("invalid DER BIT STRING")
    if data[node.content_start] != 0:
        raise ValueError("unsupported DER BIT STRING")
    return bytes(data[node.content_start + 1 : node.content_end])


def cert2_oid_tlvs(cert: bytes) -> tuple[bytes, bytes]:
    root = read_tlv(cert, 0, len(cert))
    if root.first_tag != 0x30 or root.end != len(cert):
        raise ValueError("invalid cert2 root")
    root_children = parse_children(cert, root.content_start, root.content_end)
    if not root_children or root_children[0].first_tag != 0x30:
        raise ValueError("invalid cert2 body")
    fields = parse_children(cert, root_children[0].content_start, root_children[0].content_end)
    if len(fields) <= 14:
        raise ValueError("invalid cert2 field count")
    image_oid = fields[9]
    header_oid = fields[13]
    if image_oid.first_tag != 0x06 or header_oid.first_tag != 0x06:
        raise ValueError("invalid cert2 hash OIDs")
    if len(bitstring_octets(cert, fields[10])) != 32 or len(bitstring_octets(cert, fields[14])) != 32:
        raise ValueError("invalid cert2 digest sizes")
    return (
        bytes(cert[header_oid.start : header_oid.end]),
        bytes(cert[image_oid.start : image_oid.end]),
    )


def build_override_block(cert: bytes, header_hash: bytes, image_hash: bytes) -> bytes:
    header_oid, image_oid = cert2_oid_tlvs(cert)
    content = header_oid + bitstring(header_hash) + image_oid + bitstring(image_hash)
    return encode_tlv(b"\xa0", content)


def partition_hashes(record: Record) -> tuple[bytes, bytes]:
    header_hash = hashlib.sha256(bytes(record.header[:HEADER_SIZE])).digest()
    padding = (-len(record.data)) % IMAGE_HASH_ALIGNMENT
    image_hash = hashlib.sha256(record.data + b"\x00" * padding).digest()
    return header_hash, image_hash


def following_certificates(records: list[Record], index: int) -> list[Record]:
    result = []
    for record in records[index + 1 :]:
        if not record.name.lower().startswith("cert"):
            break
        result.append(record)
    return result


def make_override_cert2(reference_cert2: bytes, lk_record: Record) -> bytes:
    header_hash, image_hash = partition_hashes(lk_record)
    return build_override_block(reference_cert2, header_hash, image_hash) + reference_cert2


def verify_output(data: bytes, lk_payload: bytes, cert1_data: bytes, cert2_data: bytes) -> None:
    records, trailing = parse_records(data)
    if trailing:
        raise ValueError("unexpected trailing data in output")
    lk_index = next((i for i, record in enumerate(records) if record.name == "lk"), None)
    if lk_index is None:
        raise ValueError("lk partition not found in output")
    lk_record = records[lk_index]
    certs = following_certificates(records, lk_index)
    if lk_record.data != lk_payload:
        raise ValueError("lk payload changed during processing")
    if [record.name for record in certs] != ["cert1", "cert2"]:
        raise ValueError("invalid lk certificate layout in output")
    if certs[0].data != cert1_data or certs[1].data != cert2_data:
        raise ValueError("certificate verification failed in output")


def main(argv: list[str]) -> int:
    if len(argv) != 4:
        print(f"usage: {Path(argv[0]).name} <lk.img> <cert1_lk.img> <cert2_lk.img>", file=sys.stderr)
        return 2
    image_path = Path(argv[1])
    cert1_ref = read_reference_record(Path(argv[2]), "cert1")
    cert2_ref = read_reference_record(Path(argv[3]), "cert2")
    original = image_path.read_bytes()
    records, trailing = parse_records(original)
    lk_index = next((i for i, record in enumerate(records) if record.name == "lk"), None)
    if lk_index is None:
        raise ValueError("lk partition not found")
    lk_record = records[lk_index]
    lk_payload = bytes(lk_record.data)
    override_cert2 = make_override_cert2(cert2_ref.data, lk_record)
    existing = following_certificates(records, lk_index)
    if existing:
        if [record.name for record in existing] != ["cert1", "cert2"]:
            raise ValueError("unsupported existing lk certificate layout")
        if existing[0].data != cert1_ref.data:
            raise ValueError("existing cert1 does not match the reference certificate")
        if existing[1].data not in (cert2_ref.data, override_cert2):
            raise ValueError("existing cert2 does not match the reference certificate")
        existing[1].data = override_cert2
    else:
        cert1_record = Record(
            name=cert1_ref.name,
            header=bytearray(cert1_ref.header),
            data=bytes(cert1_ref.data),
            alignment=cert1_ref.alignment,
            is_extended=cert1_ref.is_extended,
            image_list_end=0,
        )
        cert2_record = Record(
            name=cert2_ref.name,
            header=bytearray(cert2_ref.header),
            data=override_cert2,
            alignment=cert2_ref.alignment,
            is_extended=cert2_ref.is_extended,
            image_list_end=0,
        )
        records[lk_index + 1 : lk_index + 1] = [cert1_record, cert2_record]
    output = serialize_records(records, trailing)
    verify_output(output, lk_payload, cert1_ref.data, override_cert2)
    temp_path = image_path.with_name(image_path.name + ".tmp")
    temp_path.write_bytes(output)
    temp_path.replace(image_path)
    print(f"Applied official cert1 and cert2 override to {image_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
