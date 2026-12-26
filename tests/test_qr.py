#!/usr/bin/env python3
"""The app's QR pictures against those of two other generators, dot by dot, and read by OpenCV.
Needs segno, qrcode, opencv-python-headless and build/qr-test.exe (tests/qr-test.c with core/qr.c and core/util/strings.c).
segno fills the unused rest of a picture in another way, so it is only asked for texts that leave none (122 letters)."""
import base64, os, subprocess, sys
import cv2, numpy, qrcode, segno
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
b = lambda n: base64.urlsafe_b64encode(os.urandom(n)).decode().rstrip("=")
def ours(texts):
    out = subprocess.run([os.path.join(HERE, "build", "qr-test.exe")], input="\n".join(texts) + "\n", capture_output=True, text=True, timeout=30).stdout.split("\n")
    return [numpy.array([int(c) for c in l.split()[1]], dtype=numpy.uint8).reshape(int(l.split()[0]), -1) for l in out[:len(texts)]]
def by_segno(t, v, m): return numpy.array([list(r) for r in segno.make(t, version=v, error="m", mask=m, mode="byte", boost_error=False, micro=False).matrix], dtype=numpy.uint8)
def by_qrcode(t, v, m):
    q = qrcode.QRCode(version=v, error_correction=qrcode.constants.ERROR_CORRECT_M, mask_pattern=m, border=0); q.add_data(qrcode.util.QRData(t.encode(), mode=qrcode.util.MODE_8BIT_BYTE)); q.make(fit=False); return numpy.array(q.get_matrix(), dtype=numpy.uint8)
bad = 0
for name, texts, other in (("addresses, qrcode", ["https://aaayd.github.io/SensusLichess-login/#" + b(32) + b(16) for _ in range(100)], by_qrcode), ("full pictures, segno", [b(90) + b(1) for _ in range(150)], by_segno)):
    pics = ours(texts); same = sum(any(numpy.array_equal(a, other(t, (len(a) - 17) // 4, m)) for m in range(8)) for t, a in zip(texts, pics))
    read = sum(any(cv2.QRCodeDetector().detectAndDecode(numpy.kron(numpy.pad(255 - 255 * a, 4, constant_values=255), numpy.ones((k, k), dtype=numpy.uint8)))[0] == t for k in (8, 5, 7, 11)) for t, a in zip(texts, pics))
    print("%s: %d of %d the same (length %d, %d dots wide), OpenCV reads %d" % (name, same, len(texts), len(texts[0]), len(pics[0]), read)); bad += same != len(texts)
sys.exit(bad)
