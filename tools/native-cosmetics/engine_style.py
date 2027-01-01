"""UE6 Style: taller arena grass and film colors inside the stock UE3 game files.

Every edit keeps the package's size and layout. Only the compressed 128 KB blocks
that hold an edited value are rewritten, each to exactly its original length, so a
launch touches a few megabytes instead of two gigabytes of arenas and a restore
writes the same small ranges back.
"""
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
import bisect,hashlib,json,math,os,re,struct,subprocess,sys,time,uuid,zlib
import rl_upk_editor as editor
import native_avatar as avatar

KIND='engineStyle'
VERSION=1
BLOCK_HEADER=16
STOCK_HEIGHT=8.0            # every stock grass strip runs from 0 to 8 units
MAX_HEIGHT=40.0
FILTER='PostProcess.Standard_PP.'
# Some arenas keep the pitch in a separate level, for example CS_P and CS_Field.
ARENA=re.compile(r'_(p|field|grounds|grass)$',re.I)
NAME=re.compile(r'[A-Za-z0-9_]+\.upk')
# What reading an unsupported or damaged package raises; that file is left alone.
UNREADABLE=(ValueError,LookupError,EOFError,OverflowError,struct.error,zlib.error,StopIteration)

def sha(data):return hashlib.sha256(data).hexdigest()

def config(raw):
    result=dict(enabled=raw.get('enabled',False),grass=raw.get('grass',True),colors=raw.get('colors',True))
    if any(type(value) is not bool for value in result.values()):raise ValueError('Invalid UE6 Style settings.')
    for key,default,low,high in (('height',20,STOCK_HEIGHT,MAX_HEIGHT),('distance',6000,512,20000)):
        value=raw.get(key,default)
        if type(value) not in (int,float) or not math.isfinite(value) or not low<=value<=high:
            raise ValueError('Invalid UE6 Style grass setting.')
        result[key]=float(value)
    return result

# ---- compressed blocks -------------------------------------------------------

