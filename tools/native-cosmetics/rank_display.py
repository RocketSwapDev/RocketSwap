"""Chosen ranks and season rewards, changeable while the game is open.

The Play menu's playlist tile keeps its complete stock drawing code. One guarded
call is added at the end of it, which draws the chosen rank over the real one
and can put the real one back. The shared menu library's season reward level and
wins are still read from the game and then pass through one guarded call each.
Display only: nothing is sent to the game's servers.
"""
import hashlib
import json
import re
import struct
import zlib
from pathlib import Path

from avatar_movie import plain,tags,tag
from hook_probe_startup import pools
import abclib

PACKAGE='GFX_PlayMenuV4_SF.upk'
REWARD_PACKAGE='GFxShell_SF.upk'
GENERATOR=2
PLAYLISTS=(10,11,13,38,28,27,30,29)
TILE='PlaylistNodeView'
NAMESPACE='rocketswap.rank'


def wire(data_root):
    """The saved ranks as 'playlist:tier:rating,...'. Empty shows every real rank."""
    try:
        path=Path(data_root)/'RankSpoofing/Backups/rank_spoofs.json'
        if path.is_file():
            if path.stat().st_size>65536:return ''
            rows=[(r['playlistId'],r['rankTier'],r['mmr']) for r in json.loads(path.read_text('utf-8'))['playlists']]
        else:
            # Settings saved before the playlist list existed hold one playlist.
            fields=(Path(data_root)/'rank-spoof.tsv').read_text('utf-8').split()
            rows=[tuple(map(int,fields[1:4]))] if fields[0]=='1' else []
        found={}
        for row in rows:
            if len(row)!=3 or any(isinstance(v,bool) or not isinstance(v,int) for v in row):continue
            playlist,tier,rating=row
            if playlist in PLAYLISTS and 0<=tier<=22 and 0<=rating<=5000:found[playlist]='%d:%d:%d'%row
        return ','.join(found.values())
    except (OSError,ValueError,KeyError,TypeError,IndexError):
        return ''


def reward_wire(data_root):
    """The saved season reward as 'level:wins', -1 for the real one. Empty when both are real."""
    try:
        fields=(Path(data_root)/'rank-spoof.tsv').read_text('utf-8').split()
        level,wins=(int(fields[i]) if len(fields)>i else -1 for i in (4,5))
        if not -1<=level<=8:level=-1
        if not -1<=wins<=10:wins=-1
        return '' if (level,wins)==(-1,-1) else '%d:%d'%(level,wins)
    except (OSError,ValueError):
        return ''


def fields(data_root):
    """What the game's reply carries after Instant Suite's settings."""
    ranks,rewards=wire(data_root),reward_wire(data_root)
    return '|'+ranks+('|'+rewards if rewards else '') if ranks or rewards else ''


def private_row(data,p):
    """The tile's own playlist row is private, so it is read with the class's own reference."""
    reader=abclib.R(data);reader.i=p['mns'];rows=[]
    for i in range(1,p['mn_length']):
        kind=reader.u8()
        if kind in (7,13):
            ns,name=reader.u30(),reader.u30();nskind,nsname=p['namespaces'][ns]
            if p['strings'][name]=='m_playlistRow' and nskind==0x18 and p['strings'][nsname].split(':')[-1]==TILE:rows.append(i)
        elif kind in (9,14):reader.u30();reader.u30()
        elif kind in (15,16,27,28):reader.u30()
        elif kind==29:
            reader.u30()
            for _ in range(reader.u30()):reader.u30()
        elif kind not in (17,18):raise ValueError('Unsupported menu reference')
    if len(rows)!=1:raise ValueError('Unsupported playlist tile data')
    return rows[0]


def methods(info,group,cls,name,kind):
    return [m for c,traits in info[group] for n,k,m in traits if (c,n,k)==(cls,name,kind)]


def install(original,names,launch,targets):
    """Adds one guarded call to each target. Every other method stays exact.

    targets maps a method to a function of (references, launch string, stock body)
    that returns the code before the call's return and the code used if it fails."""
    info=abclib.locate(original,'','');p=pools(original);u=abclib.u30_bytes
    if NAMESPACE in info['strings']:raise ValueError('Already installed rank display')
    if not re.fullmatch(r'[0-9:,-]*',launch):raise ValueError('Invalid rank settings')
    extra=[NAMESPACE,'RankDisplay',*names,launch]
    ids=[len(p['strings'])+i for i in range(len(extra))]
    namespace=len(p['namespaces']);first=p['mn_length'];count=1+len(names)
    public=next(i for i,(kind,n) in enumerate(p['namespaces']) if kind==22 and p['strings'][n]=='')
    refs={name:first+1+i for i,name in enumerate(names)}|{'class':first}
    edits=[(p['mne'],p['mne'],b'\x07'+u(namespace)+u(ids[1])+b''.join(b'\x07'+u(public)+u(ids[2+i]) for i in range(len(names)))),
           (p['mnc'],p['mns'],u(first+count)),
           (p['nse'],p['nse'],b'\x16'+u(ids[0])),(p['nsc'],p['nsc']+len(u(namespace)),u(namespace+1)),
           (p['se'],p['se'],b''.join(u(len(s))+s.encode('ascii') for s in extra)),
           (p['sc'],p['sc']+len(u(len(p['strings']))),u(len(p['strings'])+len(extra)))]
    data=bytearray(original)
    for a,b,v in sorted(edits,reverse=True):data[a:b]=v
    mapped=abclib.locate(data,'','');changes=[];expected={}
    for target,make in targets.items():
        length_at,length,at=mapped['bodies'][target];old=bytes(data[at:at+length])
        call,fallback=make(refs,ids[-1],old)
        # Only the added call is caught, so a missing helper leaves the game's own result.
        new=old[:-1]+call+fallback;expected[target]=new
        reader=abclib.R(data);reader.i=at+length
        if reader.u30():raise ValueError('Unsupported menu method exceptions')
        entry=(length-1,length-1+len(call)-1,length-1+len(call),0,0)
        header=mapped['body_headers'][target];stack=abclib.R(data);stack.i=header;depth=stack.u30()
        changes+=[(length_at,reader.i,u(len(new))+new+u(1)+b''.join(u(v) for v in entry)),(header,stack.i,u(max(depth,5)))]
    for a,b,v in sorted(changes,reverse=True):data[a:b]=v
    checked=abclib.locate(data,'','')
    if checked['end']!=len(data):raise ValueError('Rank display structure failed verification')
    for m,(_,n,start) in info['bodies'].items():
        _,size,place=checked['bodies'][m]
        if bytes(data[place:place+size])!=expected.get(m,original[start:start+n]):
            raise ValueError('Unrelated menu method changed')
    return bytes(data)


