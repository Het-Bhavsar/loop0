"""Compiles MCUboot's own code for this computer with the band's memory map and cuts the power at every step of an update.
Needs a Zephyr workspace with MCUboot. python3 test_boot.py [every n-th step] [a firmware .bin to use]"""
import os, re, subprocess, sys, tempfile
from pathlib import Path
Z = Path(os.environ.get('ZEPHYR_WORKSPACE', Path.home() / 'zephyrproject')); M = Z / 'bootloader/mcuboot'; H = Path(__file__).resolve().parent
PY = Z / '.venv/bin/python3'; C = M / 'sim/mcuboot-sys/csupport'; B = M / 'boot/bootutil/src'; T = M / 'ext/tinycrypt/lib'; A = M / 'ext/mbedtls-asn1'
if not M.exists(): sys.exit('no MCUboot in ' + str(Z))
def go(*a, **k):
    p = subprocess.run([str(x) for x in a], capture_output=True, text=True, **k)
    if p.returncode: sys.exit((p.stdout + p.stderr)[-3000:])
    return p.stdout
dts = (H / '../boards/loop0/loop0/loop0.dts').read_text(); part = {l: (int(a, 16), int(s, 16)) for l, a, s in re.findall(r'(\w+): partition@\w+ \{[^}]*?reg = <(0x\w+) (0x\w+)>', dts)}
run = (C / 'run.c').read_text(); st = re.search(r'struct sim_context \{(.*?)\n\};', run, re.S)[1]; rest = st.split('c_catch_asserts;')[1].replace('\n', ' '); torn = re.search(r'flash_torn\w*', rest)[0]
with tempfile.TemporaryDirectory() as t:
    t = Path(t); img = M / 'scripts/imgtool.py'; size = part['slot0_partition'][1]
    def sign(name, key, src, ver): go(PY, img, 'sign', '-k', t / key, '--header-size', '0x200', '--align', 16, '--max-align', 16, '-v', ver, '-S', hex(size), src, t / name)
    for k in ('mine.pem', 'other.pem'): go(PY, img, 'keygen', '-k', t / k, '-t', 'ecdsa-p256')
    real = Path(sys.argv[2]).read_bytes() if len(sys.argv) > 2 else bytes(512) + os.urandom(167000)
    (t / 'a.bin').write_bytes(bytes(512) + os.urandom(150000)); (t / 'b.bin').write_bytes(real)
    sign('old', 'mine.pem', t / 'a.bin', '0.11.0'); sign('new', 'mine.pem', t / 'b.bin', '0.12.0'); sign('foreign', 'other.pem', t / 'b.bin', '0.12.0')
    b = bytearray((t / 'new').read_bytes()); b[90000] ^= 1; (t / 'bad').write_bytes(b)
    p = go(PY, img, 'getpub', '-k', t / 'mine.pem'); d = re.search(r'\{(.*?)\}', p, re.S)[1]; k = len(re.findall('0x', d)); (t / 'pub.h').write_text(f'static const unsigned char pub[] = {{{d}}};\nstatic const unsigned int pub_len = {k};\n')
    (t / 'map.h').write_text(''.join(f'#define {n} {part[p + "_partition"][i]:#x}\n' for n, p, i in (('SLOT0', 'slot0', 0), ('SIZE0', 'slot0', 1), ('SLOT1', 'slot1', 0), ('SIZE1', 'slot1', 1))))
    src = [C / 'run.c'] + [B / (f + '.c') for f in 'image_validate bootutil_find_key bootutil_img_hash bootutil_img_security_cnt image_ecdsa loader swap_misc swap_scratch swap_move swap_offset caps bootutil_misc bootutil_area bootutil_loader bootutil_public tlv fault_injection_hardening'.split()]
    src += [T / f'source/{f}.c' for f in 'utils sha256 ecc ecc_dsa ecc_platform_specific'.split()] + [A / f'src/{f}.c' for f in ('platform_util', 'asn1parse')]
    inc = [t, C, C / 'mcuboot_config', B, M / 'boot/bootutil/include', M / 'boot/zephyr/include', T / 'include', A / 'include']
    d = ['MCUBOOT_SIGN_EC256', 'MCUBOOT_USE_TINYCRYPT', 'MCUBOOT_SWAP_USING_OFFSET', 'MCUBOOT_VALIDATE_PRIMARY_SLOT', f'MCUBOOT_MAX_IMG_SECTORS={part["slot1_partition"][1] // 2048}', 'MCUBOOT_IMAGE_NUMBER=1', 'MCUBOOT_BOOT_MAX_ALIGN=16', 'MBEDTLS_CONFIG_FILE=<config-asn1.h>', '__BOOTSIM__', 'REST=' + rest, 'TORN=' + torn]
    go('cc', '-std=gnu99', '-O2', '-w', '-DNDEBUG', *['-D' + x for x in d], *['-I' + str(x) for x in inc], H / 'test_boot.c', *src, '-o', t / 'boot')
    print(go(t / 'boot', t / 'old', t / 'new', t / 'bad', t / 'foreign', sys.argv[1] if len(sys.argv) > 1 else '1', timeout=900).strip())