def padding(count):
    """Empty deflate blocks that take exactly count bytes, or None."""
    for sevens in range(4):
        for sixes in range(5):
            rest=count-7*sevens-6*sixes
            if rest>=0 and rest%5==0:
                return (b'\x02\x08\x00\x00\x00\xff\xff'*sevens+b'\x02\x00\x00\x00\xff\xff'*sixes+
                        b'\x00\x00\x00\xff\xff'*(rest//5))
    return None

def variants(data):
    for memory in (9,8):
        for strategy in (zlib.Z_DEFAULT_STRATEGY,zlib.Z_FILTERED):
            packer=zlib.compressobj(9,zlib.DEFLATED,-15,memory,strategy)
            yield packer.compress(data)+packer.flush()

def pack(data,size=None):
    """A zlib stream of exactly size bytes (the smallest one without a size), or None."""
    tail=struct.pack('>I',zlib.adler32(data));best=None
    for body in variants(data):
        if size is None:
            if best is None or len(body)<len(best):best=body
            continue
        gap=size-len(body)-6
        fill=padding(gap) if gap>=0 else None
        if fill is not None:
            result=b'\x78\x9c'+fill+body+tail
            if len(result)!=size or zlib.decompress(result)!=data:raise ValueError('A game file block failed verification.')
            return result
    return b'\x78\x9c'+best+tail if size is None else None

class Package:
    """One encrypted package: its tables, and the chunks that were asked for."""
    def __init__(self,path,provider):
        self.path=Path(path);self.size=self.path.stat().st_size
        summary,meta,encrypted,key=editor.find_valid_key(self.path,provider)
        plain=editor.DecryptionProvider.decrypt_ecb(key,encrypted)
        self.chunks=editor.parse_rl_compressed_chunks(bytes(plain),meta.compressed_chunks_offset,
            package_size=self.size,expected_uncompressed_offset=summary.depends_offset)
        if not self.chunks:raise ValueError('The package has no compressed data.')
        self.stream=self.path.open('rb')
        try:
            prefix=bytearray(self.stream.read(summary.name_offset))
            struct.pack_into('<I',prefix,summary.compression_flags_offset,0)
            self.tables=editor.parse_decrypted_package_bytes(str(self.path),
                bytes(prefix)+plain[:summary.depends_offset-summary.name_offset])
        except BaseException:self.stream.close();raise
        self.names={};self.loaded={};self.edits={}
        for index,entry in enumerate(self.tables.names):self.names.setdefault(entry.name,index)
    def close(self):self.stream.close()
    def name(self,text):return struct.pack('<ii',self.names[text],0)
    def path_of(self,export):return self.tables.resolve_object_path(export.table_index+1)
    def chunk(self,index):
        """[block size, [[compressed size, uncompressed size, file offset, bytes]], plain bytes]"""
        if index not in self.loaded:
            chunk=self.chunks[index];self.stream.seek(chunk.compressed_offset)
            raw=self.stream.read(chunk.compressed_size)
            tag,block,_,total=struct.unpack_from('<Iiii',raw)
            if tag!=editor.PACKAGE_FILE_TAG or block<=0 or total!=chunk.uncompressed_size:
                raise ValueError('The package has an unsupported compressed block.')
            count=(total+block-1)//block;at=BLOCK_HEADER+8*count;blocks=[];plain=bytearray()
            for number in range(count):
                packed,size=struct.unpack_from('<ii',raw,BLOCK_HEADER+8*number)
                data=raw[at:at+packed];piece=zlib.decompress(data)
                if len(data)!=packed or len(piece)!=size:raise ValueError('The package has a damaged compressed block.')
                blocks.append([packed,size,chunk.compressed_offset+at,data]);plain+=piece;at+=packed
            self.loaded[index]=(block,blocks,plain)
        return self.loaded[index]
    def spans(self,offset,size):
        """Yield (chunk index, offset in chunk, offset in the request, length)."""
        done=0
        while done<size:
            index=next(i for i,c in enumerate(self.chunks)
                       if c.uncompressed_offset<=offset+done<c.uncompressed_offset+c.uncompressed_size)
            start=offset+done-self.chunks[index].uncompressed_offset
            length=min(size-done,self.chunks[index].uncompressed_size-start)
            yield index,start,done,length;done+=length
    def read(self,offset,size):
        return b''.join(bytes(self.chunk(i)[2][a:a+n]) for i,a,_,n in self.spans(offset,size))
    def data(self,export):return self.read(export.serial_offset,export.serial_size)

    def changes(self,edits):
        """File ranges for the (offset, bytes) edits, or None when they don't all fit."""
        touched={}
        for offset,data in edits:
            for index,start,at,length in self.spans(offset,len(data)):
                block,_,plain=self.chunk(index);plain[start:start+length]=data[at:at+length]
                touched.setdefault(index,set()).update(range(start//block,(start+length-1)//block+1))
        found=[]
        for index in sorted(touched):
            made=self._blocks(index,touched[index]) or self._whole(index,touched[index])
            if made is None:return None
            for offset,after in sorted(made.items()):
                self.stream.seek(offset);original=self.stream.read(len(after))
                if len(original)!=len(after):raise ValueError('The package ended early.')
                if original!=after:found.append((offset,original,after))
        return found
    def _blocks(self,index,numbers):
        """Give every edited block exactly its old length."""
        block,blocks,plain=self.chunk(index);made={}
        for number in sorted(numbers):
            packed,size,offset,_=blocks[number]
            data=pack(bytes(plain[number*block:number*block+size]),packed)
            if data is None:return None
            made[offset]=data
        return made
    def _whole(self,index,numbers):
        """Rebuild the chunk so savings in one edited block pay for another."""
        block,blocks,plain=self.chunk(index);chunk=self.chunks[index]
        pieces=[bytes(plain[n*block:n*block+row[1]]) for n,row in enumerate(blocks)]
        packed=[pack(piece) if n in numbers else blocks[n][3] for n,piece in enumerate(pieces)]
        room=chunk.compressed_size-BLOCK_HEADER-8*len(pieces)-sum(map(len,packed))
        if room<0:return None
        if room:
            for number in sorted(numbers):
                padded=pack(pieces[number],len(packed[number])+room)
                if padded is not None:packed[number]=padded;break
            else:return None
        body=b''.join(packed)
        raw=(struct.pack('<Iiii',editor.PACKAGE_FILE_TAG,block,len(body),len(plain))+
             b''.join(struct.pack('<ii',len(data),len(piece)) for data,piece in zip(packed,pieces))+body)
        if len(raw)!=chunk.compressed_size or editor.decompress_chunk_payload(raw,len(plain))!=bytes(plain):
            raise ValueError('A game file block failed verification.')
        return {chunk.compressed_offset:raw}

# ---- what changes ------------------------------------------------------------

def positions(data):
    """(offset, count) of a static mesh's position buffer, or None."""
    # Stored as: stride, count, element size, count, then count x three floats.
    # Meshes with collision keep that data first, so search the whole object.
    at=data.find(b'\x0c\0\0\0',24)
    while 0<=at<=len(data)-16:
        _,count,element,again=struct.unpack_from('<4i',data,at)
        if element==12 and count==again and 8<count<200000 and at+16+12*count<=len(data):return at+16,count
        at=data.find(b'\x0c\0\0\0',at+1)
    return None

def grass_mesh(data,height):
    """Edits for one grass mesh, as (offset in object, bytes), or None if it isn't one."""
    found=positions(data)
    if not found:return None
    start,count=found;values=list(struct.unpack_from('<%df'%(3*count),data,start))
    # Strips stand on one ground height, or on a few where the pitch has steps.
    # Every vertex must be the foot or the tip of one.
    levels=[]
    for z in sorted(values[2::3]):
        if not levels or z-levels[-1]>.1:levels.append(z)
        if len(levels)>12:return None
    low,high=levels[0],levels[-1];moved={}
    for z in levels:
        foot=any(abs(z+STOCK_HEIGHT-other)<.1 for other in levels)
        tip=any(abs(z-STOCK_HEIGHT-other)<.1 for other in levels)
        if foot==tip:return None
        moved[z]=(0. if abs(z)<.1 else z) if foot else z-STOCK_HEIGHT+height
    # One exact value per level also removes rounding noise, which makes room for the edit.
    values[2::3]=[moved[levels[bisect.bisect_right(levels,z)-1]] for z in values[2::3]]
    edits=[(start,struct.pack('<%df'%(3*count),*values))]
    top=high-STOCK_HEIGHT+height
    # The bounds (origin, extent, radius) come right after the properties. Without
    # them the taller grass would vanish at the edge of the screen.
    for at in range(24,min(start,4000)-28):
        box=struct.unpack_from('<7f',data,at)
        if abs(box[2]-(low+high)/2)<.1 and abs(box[5]-(high-low)/2)<.1:
            corner=math.sqrt(sum(v*v for v in box[3:6]))
            if corner>32 and .5*corner<box[6]<1.1*corner:
                return edits+[(at+8,struct.pack('<f',(low+top)/2)),
                              (at+20,struct.pack('<2f',(top-low)/2,box[6]+height-STOCK_HEIGHT))]
    return None

def grass_edits(package,settings):
    """Edits for every grass mesh and every place that draws one."""
    tables=package.tables;edits=[];meshes=[]
    for export in tables.exports:
        if tables.export_class_name(export)!='StaticMesh':continue
        if 'grass' not in tables.resolve_name(export.object_name).lower():continue
        found=grass_mesh(package.data(export),settings['height'])
        if found is None:continue
        meshes.append(export.table_index+1);edits+=[(export.serial_offset+at,data) for at,data in found]
    if not meshes or 'MaxDrawDistance' not in package.names:return edits
    link=package.name('StaticMesh')+package.name('ObjectProperty')+struct.pack('<ii',4,0)
    floats=package.name('FloatProperty')+struct.pack('<ii',4,0)
    wanted=[link+struct.pack('<i',index) for index in meshes]
    limits=[package.name(key)+floats for key in ('MaxDrawDistance','CachedMaxDrawDistance') if key in package.names]
    for export in tables.exports:
        if tables.export_class_name(export)!='StaticMeshComponent':continue
        data=package.data(export)
        if not any(link in data for link in wanted):continue
        for limit in limits:
            at=data.find(limit)
            if at<0:continue
            value=struct.unpack_from('<f',data,at+len(limit))[0]
            if 0<value<settings['distance']:
                edits.append((export.serial_offset+at+len(limit),struct.pack('<f',settings['distance'])))
    return edits

def properties(package,export):
    return {item.name:item for item in editor.parse_serialized_properties(
        Single(package,export),export,None)}

class Single:
    """Lets the shared property reader look at one object without the whole package."""
    def __init__(self,package,export):self._tables=package.tables;self._data=package.data(export)
    def object_data(self,export):return self._data
    def __getattr__(self,name):return getattr(self._tables,name)

def put(package,export,values):
    found=properties(package,export);edits=[]
    for key,value in values.items():
        if key not in found:raise ValueError('The color filter has no '+key+' value.')
        at=export.serial_offset+found[key].value_offset
        if type(value) is bool:edits.append((at-1,bytes([value])))   # booleans sit in the tag itself
        elif type(value) is float:edits.append((at,struct.pack('<f',value)))
        else:edits.append((at,package.name(value)))
    return edits,found

SHADING=dict(OcclusionScale=7.,MinOcclusion=.2,OcclusionQuality='AO_High')
# With world settings off, the filter's own values count. They keep the field in
# focus and glow less from grass and walls than the arenas' defaults.
GRADE=dict(bUseWorldSettings=False,TonemapperType='Tonemapper_Filmic',SceneDesaturation=.04,MinBlurAmount=0.,
           MaxFarBlurAmount=.3,BloomWeightSmall=.35,BloomWeightMedium=.45,BloomWeightLarge=.55)
COOL_SHADOWS=(.012,.006,-.012)
# Positions of the boxes in Psyonix's editor. The game ignores them, which leaves
# room for values this filter doesn't store.
EDITOR_ONLY=('NodePosY','NodePosX','DrawWidth','DrawHeight','OutDrawY','InDrawY')

def color_edits(package):
    exports={package.path_of(e):e for e in package.tables.exports if package.path_of(e).startswith(FILTER)}
    shading=exports[FILTER+'AmbientOcclusionEffect_1'];grade=exports[FILTER+'UberPostProcessEffect']
    first,_=put(package,shading,SHADING);second,found=put(package,grade,GRADE)
    spare=[found[key] for key in EDITOR_ONLY]
    if any(b.tag_offset-a.tag_offset!=28 for a,b in zip(spare,spare[1:])):raise ValueError('The color filter layout is not supported.')
    enum=next(n for n in package.names if n.startswith('E') and n.endswith('DOFQuality'))
    fill=(package.name('SceneShadows')+package.name('StructProperty')+struct.pack('<ii',12,0)+package.name('Vector')+
          struct.pack('<3f',*COOL_SHADOWS)+
          package.name('DepthOfFieldQuality')+package.name('ByteProperty')+struct.pack('<ii',8,0)+package.name(enum)+
          package.name('DOFQuality_High'))
    if len(fill)!=3*28:raise ValueError('The color filter layout is not supported.')
    return first+second+[(grade.serial_offset+spare[0].tag_offset,fill)]

def build(path,keys,settings):
    """Changed (offset, before, after) ranges for one package, or None when an edit doesn't fit."""
    package=Package(path,editor.DecryptionProvider(str(keys)))
    try:
        edits=color_edits(package) if Path(path).name.lower()=='startup.upk' else grass_edits(package,settings)
        return package.changes(edits)
    finally:package.close()

# ---- prepared edits ----------------------------------------------------------

def identity(path):
    """Cheap key for a game file: its size and both ends (the tables are at the start)."""
    path=Path(path);size=path.stat().st_size;result=hashlib.sha256()
    with path.open('rb') as stream:
        result.update(stream.read(1<<19));stream.seek(max(0,size-65536));result.update(stream.read(65536))
    return size,result.hexdigest()

def recipe(path,settings,keys):
    size,start=identity(path)
    look={} if path.name.lower()=='startup.upk' else {k:settings[k] for k in ('height','distance')}
    code=sha(Path(__file__).read_bytes()) if Path(__file__).is_file() else 'frozen'
    return sha(json.dumps([VERSION,code,path.name.lower(),size,start,look,sha(Path(keys).read_bytes())],sort_keys=True).encode())

def encode(ranges):
    return json.dumps([[o,len(a)] for o,a,_ in ranges]).encode()+b'\n'+b''.join(a+b for _,a,b in ranges)

def decode(raw):
    head,_,body=raw.partition(b'\n');ranges=[];at=0
    for offset,size in json.loads(head):
        if type(offset) is not int or type(size) is not int or offset<0 or size<=0:raise ValueError('Invalid prepared edit.')
        ranges.append((offset,body[at:at+size],body[at+size:at+2*size]));at+=2*size
    if at!=len(body):raise ValueError('Invalid prepared edit.')
    return ranges

def resolve(path,settings,keys,cache):
    """Prepared ranges for one file, from the cache when they still match it."""
    path=Path(path);file=Path(cache)/(recipe(path,settings,keys)+'.bin')
    try:
        raw=file.read_bytes()
        if sha(raw[32:])==raw[:32].hex():
            ranges=decode(raw[32:])
            with path.open('rb') as stream:
                for offset,before,_ in ranges:
                    stream.seek(offset)
                    if stream.read(len(before))!=before:raise ValueError('The game file changed.')
            return dict(name=path.name,cache=file.name,count=len(ranges))
    except (OSError,ValueError):pass
    try:ranges=build(path,keys,settings)
    except UNREADABLE as error:return dict(name=path.name,error=type(error).__name__+': '+' '.join(str(error).split())[:160])
    # Leave a file alone when part of its grass doesn't fit: half a field looks broken.
    if ranges is None:return dict(name=path.name,error='edit does not fit')
    raw=encode(ranges);avatar.atomic(file,bytes.fromhex(sha(raw))+raw)
    return dict(name=path.name,cache=file.name,count=len(ranges))

def _resolve(job):return resolve(*job)

def targets(cooked,settings):
    files=[]
    if settings['grass'] and settings['height']>STOCK_HEIGHT:
        files+=[p for p in sorted(cooked.iterdir()) if p.suffix.lower()=='.upk' and
                (ARENA.search(p.stem) and not p.stem.lower().startswith('menu_') or p.name.startswith('rs_lobby_'))]
    if settings['colors']:files.append(cooked/'Startup.upk')
    return [p for p in files if p.is_file() and not p.is_symlink() and NAME.fullmatch(p.name)]

def resolve_all(files,settings,keys,cache):
    jobs=[(str(p),settings,str(keys),str(cache)) for p in files]
    workers=min(6,max(1,(os.cpu_count() or 2)-1),len(jobs))
    if workers<2:return [_resolve(job) for job in jobs]
    with ProcessPoolExecutor(workers) as pool:return list(pool.map(_resolve,jobs,chunksize=2))

# ---- apply and restore -------------------------------------------------------

def write_ranges(path,rows):
    with path.open('r+b') as stream:
        for offset,data in rows:stream.seek(offset);stream.write(data)
        stream.flush();os.fsync(stream.fileno())

def owned(current,before,after):
    """True when every 512-byte sector is ours or the original (a write can be cut short)."""
    return all(current[i:i+512] in (before[i:i+512],after[i:i+512]) for i in range(0,len(before),512))

def restore(state,token=None):
    state=Path(state);journal=state/'session.json'
    if not journal.exists():return
    record=json.loads(journal.read_text('utf-8'))
    if token is not None and record['token']!=token:return
    avatar.closed();cooked=Path(record['cooked']).resolve()
    if cooked.name.lower()!='cookedpcconsole' or cooked.parent.name.lower()!='tagame':raise ValueError('Invalid UE6 Style recovery directory.')
    # Files on a drive that isn't connected may come back changed.
    if cooked.anchor and not Path(cooked.anchor).exists():
        raise ValueError('Reconnect the drive that has Rocket League to restore its arenas.')
    failed=[]
    for item in record['files']:
        name=item['name']
        if not NAME.fullmatch(name) or not re.fullmatch('[a-f0-9]{64}',item['backup']):raise ValueError('Invalid UE6 Style recovery record.')
        path=cooked/name
        if path.is_symlink():raise ValueError('UE6 Style recovery file is redirected.')
        # A removed file, or one that a game update replaced, has nothing of ours in it.
        if not path.is_file() or path.stat().st_size!=item['size']:continue
        raw=(state/'backups'/item['backup']).read_bytes()
        if sha(raw)!=item['backup']:raise ValueError('UE6 Style recovery backup failed verification.')
        with path.open('rb') as stream:
            if sha(stream.read(item['head']))!=item['headHash']:continue
            todo=[];known=True
            for offset,before,after in decode(raw):
                stream.seek(offset);current=stream.read(len(before))
                if current==before:continue
                if not owned(current,before,after):known=False;break
                todo.append((offset,before))
        if not known:failed.append(name);continue
        if todo:
            write_ranges(path,todo)
            with path.open('rb') as stream:
                for offset,before in todo:
                    stream.seek(offset)
                    if stream.read(len(before))!=before:raise ValueError('Restored arena failed verification: '+name)
    if failed:raise avatar.RecoveryError('A UE6 Style file changed elsewhere; its backup was kept: '+failed[0],
        'recovery_check',failed[0],'changed',session='EngineStyle',unresolved=','.join(failed[:8]))
    journal.unlink()
    for item in record['files']:(state/'backups'/item['backup']).unlink(missing_ok=True)

def prune(cache,keep):
    """Drop edits for older game versions and settings."""
    for file in Path(cache).glob('*.bin'):
        if file.name not in keep:
            try:file.unlink()
            except OSError:pass

def prepare(args):
    avatar.closed();state=Path(args.state)
    if (state/'session.json').exists():avatar.restore_coordinated(state)
    settings=config(json.loads(args.config.read_text('utf-8')) if args.config.exists() else {})
    if not settings['enabled'] or not (settings['grass'] or settings['colors']):return 'UE6 Style is off.'
    cooked=(args.game/'TAGame/CookedPCConsole').resolve()
    cache=state/'prepared';backups=state/'backups'
    cache.mkdir(parents=True,exist_ok=True);backups.mkdir(exist_ok=True)
    files=targets(cooked,settings);results=resolve_all(files,settings,args.keys,cache)
    problems=[r for r in results if 'error' in r];ready=[r for r in results if r.get('count')]
    prune(cache,{r['cache'] for r in results if 'cache' in r})
    notice=''
    if problems:notice=' skipped='+str(len(problems))+' detail='+'; '.join(r['name']+' '+r['error'] for r in problems[:6])
    if not ready:return 'UE6 Style was not prepared. No supported game file was found.'+notice
    token=uuid.uuid4().hex;marker=state/('ready-'+token);records=[];work=[]
    for result in ready:
        path=cooked/result['name'];raw=(cache/result['cache']).read_bytes()[32:];backup=sha(raw)
        avatar.atomic(backups/backup,raw)
        ranges=decode(raw);head=min(offset for offset,_,_ in ranges)
        head=min(head,1<<19)
        with path.open('rb') as stream:start=sha(stream.read(head))
        records.append(dict(name=path.name,size=path.stat().st_size,head=head,headHash=start,backup=backup))
        work.append((path,ranges))
    command=[sys.executable] if getattr(sys,'frozen',False) else [sys.executable,str(Path(avatar.__file__).resolve())]
    command+=['--watch','--state',str(state),'--parent',str(args.parent),'--ready',str(marker),'--token',token]
    watcher=subprocess.Popen(command,creationflags=0x08000000,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    for _ in range(200):
        if marker.exists():break
        if watcher.poll() is not None:raise ValueError('UE6 Style recovery could not start.')
        time.sleep(.05)
    else:watcher.terminate();raise ValueError('UE6 Style recovery did not become ready.')
    avatar.atomic(state/'session.json',json.dumps(dict(kind=KIND,cooked=str(cooked),token=token,watcher=watcher.pid,files=records)).encode())
    try:
        for path,ranges in work:
            avatar.closed()
            with path.open('rb') as stream:
                for offset,before,_ in ranges:
                    stream.seek(offset)
                    if stream.read(len(before))!=before:raise ValueError('An arena changed during preparation: '+path.name)
            write_ranges(path,[(offset,after) for offset,_,after in ranges])
            with path.open('rb') as stream:
                for offset,_,after in ranges:
                    stream.seek(offset)
                    if stream.read(len(after))!=after:raise ValueError('An installed arena failed verification: '+path.name)
    except Exception:avatar.restore_coordinated(state,token);raise
    arenas=sum(r['name'].lower()!='startup.upk' for r in ready)
    return ('UE6 Style prepared. arenas='+str(arenas)+' colors='+('1' if len(ready)>arenas else '0')+notice+
            ' Originals restore after game exit.')
