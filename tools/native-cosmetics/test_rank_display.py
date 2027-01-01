"""Saved ranks and their way to the open game. Needs no game files."""
from pathlib import Path
import http.client
import json
import tempfile
import threading
import time
import unittest

import developer_bridge as bridge
import rank_display

ID='Epic|'+'a'*32


class RankTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.data=Path(self.temp.name);self.state=self.data/'RankSpoofing/Backups/rank_spoofs.json'
        self.state.parent.mkdir(parents=True)
    def save(self,*rows):
        self.state.write_text(json.dumps(dict(version=1,playlists=[dict(playlistId=p,rankTier=t,mmr=m) for p,t,m in rows])))
    def test_saved_playlists_become_one_line(self):
        self.assertEqual(rank_display.wire(self.data),'')
        self.save((10,22,5000),(11,0,0));self.assertEqual(rank_display.wire(self.data),'10:22:5000,11:0:0')
        self.save();self.assertEqual(rank_display.wire(self.data),'')
    def test_bad_values_leave_out_only_that_playlist(self):
        self.save((10,23,5),(99,1,1),(11,True,1),(13,-1,1),(27,1,5001),(28,'2',1),(30,4,300))
        self.assertEqual(rank_display.wire(self.data),'30:4:300')
        for text in ('','[]','{"playlists":5}','{"playlists":[1]}','x'*70000):
            self.state.write_text(text);self.assertEqual(rank_display.wire(self.data),'')
    def test_single_playlist_from_an_older_version(self):
        old=self.data/'rank-spoof.tsv'
        old.write_text('1\t11\t22\t2000\t8\t10');self.assertEqual(rank_display.wire(self.data),'11:22:2000')
        old.write_text('0\t11\t22\t2000');self.assertEqual(rank_display.wire(self.data),'')
        old.write_text('1\t11');self.assertEqual(rank_display.wire(self.data),'')
        old.write_text('1\t11\t22\t2000');self.save();self.assertEqual(rank_display.wire(self.data),'')
    def test_season_rewards_and_combined_fields(self):
        old=self.data/'rank-spoof.tsv';self.assertEqual(rank_display.fields(self.data),'')
        for text,expected in [('8\t10','8:10'),('-1\t-1',''),('8','8:-1'),('-1\t0','-1:0'),('9\t11',''),('0\t5','0:5'),('x','')]:
            old.write_text('0\t11\t22\t2000\t'+text);self.assertEqual(rank_display.reward_wire(self.data),expected)
        old.write_text('0\t11\t22\t2000\t8\t10');self.assertEqual(rank_display.fields(self.data),'||8:10')
        self.save((11,22,2000));self.assertEqual(rank_display.fields(self.data),'|11:22:2000|8:10')
        old.unlink();self.assertEqual(rank_display.fields(self.data),'|11:22:2000')
    def start(self):
        server=bridge.Bridge(self.data/'DeveloperTitles',peer=lambda port:12345,port=0);server.start();self.addCleanup(server.close)
        self.port=server.server.server_address[1];return server
    def ask(self,watch=''):
        connection=http.client.HTTPConnection('127.0.0.1',self.port,timeout=10)
        try:
            connection.request('GET','/rs-developers-v1',headers={'X-RSDeveloper-Account':'RocketSwap.DeveloperTitles.v2:send:'+ID+watch+';'})
            return connection.getresponse().read().decode()
        except (http.client.HTTPException,ConnectionError):return None
        finally:connection.close()
    def test_change_reaches_the_game_at_once(self):
        server=self.start();self.assertEqual(self.ask().split('\n')[0],'RSINS1\t0|0|stay|0|current|0|0|0')
        result=[];thread=threading.Thread(target=lambda:result.append(self.ask(':watch')));began=time.monotonic();thread.start();time.sleep(.3)
        self.save((11,22,2000));server.event_api.SetEvent(server.edit_event);thread.join()
        self.assertLess(time.monotonic()-began,2)
        self.assertEqual(result[0].split('\n')[0],'RSINS1\t0|0|stay|0|current|0|0|0|11:22:2000')
    def test_replaced_request_leaves_the_change_for_the_newer_one(self):
        server=self.start();self.ask();results={}
        def watch(name):results[name]=(self.ask(':watch'),time.monotonic())
        first=threading.Thread(target=watch,args=('first',));first.start();time.sleep(.3)
        second=threading.Thread(target=watch,args=('second',));second.start();time.sleep(.3)
        request=self.data/'Profiles/live-name-request.json';request.parent.mkdir()
        request.write_text(json.dumps(dict(nonce='1',name='Test',requestedAtMs=int(time.time()*1000))))
        began=time.monotonic();server.event_api.SetEvent(server.edit_event);first.join();second.join()
        self.assertIsNone(results['first'][0]);self.assertIn('RSNAME1\t1\tTest',results['second'][0])
        self.assertLess(results['second'][1]-began,1.5)


if __name__=='__main__':unittest.main()
