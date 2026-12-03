"""Prepare v09's isolated network-enabled PCSX2 profile using existing preview inputs."""
import os
from pathlib import Path
import shutil

build=Path(__file__).resolve().parents[3]/'build'
old=build/'netlink-native-v07/emulator'
new=build/'netlink-native-v09/emulator'
new.mkdir(exist_ok=True)
for path in old.iterdir():
    if path.suffix in ('.exe','.dll') and not (new/path.name).exists():
        os.link(path,new/path.name)
for name in ('resources','QtPlugins'):
    if not (new/name).exists():
        shutil.copytree(old/name,new/name,copy_function=os.link)
(new/'portable.ini').touch()
(new/'inis').mkdir(exist_ok=True)
config=new/'inis/PCSX2.ini'
if not config.exists():
    text=(old/'inis/PCSX2.ini').read_text(encoding='utf-8-sig')
    for key,old_value,value in [('EthEnable','false','true'),('EthApi','Unset','Sockets'),
                                 ('EthDevice','','Auto'),('Bios','bios',old/'bios'),
                                 ('MemoryCards','memcards',old/'memcards')]:
        line=f'{key} = {old_value}\n'
        assert text.count(line)==1,key
        text=text.replace(line,f'{key} = {value}\n')
    config.write_text(text,encoding='utf8')
