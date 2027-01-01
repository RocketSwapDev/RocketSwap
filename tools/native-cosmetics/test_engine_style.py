"""UE6 Style contracts on made-up data. No game files and no running game needed."""
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
import types
import unittest
from unittest import mock
import zlib

ROOT=Path(__file__).resolve().parents[1]
for name in ('native-cosmetics','CarColorsRuntime','live-preset-ui','menu-ticker-runtime','custom-texture-runtime/Backend'):
    sys.path.insert(0,str(ROOT/name))
import engine_style as es
import native_avatar as avatar

BLOCK=0x20000

def mesh(levels,size=100.):
    """A static mesh with one strip per pair of ground and tip heights."""
    points=[(x*size,y*size,z) for z in levels for x in (-1,0,1) for y in (-1,0,1)]
    low,high=min(levels),max(levels);extent=(size,size,(high-low)/2)
    box=struct.pack('<7f',0,0,(low+high)/2,*extent,sum(v*v for v in extent)**.5)
    return (b'\0'*40+box+b'\0'*64+struct.pack('<4i',12,len(points),12,len(points))+
            b''.join(struct.pack('<3f',*p) for p in points)+b'\0'*32)

def apply(data,edits):
    data=bytearray(data)
    for at,value in edits:data[at:at+len(value)]=value
    return bytes(data)

class FakePackage(es.Package):
    """One compressed chunk in a plain file."""
    def __init__(self,path,plain,lead=64):
        pieces=[plain[i:i+BLOCK] for i in range(0,len(plain),BLOCK)];packed=[zlib.compress(p,9) for p in pieces]
        raw=struct.pack('<Iiii',es.editor.PACKAGE_FILE_TAG,BLOCK,sum(map(len,packed)),len(plain))
        raw+=b''.join(struct.pack('<ii',len(a),len(b)) for a,b in zip(packed,pieces))+b''.join(packed)
        Path(path).write_bytes(b'H'*lead+raw+b'T'*64)
        self.chunks=[types.SimpleNamespace(compressed_offset=lead,compressed_size=len(raw),uncompressed_offset=0,uncompressed_size=len(plain))]
        self.stream=Path(path).open('rb');self.loaded={};self.names={}

class Edits(unittest.TestCase):
    def test_padding_keeps_exact_length(self):
        data=os.urandom(3000)+b'grass'*4000;base=len(es.pack(data))
        made=0
        for extra in range(0,40):
            packed=es.pack(data,base+extra)
            if packed is None:continue
            made+=1;self.assertEqual(len(packed),base+extra);self.assertEqual(zlib.decompress(packed),data)
        self.assertGreater(made,25)
        self.assertIsNone(es.pack(data,base-60))

    def test_grass_gets_taller_and_keeps_its_ground(self):
        for levels,expected in (((0.,8.),(0.,20.)),((-1.84,6.16,.47,8.47),(-1.84,18.16,.47,20.47))):
            data=mesh(levels);edits=es.grass_mesh(data,20.);self.assertIsNotNone(edits,levels)
            changed=apply(data,edits);self.assertEqual(len(changed),len(data))
            start,count=es.positions(changed);values=struct.unpack_from('<%df'%(3*count),changed,start)
            for want,got in zip(sorted(expected),sorted(set(round(z,2) for z in values[2::3]))):self.assertAlmostEqual(want,got,2)
            self.assertEqual(values[0::3],struct.unpack_from('<%df'%(3*count),data,start)[0::3])
            box=struct.unpack_from('<7f',changed,40);low,high=min(expected),max(expected)
            self.assertAlmostEqual(box[2],(low+high)/2,3);self.assertAlmostEqual(box[5],(high-low)/2,3)
            self.assertGreaterEqual(box[6]+1e-3,sum(v*v for v in box[3:6])**.5)

    def test_other_meshes_are_left_alone(self):
        for levels in ((0.,0.),(0.,12.),(0.,8.,4.),tuple(float(z) for z in range(0,60,3))):
            self.assertIsNone(es.grass_mesh(mesh(levels),20.),levels)
        self.assertIsNone(es.grass_mesh(b'\0'*500,20.))

    def test_settings_are_checked(self):
        self.assertFalse(es.config({})['enabled'])
        for bad in (dict(height=7),dict(height=41),dict(height='20'),dict(height=float('nan')),dict(enabled=1),dict(distance=30000)):
            with self.assertRaises(ValueError,msg=bad):es.config(bad)