def hook_ranks(original,launch):
    """Returns the tile library with the added call, or None for another library."""
    info=abclib.locate(original,'','');targets=methods(info,'instances',TILE,'updatePlaylistInfo',1)
    if not targets:return None
    if len(targets)!=1:raise ValueError('Ambiguous playlist tiles')
    u=abclib.u30_bytes;row=private_row(original,pools(original))
    def attach(refs,text,old):
        if not old.endswith(b'\x47'):raise ValueError('Unsupported playlist tile return')
        # RankDisplay.attach(this, this.m_playlistRow, ranks)
        return b'\x60'+u(refs['class'])+b'\xd0\xd0\x66'+u(row)+b'\x2c'+u(text)+b'\x4f'+u(refs['attach'])+b'\x03\x47',b'\x29\x47'
    return install(original,['attach'],launch,{targets[0]:attach})


def hook_rewards(original,launch):
    """Returns the shared library with chosen season rewards, or None for another library."""
    info=abclib.locate(original,'','')
    getters=[methods(info,'classes','SeasonReward',name,2) for name in ('Level','Wins')]
    draws=methods(info,'instances','SeasonRewardLevelView','onSeasonRewardLevelChanged',1)
    if not any(getters) and not draws:return None
    if [len(g) for g in getters]!=[1,1] or len(draws)!=1:raise ValueError('Unsupported season reward display')
    public={n for c,t in info['instances'] if c=='SeasonRewardLevelView' for n,k,_ in t if k==1}
    if not {'setRewardLevel','setWinProgress'}<=public:raise ValueError('Unsupported season reward badge')
    u=abclib.u30_bytes;names=info['multinames']
    def value(which):
        def make(refs,text,old):
            # init(); return DataAPI.getValue(...), without any jump
            reader=abclib.R(old)
            if old[:3]!=b'\xd0\x30\x5d' or old[-1]!=0x48:raise ValueError('Unsupported season reward value')
            reader.i=3;method=reader.u30()
            if names[method]!='init' or reader.u8()!=0x4f or reader.u30()!=method or reader.u30()!=0:raise ValueError('Unsupported season reward value')
            read=old[reader.i:]
            if read[:1]!=b'\x60':raise ValueError('Unsupported season reward value')
            # return RankDisplay.reward(real, which, rewards)
            return (b'\x60'+u(refs['class'])+b'\x2b\x24'+bytes([which])+b'\x2c'+u(text)+b'\x46'+u(refs['reward'])+b'\x03\x48',b'\x29'+read)
        return make
    def badge(refs,text,old):
        if not old.endswith(b'\x47'):raise ValueError('Unsupported season reward badge')
        return b'\x60'+u(refs['class'])+b'\xd0\x4f'+u(refs['badge'])+b'\x01\x47',b'\x29\x47'
    return install(original,['reward','badge'],launch,{getters[0][0]:value(0),getters[1][0]:value(1),draws[0]:badge})


def patch_movie(original,module,launch,hook=hook_ranks):
    movie=plain(original);changes=[]
    for kind,start,a,b in tags(movie):
        if kind!=82:continue
        at=movie.index(0,a+4,b)+1;changed=hook(movie[at:b],launch)
        if changed is not None:changes.append((start,b,tag(82,movie[a:at]+changed)))
    if not changes:return None
    if len(changes)!=1:raise ValueError('Ambiguous rank display')
    if abclib.locate(module,'','')['end']!=len(module):raise ValueError('Invalid rank display module')
    first=next(start for kind,start,_,_ in tags(movie) if kind==82)
    changes.append((first,first,tag(82,struct.pack('<I',1)+b'RocketSwap_RankDisplay\0'+module)))
    result=bytearray(movie)
    for a,b,v in sorted(changes,key=lambda x:(x[0],x[1]),reverse=True):result[a:b]=v
    struct.pack_into('<I',result,4,len(result))
    packed=min((zlib.compress(result[8:],level) for level in (6,9)),key=len)
    if len(packed)+8>len(original):raise ValueError('Rank display exceeds the menu allocation')
    output=b'CFX'+result[3:8]+packed+bytes(len(original)-len(packed)-8)
    if plain(output)!=bytes(result):raise ValueError('Rank display roundtrip failed')
    return output


def module():
    return Path(__file__).with_name('RankDisplay.abc').read_bytes()


def module_hash():
    return hashlib.sha256(module()).hexdigest()
