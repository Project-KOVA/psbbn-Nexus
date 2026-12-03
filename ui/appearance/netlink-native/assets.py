"""Bake the cached NetLink API into small, independently drawable GS surfaces."""
from collections import defaultdict
from catalog import browse_title, release, edition_order, best_report, report_time, age_minutes, SHARED_WITH
from fetch_art import blob_hash
from guides import Directory, instructions, source_links
import qrcode
from urllib.parse import urlsplit
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import zlib

import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps

here = Path(__file__).resolve().parent
root = here.parents[2]
out = Path(sys.argv[2]) if len(sys.argv) > 2 else root / 'build/netlink-native-v09'
art_dir = Path(sys.argv[3]) if len(sys.argv) > 3 else out/'art'
out.mkdir(exist_ok=True)
sys.path.insert(0, str(here.parent))
from netlink_pages import service_board

tm2 = (root/'build/netlink-preview-v10/assets/ring.tm2').read_bytes()
assert hashlib.sha256(tm2).hexdigest() == '8d21996b1acb7e5f8f3226333b0caf25451f5886b55446e596e7159dbf187be7'
indices = np.frombuffer(tm2, np.uint8, 256*256, 64)
slots = (indices & 231) | ((indices & 8) << 1) | ((indices & 16) >> 1)
palette = np.frombuffer(tm2, np.uint8, 1024, 64+256*256).reshape(256, 4)
(out/'ring.rgba').write_bytes(palette[slots].tobytes())

data = json.loads(subprocess.check_output(['node', here/'snapshot.mjs', sys.argv[1]]))
activity = {(r['disc_id'], r['provider']): r for r in data['servers']}
groups = defaultdict(list)
for g in data['games']:
    groups[browse_title(g)].append(g)
assert sum(map(len, groups.values())) == len(activity)
captures = json.loads((here/'artwork.json').read_text(encoding='utf8'))
if captures.keys() != groups.keys():
    raise ValueError("Review artwork for each catalog title")
directory = Directory(root/'build/netlink-coverage-v04/ps2online.csv')
navy, panel, ink, muted, aqua = '#101a32', '#1a2a45', '#f3f5f9', '#becde1', '#7ce6dc'
fonts = {s: ImageFont.load_default(size=s) for s in (14, 16, 18, 20, 24, 29, 32)}
bank = bytearray()
surfaces = []
def pack(im):
    a = np.array(im.convert('RGBA'), dtype=np.uint8)
    a[:,:,3] = (a[:,:,3].astype(np.uint16)+1)//2
    block = zlib.compress(a.tobytes(), 6)
    surfaces.append((len(bank), len(block), *im.size))
    bank.extend(block)
    return len(surfaces)-1

def surface(w=640, h=448, color=navy):
    im = Image.new('RGB', (w,h), color)
    return im, ImageDraw.Draw(im)

def line(d, x, y, text, size=18, color=ink, width=574):
    font = fonts[size]
    while len(text) and font.getlength(text) > width:
        text = text[:-4]+'...' if text.endswith('...') else text[:-1]+'...'
        if text == '...': break
    d.text((x,y), text, fill=color, font=font, anchor='lt')

def wrap(d, x, y, text, size, width, color=ink):
    words = text.split()
    current = ''
    for word in words:
        attempt = (current+' '+word).strip()
        if current and fonts[size].getlength(attempt) > width:
            line(d,x,y,current,size,color,width)
            y += size+4
            current = word
        else:
            current = attempt
    line(d,x,y,current,size,color,width)
    return y + size+4

def header(d, name):
    line(d,32,24,'PS2 NetLink',16,aqua)
    line(d,32,52,name,29)
    d.line((32,88,608,88),fill='#464f68')

def footer(d, text):
    d.line((32,393,608,393),fill='#464f68')
    line(d,32,406,text,16)

def stamp(a):
    date = a.get('fetched_at')
    return 'Saved '+date[:16].replace('T',' ')+' UTC' if date else 'No saved observation'

def population(a):
    n = a.get('players')
    if n is None: return 'Player count unavailable'
    return f"{n} {'player' if n == 1 else 'players'}"

def usage(g, a):
    if g.get('coverage') == 'catalog_only':
        return 'Catalog only' + ('  /  Partial support' if g.get('support') == 'partial' else '')
    scope = a.get('scope','')
    return {'community_title_estimate':'Community estimate', 'community_title':'Shared title activity',
            'area_servers':'Area occupants', 'reported_lobby_population':'Lobby population',
            'shared_world':'Shared world population', 'edition_reported_online':'Edition activity',
            'advertised_ps2_servers':'Advertised PS2 servers'}.get(scope,'Title activity')