class Files(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup);root=Path(self.temp.name)
        self.cooked=root/'game/TAGame/CookedPCConsole';self.cooked.mkdir(parents=True)
        self.state=root/'RocketSwapRS/EngineStyle';(self.state/'backups').mkdir(parents=True)
        patcher=mock.patch.object(avatar,'closed');self.closed=patcher.start();self.addCleanup(patcher.stop)

    def package(self,seed=1):
        import random
        source=random.Random(seed);words=[source.randbytes(12) for _ in range(300)]
        plain=b''.join(source.choice(words) for _ in range(3*BLOCK//12+50))
        path=self.cooked/'Test_P.upk';return path,plain,FakePackage(path,plain)

    def test_changes_keep_the_file_layout(self):
        path,plain,package=self.package();original=path.read_bytes()
        edits=[(BLOCK+500,b'g'*600),(BLOCK-80,b'\0'*160)]
        ranges=package.changes(edits);package.stream.close()
        self.assertTrue(ranges)
        es.write_ranges(path,[(offset,after) for offset,_,after in ranges]);changed=path.read_bytes()
        self.assertEqual(len(changed),len(original));self.assertEqual(changed[:64],original[:64])
        wanted=apply(plain,edits)
        size=package.chunks[0].compressed_size
        self.assertEqual(es.editor.decompress_chunk_payload(changed[64:64+size],len(plain)),wanted)
        es.write_ranges(path,[(offset,before) for offset,before,_ in ranges]);self.assertEqual(path.read_bytes(),original)

    def test_an_edit_that_does_not_fit_changes_nothing(self):
        path,plain,package=self.package()
        original=path.read_bytes()
        self.assertIsNone(package.changes([(0,os.urandom(2*BLOCK))]));package.stream.close()
        self.assertEqual(path.read_bytes(),original)

    def test_one_block_can_pay_for_another(self):
        path,plain,package=self.package();original=path.read_bytes()
        edits=[(100,os.urandom(400)),(BLOCK+500,b'g'*6000)]
        ranges=package.changes(edits);package.stream.close();self.assertEqual([r[0] for r in ranges],[64])
        es.write_ranges(path,[(offset,after) for offset,_,after in ranges]);changed=path.read_bytes()
        self.assertEqual(len(changed),len(original))
        self.assertEqual(es.editor.decompress_chunk_payload(changed[64:64+package.chunks[0].compressed_size],len(plain)),apply(plain,edits))

    def session(self,name='Test_P.upk',token='a'*32):
        """An applied session on a plain file: two edited ranges behind a 64-byte header."""
        path=self.cooked/name;original=bytes(range(256))*40;path.write_bytes(original)
        ranges=[(1024,original[1024:3072],b'x'*2048),(5000,original[5000:5100],b'y'*100)]
        raw=es.encode(ranges);backup=es.sha(raw);(self.state/'backups'/backup).write_bytes(raw)
        es.write_ranges(path,[(o,a) for o,_,a in ranges])
        record=dict(kind=es.KIND,cooked=str(self.cooked),token=token,watcher=0,
                    files=[dict(name=name,size=len(original),head=1024,headHash=es.sha(original[:1024]),backup=backup)])
        (self.state/'session.json').write_text(json.dumps(record));return path,original

    def done(self):return not (self.state/'session.json').exists() and not list((self.state/'backups').iterdir())

    def test_restore_is_exact(self):
        path,original=self.session();avatar.restore(self.state)
        self.assertEqual(path.read_bytes(),original);self.assertTrue(self.done())
        self.closed.assert_called()

    def test_restore_after_an_interrupted_write(self):
        path,original=self.session()
        with path.open('r+b') as stream:stream.seek(1024+512);stream.write(original[1536:3072])
        avatar.restore(self.state);self.assertEqual(path.read_bytes(),original);self.assertTrue(self.done())

    def test_game_update_or_removed_file_is_kept(self):
        path,original=self.session();update=b'new version'*900;path.write_bytes(update[:len(original)])
        avatar.restore(self.state);self.assertEqual(path.read_bytes(),update[:len(original)]);self.assertTrue(self.done())
        path,_=self.session();path.unlink();avatar.restore(self.state);self.assertFalse(path.exists());self.assertTrue(self.done())

    def test_unknown_change_is_kept_and_reported(self):
        path,_=self.session()
        with path.open('r+b') as stream:stream.seek(1100);stream.write(b'someone else')
        before=path.read_bytes()
        with self.assertRaises(avatar.RecoveryError):avatar.restore(self.state)
        self.assertEqual(path.read_bytes(),before);self.assertFalse(self.done())

    def test_damaged_backup_is_never_written(self):
        path,_=self.session();before=path.read_bytes();backup=next((self.state/'backups').iterdir());backup.write_bytes(backup.read_bytes()[:-1]+b'?')
        with self.assertRaises(ValueError):avatar.restore(self.state)
        self.assertEqual(path.read_bytes(),before);self.assertTrue((self.state/'session.json').exists())

    def test_a_disconnected_drive_keeps_the_record(self):
        self.session();journal=self.state/'session.json';record=json.loads(journal.read_text())
        free=next((letter for letter in 'QRSTUVWXYZ' if not Path(letter+':\\').exists()),None)
        if free is None:self.skipTest('No free drive letter')
        record['cooked']=free+':\\game\\TAGame\\CookedPCConsole';journal.write_text(json.dumps(record))
        with self.assertRaises(ValueError):avatar.restore(self.state)
        self.assertTrue(journal.exists())

    def test_an_old_watcher_does_nothing(self):
        path,_=self.session();before=path.read_bytes();avatar.restore(self.state,'b'*32)
        self.assertEqual(path.read_bytes(),before);self.assertTrue((self.state/'session.json').exists())

    def test_other_sessions_undo_this_style_first(self):
        other=self.state.parent/'NativeMatchMap';other.mkdir();order=[]
        fake=types.SimpleNamespace(restore=lambda state,token,game=None:order.append((self.state/'session.json').exists()))
        (other/'session.json').write_text(json.dumps(dict(kind='matchMap',token='c'*32)))
        with mock.patch.dict(sys.modules,match_map=fake):
            path,original=self.session();avatar.restore(other,'d'*32)   # a watcher of an older launch
            self.assertEqual(order,[True]);self.assertNotEqual(path.read_bytes(),original)
            avatar.restore(other,'c'*32)
            self.assertEqual(order,[True,False]);self.assertEqual(path.read_bytes(),original)

    def test_targets_are_arenas_only(self):
        for name in ('Park_P.upk','CS_Field.upk','MENU_Main_p.upk','TAGame.upk','Startup.upk','body_octane_SF.upk','Labs_Octagon_P.upk','Park_P.upk.bak'):
            (self.cooked/name).write_bytes(b'0')
        on=es.config(dict(enabled=True));names=[p.name for p in es.targets(self.cooked,on)]
        self.assertEqual(names,['CS_Field.upk','Labs_Octagon_P.upk','Park_P.upk','Startup.upk'])
        self.assertEqual([p.name for p in es.targets(self.cooked,dict(on,grass=False))],['Startup.upk'])
        self.assertNotIn('Startup.upk',[p.name for p in es.targets(self.cooked,dict(on,colors=False))])

if __name__=='__main__':unittest.main()
