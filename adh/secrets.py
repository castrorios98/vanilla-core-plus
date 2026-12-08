import re, ctypes, os
from ctypes import wintypes

SECRET_PATTERNS = [re.compile(r"(?i)(api[_-]?key|token|password|secret)\s*[:=]\s*\S+")]

def redact(text: str) -> str:
    out = text
    for p in SECRET_PATTERNS:
        out = p.sub(lambda m: m.group(0).split("=")[0] + "=***" if "=" in m.group(0) else m.group(0).split(":")[0] + ":***", out)
    return out

def dpapi_protect(data: bytes) -> bytes:
    class DATA_BLOB(ctypes.Structure):
        _fields_ = [("cbData", wintypes.DWORD), ("pbData", ctypes.POINTER(ctypes.c_byte))]
    in_blob = DATA_BLOB(len(data), ctypes.cast(ctypes.create_string_buffer(data), ctypes.POINTER(ctypes.c_byte)))
    out_blob = DATA_BLOB()
    if not ctypes.windll.crypt32.CryptProtectData(ctypes.byref(in_blob), None, None, None, None, 0, ctypes.byref(out_blob)):
        raise RuntimeError("DPAPI protect failed")
    return ctypes.string_at(out_blob.pbData, out_blob.cbData)

def dpapi_unprotect(data: bytes) -> bytes:
    class DATA_BLOB(ctypes.Structure):
        _fields_ = [("cbData", wintypes.DWORD), ("pbData", ctypes.POINTER(ctypes.c_byte))]
    in_blob = DATA_BLOB(len(data), ctypes.cast(ctypes.create_string_buffer(data), ctypes.POINTER(ctypes.c_byte)))
    out_blob = DATA_BLOB()
    if not ctypes.windll.crypt32.CryptUnprotectData(ctypes.byref(in_blob), None, None, None, None, 0, ctypes.byref(out_blob)):
        raise RuntimeError("DPAPI unprotect failed")
    return ctypes.string_at(out_blob.pbData, out_blob.cbData)
