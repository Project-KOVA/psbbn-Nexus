"""Build edition-specific console instructions from the reviewed PS2Online directory."""
import csv
import hashlib
from ipaddress import IPv4Address
from pathlib import Path

DIRECTORY_SHA256 = 'fe52b4f04a75250cc328f547aa45c5c369165295ea022b71d38a793ec5aac124'
# The sheet repeats some serials across unrelated/regional rows. Its two PAL
# Battlefield revisions share setup requirements and the same boot serial.
EXACT_ROWS = {
    'SCUS_974.02':'Killzone [NTSC]',
    'SLES_542.03':'Pro Evolution Soccer 6 [PAL]',
    'SLES_537.29':'Battlefield 2: Modern Combat (v1.00) [PAL]',
    'SLPM_654.95':'Monster Hunter [NTSC-JP]',
    'SLPM_662.80':'Monster Hunter 2 [NTSC-JP]',
}
COMMUNITY_DNS = '45.7.228.197'
REWIRED_DNS = '67.222.156.250'

class Directory:
    def __init__(self, path: Path):
        if hashlib.sha256(path.read_bytes()).hexdigest() != DIRECTORY_SHA256:
            raise ValueError('Review connection rows before updating the source snapshot')
        with path.open(encoding='utf-8-sig', newline='') as f:
            self.rows = [(i,r) for i,r in enumerate(csv.reader(f),1) if len(r)>17 and r[1]=='YES']

    def edition(self, game):
        serial = game['disc_id']
        if serial in EXACT_ROWS:
            matches = [(i,r) for i,r in self.rows if r[0]==EXACT_ROWS[serial]]
        else:
            matches = [(i,r) for i,r in self.rows if r[7].strip().replace(',','.')==serial]
            if not matches and game['region']=='NTSC-U':
                matches = [(i,r) for i,r in self.rows if not r[7].strip()
                           and r[0].casefold()==(game['title']+' [NTSC]').casefold()]
        if len(matches)!=1:
            raise ValueError(f'Check directory match for {serial}: {len(matches)}')
        return matches[0]

def instructions(directory, game):
    number,r = directory.edition(game)
    serial,provider = game['disc_id'],game['provider']
    hint,notes=r[3],r[17].lower()
    source=f'PS2Online.com  /  Game list, row {number}'
    setup='In network setup, use Ethernet and automatic IP. Set DNS to Manual, enter the primary address above and save the profile.'
    join='Start the online mode, select the saved network profile and enter the lobby.'
    if 'requires an edited' in notes or 'custom cht' in notes or 'dnas bypass' in notes:
        setup='Prepare the patch for this exact disc listed in the game directory. In PS2 network setup, save the primary DNS above.'
        if 'custom cht' in notes:
            setup='Use the console patch for this exact disc from the game list. Save the primary DNS in the PS2 network profile.'
    if 'cristian' in hint.lower():
        dns=COMMUNITY_DNS
    else:
        dns=str(IPv4Address(hint))

    if provider=='psrewired':
        dns=REWIRED_DNS
        source=f'psrewired.com/guides/pcsx2  /  PS2Online row {number}'
    if provider=='horizon' and 'Ratchet' in game['title']:
        if game['region']=='NTSC-K':
            return ('Edition unconfirmed','The directory lists the Korean disc. Horizon documents US and PAL editions for its main lobby.',
                    'Use a supported US or PAL edition for the documented connection method.','Horizon getting-online wiki  /  PS2Online row '+str(number),False)
        dns='54.184.25.42'
        join='Select the saved connection in online play and enter the Horizon lobby.'
        source='Horizon getting-online wiki  /  PS2Online row '+str(number)
    if provider=='netslum':
        return ('NetSlum server patch','Prepare the Japanese game with the NetSlum server patch or Tellipatch from the downloads guide. Connect by Ethernet.',
                'Start the prepared game, enter Online mode and select the desired area server.','fragment.dothackers.org/downloads',True)
    if provider=='sandstorm':
        source='eqoa.live/install.html'
        if serial=='SLUS_204.70':
            return ('Unsupported US disc','Sandstorm lists the original US release as unsupported. Use the US Frontiers disc or its supported PAL method.',
                    'Select the matching edition in NetLink for the connection instructions.',source,False)
        prep=('Use the PAL method in the Sandstorm install guide with a compatible console loader.'
              if game['region']=='PAL' else 'Prepare your US Frontiers copy using the Sandstorm console patch in the install guide.')
        return ('Automatic DNS',prep+' Save a network profile using automatic DNS.',
                'Start the prepared game, create or sign in to your in-game account and select a character.',source,True)
    if provider=='bf2mc':
        dns='128.140.0.23'
        join='Start Multiplayer, sign in or create an account, then open Find Game.'
        source=f'bf2mc.com/guides  /  PS2Online row {number}'
    if provider=='pes6es':
        return ('PES6.es account','Register at pes6.es/signup with the serial displayed in the game. Activate the account by email and use the operator PS2 edition setup.',
                'Enter Network mode. In the password field enter username-password, then pick the lobby for your game version.','pes6.es/foro  /  How to play PES 6 (PC and PS2)',True)
    if provider=='obsrv':
        join='Use the Japanese disc and an Obsrv forum account. Open Network Play and sign in to choose a room.'
        source=f'obsrv.org/wiki  /  PS2Online row {number}'
    if provider=='swbfspy':
        join='Open Multiplayer, choose Internet and use the saved connection to select a server.'
    if provider=='mholdschool' and game['title'].startswith('Monster Hunter'):
        join='With the Japanese release, select the network mode and enter the online town.'
    if provider=='eanation':
        join='Enter the online mode using the saved profile. EA Nation lists partial support for this release.'
    if provider=='savemgo':
        join='Start Subsistence Disc 2 (Persistence), open Metal Gear Online, and use the saved connection.'
    return ('Primary DNS  '+dns,setup,join,source,True)

DIRECTORY_URL = 'https://docs.google.com/spreadsheets/d/15pfhL36qmC-iKr8MNjNXNLwgacG4VOmkfvwVxV5vGzo/edit'
OPERATOR_GUIDES = {
    'bf2mc': 'https://bf2mc.com/guides',
    'psrewired': 'https://psrewired.com/guides/pcsx2',
    'netslum': 'https://fragment.dothackers.org/downloads',
    'obsrv': 'https://obsrv.org/wiki/',
    'sandstorm': 'https://eqoa.live/install.html',
    'eanation': 'https://github.com/a-blondel/ea-nation-server#supported-games',
    'pes6es': 'https://www.pes6.es/foro/Thread-C%C3%B3mo-jugar-a-PES-6-online-gratis-en-2026-PC-y-PS2-%E2%80%94-Gu%C3%ADa-paso-a-paso',
}

def source_links(directory,game):
    row,_ = directory.edition(game)
    operator=OPERATOR_GUIDES.get(game['provider'])
    if game['provider']=='horizon' and 'Ratchet' in game['title']:
        operator='https://github.com/Horizon-Private-Server/horizon-wiki/blob/main/getting-online/README.md'
    links = [('Game directory',f'{DIRECTORY_URL}#gid=0&range=A{row}:R{row}')]
    if operator:
        links.insert(0,('Operator guide',operator))
    return links