def artwork(title):
    asset=captures[title]
    path=art_dir/(asset['blob']+'.png')
    if blob_hash(path.read_bytes()) != asset['blob']:
        raise ValueError(f'Artwork mismatch: {title}')
    with Image.open(path) as img:
        return img.convert('RGB')

def list_banner(title, editions, best, art):
    im,d=surface(576,42,panel)
    # Fade the photo under the lettering; leave the count on a solid field.
    strip=ImageOps.fit(art,(400,100),centering=(0.5,0.4))
    strip=strip.crop((0,29,400,71))
    mask=Image.new('L',strip.size)
    ramp=[int(min(88+0.45*x,230,230*(399-x)/30)) for x in range(400)]
    mask.putdata(ramp*42)
    photo=Image.composite(strip,Image.new('RGB',strip.size,panel),mask)
    im.paste(photo.quantize(colors=48).convert('RGB'),(0,0))
    game=editions[best[1] if best else 0]
    shared=SHARED_WITH.get(game['disc_id']) if best else None
    subtitle='Shared with '+shared if shared else game['provider']+'  /  '+game['region']
    if len(editions)>1 and not shared:
        subtitle+=f'  /  {len(editions)} editions'
    for y,value,size,color in [(3,title,18,ink),(24,subtitle,14,muted)]:
        if fonts[size].getlength(value)>384:
            size=16 if size==18 else 14
        d.text((12,y),value,font=fonts[size],anchor='lt',fill=color,stroke_width=1,stroke_fill=navy)
        if fonts[size].getlength(value)>384:
            raise ValueError(f'List text exceeds row: {value}')
    d.line((405,6,405,35),fill='#425773')
    if best:
        report=best[2]
        line(d,419,3,population(report),18,aqua if report['players'] else ink,151)
        when=report_time(report)
        line(d,419,24,when[5:10]+'  '+when[11:16]+' UTC',14,muted,151)
    else:
        line(d,419,13,'No player report',16,muted,151)
    return pack(im)

