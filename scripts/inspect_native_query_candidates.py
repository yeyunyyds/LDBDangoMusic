"""Offline PE evidence for native query experiments. Never executes or approves DLL code."""
import argparse
import hashlib
import json
import re
import struct
from verify_source_binaries import PE

def inspect(path):
    image = PE(path)
    # Source-order candidates only; the MSVC binary may differ.
    slots = {"EngineTraceClient003": {"TraceRay": 5, "SetupBox": 7, "BatchTrace": 8,
                                     "EnumerateBox": 10, "AllocList": 19, "FreeList": 20},
             "SpatialPartition001": {"EnumerateBox": 13, "EnumerateSphere": 14}}
    results = []
    def rva(offset):
        for start, _, raw, size in image.sections:
            if raw <= offset < raw + size:
                return start + offset - raw
        raise ValueError("offset outside mapped section")
    for name, methods in slots.items():
        for match in re.finditer(re.escape(name.encode() + b"\0"), image.data):
            try:
                signature = b"\x68" + struct.pack("<I", image.base + rva(match.start())) + b"\x68"
                for registration in re.finditer(re.escape(signature), image.data):
                    try:
                        factory = struct.unpack_from("<I", image.data, registration.start() + 6)[0] - image.base
                        code = image.read(factory, 6)
                        if code[0] != 0xb8 or code[5] != 0xc3:
                            continue
                        obj = struct.unpack_from("<I", code, 1)[0] - image.base
                        try:
                            table = image.pointer(obj) - image.base
                        except ValueError:
                            # Global partition is constructed in zero-filled memory.
                            # Only use the statically reviewed constructor for the known DLL.
                            if name != 'SpatialPartition001' or obj != 0x6b6348 or hashlib.sha256(image.data).hexdigest() != 'd451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3':
                                raise
                            if image.read(0x1f1d08, 2) != b'\xc7\x07':
                                raise ValueError('Constructor signature mismatch')
                            table = image.pointer(0x1f1d0a) - image.base
                        evidence = {}
                        for label, slot in methods.items():
                            entry = image.pointer(table + slot * 4) - image.base
                            evidence[label] = {"source_candidate_slot": slot, "rva": hex(entry),
                                               "entry_16": image.read(entry, 16).hex()}
                        results.append({"interface": name, "object_rva": hex(obj), "table_rva": hex(table),
                                        "factory_rva": hex(factory), "methods": evidence})
                    except (ValueError, struct.error):
                        continue
            except (ValueError, struct.error):
                continue
    return {"sha256": hashlib.sha256(image.data).hexdigest(), "timestamp": image.timestamp,
            "image_size": image.image_size, "interfaces": results, "runtime_dispatch_verified": False,
            "note": "Candidates only: disassemble, verify calling convention and complete ownership/ABI; no runtime dispatch authorized."}

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine")
    print(json.dumps(inspect(parser.parse_args().engine), indent=2))
