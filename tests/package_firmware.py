"""Package the local ESP-IDF build, validate addresses, sizes and version."""
from pathlib import Path
import hashlib, json, re, shutil, tempfile
root = Path(__file__).resolve().parents[1]
build = root / 'source/build'
version = re.search(r'set\(PROJECT_VER "([^"]+)"\)', (root/'source/CMakeLists.txt').read_text()).group(1)
project = re.search(r'project\(([^)]+)\)', (root/'source/CMakeLists.txt').read_text()).group(1)
# The actual project is 3.7einkDvb, not hueleaf.
layout = dict(chip='esp32c5',flash_size='4MB',flash_mode='dio',flash_freq='80m',esp_idf='v5.5.4',source_base='v2026.12.02.2')
expected = {0x2000: ('bootloader/bootloader.bin', 'bootloader-0x2000.bin', 0x6000),
            0x8000: ('partition_table/partition-table.bin', 'partition-table-0x8000.bin', 0x1000),
            0x10000: (project+'.bin', 'hueleaf-app-0x10000.bin', 0x2f0000)}
args = json.loads((build/'flasher_args.json').read_text())
actual = {int(k, 0): v.replace('\\','/') for k,v in args['flash_files'].items()}
assert actual == {k:v[0] for k,v in expected.items()}, actual
# ESP-IDF app descriptor: magic at 32, project version at 48 (32 bytes).
app = (build/(project+'.bin')).read_bytes()
assert app[32:36] == bytes.fromhex('3254cdab'), 'Invalid app descriptor'
assert app[48:80].split(b'\0',1)[0].decode() == version, 'Wrong built version'
with tempfile.TemporaryDirectory(dir=root) as td:
    stage = Path(td)
    images=[]
    for addr,(src,dst,limit) in expected.items():
        data=(build/src).read_bytes()
        assert 0 < len(data) <= limit, (src,len(data),limit)
        (stage/dst).write_bytes(data)
        images.append(dict(address=hex(addr),file=dst,size=len(data),sha256=hashlib.sha256(data).hexdigest()))
    layout.update(version=version,images=images)
    (stage/'flash-layout.json').write_text(json.dumps(layout,indent=2)+'\n')
    (stage/'SHA256SUMS.txt').write_text(''.join(f'{i["sha256"]}  {i["file"]}\n' for i in sorted(images,key=lambda i:i['file'])))
    fw=root/'firmware'; fw.mkdir(exist_ok=True)
    for p in stage.iterdir(): shutil.copy2(p,fw/p.name)
    (fw/'BUILD_REQUIRED.txt').unlink(missing_ok=True)
print(f'{version}: images and SHA256 manifest generated.')