def banner(title, editions, best, art):
    im,d = surface(306,280,panel)
    if captures[title]['path'].startswith('Named_Boxarts/'):
        pic=ImageOps.contain(art,(306,136))
    else:
        pic=ImageOps.fit(art,(306,136))
    im.paste(pic.quantize(colors=96).convert('RGB'),((306-pic.width)//2,0))
    y=wrap(d,14,148,title,20,278)+6
    if editions[0]['disc_id']=='SLUS_207.44':
        ids['FRONTIERS_CARD_Y']=y
    if best:
        _,i,report=best
        g=editions[i]
        line(d,14,y,population(report),18,aqua,279)
        line(d,14,y+23,report_time(report)[:16].replace('T',' ')+' UTC',14,muted,279)
        shared=SHARED_WITH.get(g['disc_id'])
        if shared:
            line(d,14,y+42,'Shared with '+shared,14,muted,279)
        elif len(editions)>1:
            line(d,14,y+42,g['region']+' / '+g['provider'],14,muted,279)
    else:
        line(d,14,y,'Player count unavailable',16,muted,279)
    return pack(im)

def guide(game, method, server):
    setting, setup, join, source, available=method
    im,d=surface()
    line(d,32,24,'How to connect   /   '+game['region']+'   /   '+game['disc_id'],16,aqua)
    y=wrap(d,32,53,browse_title(game),24,576)+6
    line(d,32,y,setting,24,aqua)
    y=wrap(d,32,y+38,setup,18,572)+12
    y=wrap(d,32,y,join,18,572)+8
    if server:
        y=wrap(d,32,y,'Choose: '+server,18,572,aqua)
    if y>356:
        raise ValueError(f"Guide text overflows: {game['disc_id']}")
    line(d,32,367,source,16,muted)
    footer(d,('Start  Play disc     ' if available else '')+'Square  Setup links     Circle  Back')
    pack(im)

def source_screen(game, label, url, page, total):
    im,d=surface()
    header(d,'Setup links')
    qr=qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M,box_size=1,border=4)
    qr.add_data(url)
    qr.make(fit=True)
    code=qr.make_image().convert('RGB')
    side=code.width*(244//code.width)
    im.paste(code.resize((side,side),Image.Resampling.NEAREST),(32,108))
    y=wrap(d,296,112,browse_title(game),20,312)+8
    line(d,296,y,game['disc_id']+'   /   '+game['region'],16,muted,312)
    line(d,296,y+38,label,20,aqua)
    wrap(d,296,y+70,'Scan with your phone to open '+urlsplit(url).netloc+'.',18,306)
    line(d,32,367,f'Source {page} of {total}',16,muted)
    footer(d,('Left / Right  Source       ' if total>1 else '')+'Circle  Back to guide')
    pack(im)

for view in ('menu-games','menu-status'):
    pack(service_board([],view).resize((640,448),Image.Resampling.LANCZOS))
ids = {}
snapshot=max(r['fetched_at'] for r in data['sources'] if r.get('fetched_at'))
for mode,label in [('all','All Games'),('favorites','Favorites'),('activity','Last Reported Activity')]:
    im,d=surface()
    if mode=='all':
        line(d,32,22,label,29)
        line(d,178,31,f'{len(groups)} titles',16,muted)
        line(d,451,31,'Last reported players',16,aqua,171)
    else:
        header(d,label)
        caption='Your selected games' if mode=='favorites' else 'Snapshot '+snapshot[:16].replace('T',' ')+' UTC'
        line(d,32,94,caption,14,muted)
    line(d,32,375,'L1 / R1  Page' if mode=='activity' else 'Left / Right  A-Z     L1 / R1  Page',14,muted)
    line(d,320,375,'Square  '+('Return' if mode=='favorites' else 'Favorites')+
         '     Select  '+('Return' if mode=='activity' else 'Activity'),14,aqua)
    footer(d,'X  Game details       Triangle  Options       Circle  Back')
    ids['BROWSE_'+mode.upper()]=pack(im)

games, editions_data, ranking = [], [], []
favorite_keys=set()
for title in sorted(groups,key=str.casefold):
    editions=sorted(groups[title],key=edition_order)
    tile,d=surface(273,33,panel)
    line(d,12,8,title,16,ink,253)
    row=pack(tile)
    best=best_report(editions,activity,snapshot)
    if editions[0]['disc_id']=='SLUS_207.44':
        ids['FRONTIERS_GAME']=len(games)
        baseline=report_time(best[2]) if best else ''
        (out/'baseline.h').write_text(f'#define FRONTIERS_BASELINE "{baseline}"\n')
    activity_row=row
    preferred=0
    if best:
        key,preferred,report=best
        ranking.append((key[:-1],len(games)))
        age=age_minutes(report_time(report),snapshot)
        timing='at snapshot' if not age else f'{age} min before snapshot'
        tile,d=surface(273,33,panel)
        line(d,12,1,title,16,ink,253)
        line(d,12,18,population(report)+' / '+timing,14,aqua,253)
        activity_row=pack(tile)
    art=artwork(title)
    card=banner(title,editions,best,art)
    list_row=list_banner(title,editions,best,art)
    initial=title[0].upper()
    favorite_key=zlib.crc32(title.encode('utf8'))
    assert favorite_key not in favorite_keys
    favorite_keys.add(favorite_key)
    games.append((row,card,len(editions_data),len(editions),
                  ord(initial) if initial in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ' else ord('#'),
                  activity_row,preferred,list_row,str(favorite_key)+'u'))
    for g in editions:
        a=activity[g['disc_id'],g['provider']]
        obs=a.get('title_activity',a)
        servers=[s for s in data['instances'] if s['provider']==g['provider'] and g['disc_id'] in s['disc_ids']]
        method=instructions(directory,g)
        first=len(surfaces)
        for page in range(max(1,(len(servers)+4)//5)):
            im,d=surface()
            line(d,32,24,'Online Games   /   Game details',16,aqua)
            y=wrap(d,32,50,title,24,576)
            line(d,32,y+5,f"{release(g)}   /   {g['region']}   /   {g['disc_id']}   /   {g['provider']}",16,muted)
            shared=SHARED_WITH.get(g['disc_id'])
            scope='Shared with '+shared if shared else usage(g,obs)
            line(d,32,130,population(obs)+'   /   '+scope,18,ink)
            line(d,32,158,stamp(obs),16,muted)
            if servers:
                line(d,32,190,f'Servers   /   {len(servers)}',18,aqua)
                for i,s in enumerate(servers[page*5:page*5+5]):
                    yy=219+29*i
                    line(d,48,yy,s['name'],18,ink,420)
                    count=s['players']
                    label='Unknown' if count is None else str(count)
                    if 'capacity' in s: label+=f" / {s['capacity']}"
                    line(d,495,yy,label,18,muted,110)
            else:
                line(d,32,218,'Individual servers are not listed for this edition.',18,muted)
            hint=f'Edition {editions.index(g)+1} of {len(editions)}'
            if len(editions)>1: hint += '   L1 / R1 to change'
            line(d,32,367,hint,16,muted)
            footer(d,'X  Connection guide       '+('Up / Down  Server       ' if servers else '')+'Circle  Back')
            pack(im)
        guide_start=len(surfaces)
        for s in servers or [None]:
            guide(g,method,s['name'] if s else None)
        links=source_links(directory,g)
        source_start=len(surfaces)
        for page,(label,url) in enumerate(links,1):
            source_screen(g,label,url,page,len(links))
        editions_data.append((first,len(servers),guide_start,json.dumps(g['disc_id']),int(method[-1]),source_start,len(links)))

for key,headline,message in [
    ('DISC_PROMPT','Play inserted disc','Insert the selected PS2 edition or mount it in PCSX2. Continue once the drive is ready. Games requiring loader patches must be started with those patches active.'),
    ('DISC_MISSING','Disc unavailable','Insert or mount a readable PS2 game disc, let it spin up, then try again.'),
    ('DISC_MISMATCH','Different edition','The disc boot ID differs from the selected edition. Go back to choose its region, or change the disc.'),
    ('DISC_INVALID','Cannot start this disc','The drive could not verify this disc and its game executable. Check the disc or use its configured game loader.')]:
    im,d=surface()
    header(d,headline)
    wrap(d,32,134,message,20,560)
    footer(d,'X  Check disc and start       Circle  Back to guide')
    ids[key]=pack(im)

for fav in (False,True):
    im,d=surface()
    header(d,'Game options')
    line(d,48,154,'Remove from favorites' if fav else 'Add to favorites',24)
    line(d,48,219,'Favorites use the PS2 memory card in slot 1.',16,muted)
    line(d,48,252,'Without a writable card, changes last for this visit.',16,muted)
    footer(d,'X  Choose       Circle  Back')
    ids['OPTIONS_'+str(int(fav))]=pack(im)
for mode,label,msg in [('favorites','Favorites','Add a game with Triangle in All Games.'),
                       ('activity','Last Reported Activity','No player counts in this snapshot.')]:
    im,d=surface()
    header(d,label)
    line(d,32,170,msg,20)
    footer(d,'X  Return       Circle  Back')
    ids['EMPTY_'+mode.upper()]=pack(im)
im,d=surface(275,25,navy)
line(d,0,1,'Session only / card unavailable',16,aqua,270)
ids['SESSION_NOTICE']=pack(im)
ids['STATUS_START']=len(surfaces)
status_rows=[]
for s in data['instances']:
    label=population(s)
    if s.get('capacity') is not None: label+=f" / {s['capacity']} slots"
    status_rows.append((s['name'],s['title']+'   /   '+label,stamp(s)))
source_rows=[(s.get('title',s['source']),s['source'],stamp(s)) for s in data['sources']]
for section,rows in [('Named servers',status_rows),('Source observations',source_rows)]:
    for pos in range(0,len(rows),4):
        im,d=surface()
        header(d,section)
        for i,(name,sub,date) in enumerate(rows[pos:pos+4]):
            yy=100+69*i
            line(d,32,yy,name,20)
            line(d,32,yy+24,sub,16,muted)
            line(d,32,yy+43,date,14,muted)
        footer(d,'Up / Down  Page       Circle  Back')
        pack(im)

def array(name, rows):
    return 'static const '+name+'[] = {\n'+''.join('    {'+', '.join(map(str,r))+'},\n' for r in rows)+'};\n'

# Rasterize the same face as the baked rows for runtime numbers and dates.
glyphs=[]
for code in range(32,127):
    char=chr(code)
    tile=Image.new('1',(18,20))
    ImageDraw.Draw(tile).text((0,0),char,font=fonts[16],fill=1,anchor='la')
    glyphs.append([round(fonts[16].getlength(char))]+[
        sum(tile.getpixel((x,y))<<x for x in range(18)) for y in range(20)])
(out/'glyphs.h').write_text('static const unsigned glyphs[95][21]={\n'+
    ''.join('{'+','.join(map(str,g))+'},\n' for g in glyphs)+'};\n')
# Stable sort keeps alphabetic order for equal observations.
ranked=[i for _,i in sorted(ranking,key=lambda item:item[0],reverse=True)]
ids.update(GAME_COUNT=len(games),SURFACE_COUNT=len(surfaces),ACTIVITY_COUNT=len(ranked))
(out/'boards.h').write_text('enum { '+', '.join(f'{k}={v}' for k,v in ids.items())+' };\n'+
    array('Surface surfaces',surfaces)+array('Game games',games)+array('Edition editions',editions_data)+
    'static const int activity_order[] = {'+', '.join(map(str,ranked or [0]))+'};\n')
if len(bank)>21*1024*1024:
    raise ValueError('Embedded surfaces exceed the native memory budget')
(out/'boards.z').write_bytes(bank)
print(f'{len(games)} titles, {len(editions_data)} editions, {len(data["instances"])} servers, {len(ranked)} ranked titles, {len(captures)} banners, {len(bank):,} compressed bytes')
