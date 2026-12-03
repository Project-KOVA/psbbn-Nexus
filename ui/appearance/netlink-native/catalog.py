"""Presentation identities and rankings for the saved NetLink catalog."""
from datetime import datetime

TITLE_BY_SERIAL = {
    'SCUS_974.74': 'SOCOM 3: U.S. Navy SEALs',
    'SCUS_975.45': 'SOCOM: U.S. Navy SEALs Combined Assault',
    'SLPM_654.28': 'Resident Evil Outbreak',
    'SLPM_656.92': 'Resident Evil Outbreak: File 2',
}
SHARED_WITH = {
    'SCUS_974.74':'Combined Assault', 'SCUS_975.45':'SOCOM 3',
    'SLPM_654.28':'Outbreak: File 2', 'SLPM_656.92':'Outbreak',
}
# Keep the original API rows for disc-specific guides, provider and join actions.
GROUP_NAMES = {
    'Trivial Pursuit: Unhinged [NTSC]':'Trivial Pursuit: Unhinged',
    'Trivial Pursuit: Unhinged [PAL]':'Trivial Pursuit: Unhinged',
    "Crash 'N' Burn (Online Public Beta)":"Crash 'N' Burn",
    'Killzone (PAL beta)':'Killzone',
    'WWE SmackDown! vs. RAW (Online Public Beta)':'WWE SmackDown! vs. Raw',
    'Metal Gear Online Demo':'Metal Gear Online',
    'Metal Gear Solid 3: Subsistence Online Beta':'Metal Gear Online',
    'Metal Gear Online (Subsistence Disc 2)':'Metal Gear Online',
}

def browse_title(game):
    return TITLE_BY_SERIAL.get(game['disc_id'], GROUP_NAMES.get(game['title'],game['title']))

def release(game):
    title=game['title'].lower()
    if 'beta' in title:
        return 'Online beta'
    if 'demo' in title or 'network adaptor start-up' in title:
        return 'Demo'
    if 'subsistence disc 2' in title:
        return 'Subsistence disc 2'
    return 'Retail'

def edition_order(game):
    return (release(game) in ('Demo','Online beta'), game['region']!='NTSC-U',
            game['region'], game['disc_id'], game['provider'])

def report_time(report):
    return report.get('observed_at') or report.get('fetched_at')

def age_minutes(timestamp, snapshot):
    return max(0,int((datetime.fromisoformat(snapshot.replace('Z','+00:00')) -
                      datetime.fromisoformat(timestamp.replace('Z','+00:00'))).total_seconds()//60))

def best_report(editions,activity,snapshot):
    # Rank a single actual observation. Repeated discs/pools never multiply it.
    choices=[]
    for i,g in enumerate(editions):
        a=activity[g['disc_id'],g['provider']]
        report=a.get('title_activity',a)
        players=report.get('players')
        ts=report_time(report)
        if players is None or not ts:
            continue
        age=age_minutes(ts,snapshot)
        choices.append(((players>0,age<15,players,ts,-i),i,report))
    return max(choices,key=lambda item:item[0]) if choices else None
