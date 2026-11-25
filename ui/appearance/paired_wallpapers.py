# psbbn-Nexus
# Copyright (C) 2026 Danny Nunez (dnunezx)
"""Exact stock texture packing and bounded paired-wallpaper menu changes."""
import hashlib
import struct
from PIL import Image

TOP_SHA = '1d557f6094878d8c16a636abd1535cc6f2a11fe773711f755021e3be178ee093'
from xml.etree import ElementTree as ET

THEMES={'original':'Original','nebula':'Crystal Nebula','eclipse':'Nexus Eclipse'}
TEXTURES=('space_layer1.tm2','space_layer3.tm2')
STOCK_HASHES=('3c012f8311c657ca112f97321d4e29264dc8f3affa7a879d3975b5a0efc29873',
              'bcd811357b345ce897bc6af9ca65b3c09459c4536d85e44d668f033826690e34')


def pack(original,source):
    assert hashlib.sha256(original).hexdigest() in STOCK_HASHES
    total,clut,size,header,colors,_,mips,ctype,pixel,w,h=struct.unpack_from('<IIIHHBBBBHH',original,16)
    assert (total,clut,size,header,colors,mips,ctype,pixel,w,h)==(262256,64,262144,48,16,1,3,4,1024,512)
    im=Image.open(source).convert('RGB').resize((w,h),Image.Resampling.LANCZOS)
    quant=im.quantize(colors=16,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.FLOYDSTEINBERG)
    indices=quant.tobytes(); pixels=bytes(indices[i]|(indices[i+1]<<4) for i in range(0,len(indices),2))
    palette=quant.getpalette(); rgba=b''.join(bytes(palette[i:i+3])+b'\x80' for i in range(0,48,3))
    result=original[:16+header]+pixels+rgba
    assert len(result)==len(original) and result[:64]==original[:64]
    # Decode packed indices for exact roundtrip verification, not appearance editing.
    decoded=bytes(v for byte in result[64:64+size] for v in (byte&15,byte>>4))
    assert decoded==indices and result[-61::4]==bytes([128])*16
    return result


def pack_v2(original,source):
    """Higher-color stock-supported TIM2, half the original pixel allocation."""
    assert hashlib.sha256(original).hexdigest() in STOCK_HASHES
    image=Image.open(source).convert('RGB').resize((512,256),Image.Resampling.LANCZOS)
    quant=image.quantize(colors=256,method=Image.Quantize.MEDIANCUT)
    quant=image.quantize(palette=quant,dither=Image.Dither.FLOYDSTEINBERG)
    palette=quant.getpalette();clut=bytearray(1024)
    for i in range(256):
        slot=(i&~24)|((i&8)<<1)|((i&16)>>1)
        clut[slot*4:slot*4+4]=bytes(palette[i*3:i*3+3])+b'\x80'
    header=bytearray(original[:64])
    struct.pack_into('<IIIHHBBBBHH',header,16,132144,1024,131072,48,256,0,1,3,5,512,256)
    tex0=struct.unpack_from('<Q',header,40)[0]
    tex0=(tex0&~((63<<14)|(63<<20)|(15<<26)|(15<<30)))|(8<<14)|(19<<20)|(9<<26)|(8<<30)
    struct.pack_into('<Q',header,40,tex0)
    result=bytes(header)+quant.tobytes()+bytes(clut)
    assert len(result)==132160
    decoded=bytes(channel for index in result[64:64+131072]
        for channel in clut[((index&~24)|((index&8)<<1)|((index&16)>>1))*4:][:3])
    assert decoded==quant.convert('RGB').tobytes()
    return result


def make_top(original):
    assert hashlib.sha256(original).hexdigest()==TOP_SHA
    entry=b'    <ITEM id="NEXUS-PAIRED" label="Wallpaper" link="subgroup" subgroup="NEXUS-PAIRED-PICKER" />\n'
    anchor=b'    <ITEM id="NEXUS-CRYSTALS"'
    assert original.count(anchor)==1 and original.count(b'</RESOURCE>')==1
    group='''  <MENUGROUP id="NEXUS-PAIRED-PICKER" menutype="label" order="left" bgm="continue" retgroup="NEXUS-CUSTOMIZE" retitem="NEXUS-PAIRED">
    <TITLE id="TITLE-NEXUS-PAIRED" label="Wallpaper" />
'''
    for key,label in THEMES.items():
        group+=f'    <ITEM id="NEXUS-PAIRED-{key.upper()}" label="{label}" link="href" href="file:/opt0/bn/script/nexus-paired-{key}.xml" />\n'
    group+='  </MENUGROUP>\n'
    group=group.encode()
    result=original.replace(anchor,entry+anchor).replace(b'</RESOURCE>',group+b'</RESOURCE>')
    assert result.replace(entry,b'').replace(group,b'')==original
    ET.fromstring(result)
    return result


def make_background(original):
    assert hashlib.sha256(original).hexdigest()=='09348cd5033b73045679daae8a39789f86a4a9bc33158d3a6fe920de3d6f4376'
    result=original
    for name in TEXTURES:
        old=('texture/'+name).encode(); new=('file:/opt0/bn/nexus/appearance/state/wallpaper-layers/'+name).encode()
        assert result.count(old)==1
        result=result.replace(old,new)
    ET.fromstring(result)
    return result
