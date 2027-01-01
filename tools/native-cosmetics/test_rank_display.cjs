// Execute the actual AS3 rank display after removing only declarations/type syntax.
const fs=require('fs'),vm=require('vm'),assert=require('assert');
const source=fs.readFileSync(__dirname+'/RankDisplay.as','utf8');
const body=source.match(/public final class RankDisplay\s*\{([\s\S]*)\}\s*\}\s*$/)[1]
 .replace(/private static var /g,'let ').replace(/private static const /g,'const ')
 .replace(/(?:private|public) static function /g,'function ')
 .replace(/for\(var tile:Object in tiles\)paint/,'for(var tile of tiles.keys())paint')
 .replace(/tiles\[tile\]=state/,'tiles.set(tile,state)').replace(/tiles\[tile\]/,'tiles.get(tile)')
 .replace(/for\(var view:Object in badges\)/,'for(var view of badges.keys())').replace('badges[view]=true','badges.set(view,true)')
 .replace(/:\s*(?:TimerEvent|Timer|String|Boolean|Number|Object|Array|Dictionary|int|void|Error)\b(?!\s*\()/g,'');
const ABI='RocketSwap.DeveloperTitles.v2';
function fixture(abi=ABI,launch='') {
 const real={level:3,wins:4};let now=0,reply='',sent=[],armed=false,clipboard=0;
 const api={Rankings:{getRankFrameNameByTier:t=>'rank'+t,getRankNameByTier:t=>'Rank '+t},LocalPlayer:{PlayerID:'Epic|'+'A'.repeat(32)+'|0'},
 SeasonReward:{get Level(){return run.reward(real.level,0,launch);},get Wins(){return run.reward(real.wins,1,launch);},WinsRequired:10},DevUtil:{Log:()=>{}},UIShellHooks:{SHELL_CallUnrealFunction:()=>abi},
 Shell:{CopyToClipboard:t=>{if(!t.startsWith(ABI+':'))clipboard++;if(t===ABI+':poll')armed=true;else sent.push(t);},
  PasteFromClipboard:()=>{if(!armed){clipboard++;return '';}armed=false;return reply;}}};
 const context={getDefinitionByName:n=>api[n.split('::')[1]],getTimer:()=>now,Dictionary:function(){return new Map();},Number,String,Error,int:n=>n|0,
 Timer:function(){this.addEventListener=()=>{};this.start=()=>{};},TimerEvent:{TIMER:'timer'}};
 const run=vm.runInNewContext('(()=>{'+body+';return {attach,reward,badge,tick};})()',context);
 return {run,sent,real,season:api.SeasonReward,clipboard:()=>clipboard,ranks:t=>{reply='RSINS1\t0|0|stay|0|current|0|0|0'+(t?'|'+t:'')+'\nRSDEV1\n';},silent:()=>{reply='';},
 tick:(ms=50)=>{now+=ms;run.tick(null);}};
}
function tile(tier=5,mmr='431') {
 const icon={visible:true,currentFrame:'rank'+tier,gotoAndStop(f){this.currentFrame=f;}};
 return {rankIcon:icon,rankTextField:{text:'RANK '+tier,visible:false},divisionTextField:{text:'DIVISION II',visible:false},
 unrankedProgressBar:{visible:false},mmrMC:{visible:true,mmrLabel:{text:mmr}}};
}
const look=t=>[t.rankIcon.visible,t.rankIcon.currentFrame,t.rankTextField.text,t.divisionTextField.text,t.unrankedProgressBar.visible,t.mmrMC.visible,t.mmrMC.mmrLabel.text];
const REAL=look(tile()),SSL=[true,'rank22','RANK 22','',false,true,'2000'];
let count=0;function test(name,fn){fn();count++;console.log('PASS',name);}
test('launch ranks show before the first reply',()=>{let f=fixture(),t=tile();f.run.attach(t,{Id:11},'11:22:2000');assert.deepEqual(look(t),SSL);});
test('no saved rank leaves the tile alone',()=>{let f=fixture(),t=tile();f.run.attach(t,{Id:11},'');f.tick();assert.deepEqual(look(t),REAL);});
test('a rank chosen while the game is open appears, changes and goes back',()=>{let f=fixture(),t=tile(),other=tile(3,'200');
 f.run.attach(t,{Id:11},'');f.run.attach(other,{Id:10},'');f.ranks('11:22:2000');f.tick();assert.deepEqual(look(t),SSL);assert.deepEqual(look(other),look(tile(3,'200')));
 f.ranks('11:7:612,10:1:90');f.tick();assert.deepEqual(look(t),[true,'rank7','RANK 7','',false,true,'612']);assert.equal(other.mmrMC.mmrLabel.text,'90');
 f.ranks('');f.tick();assert.deepEqual(look(t),REAL);assert.deepEqual(look(other),look(tile(3,'200')));});
test('unplaced player gets the progress circle back',()=>{let f=fixture(),t=tile(0,'----');t.rankIcon.visible=false;t.unrankedProgressBar.visible=true;const before=look(t);
 f.run.attach(t,{Id:11},'');f.ranks('11:22:2000');f.tick();assert.deepEqual(look(t),SSL);f.ranks('');f.tick();assert.deepEqual(look(t),before);});
test('the game redrawing a tile keeps the chosen rank and learns the new real one',()=>{let f=fixture(),t=tile();f.ranks('11:22:2000');f.run.attach(t,{Id:11},'');f.tick();
 Object.assign(t,tile(6,'480'));f.run.attach(t,{Id:11},'');assert.deepEqual(look(t),SSL);f.ranks('');f.tick();assert.deepEqual(look(t),look(tile(6,'480')));});
test('a rating the game rewrites on its own is covered and restored',()=>{let f=fixture(),t=tile();f.ranks('11:22:2000');f.run.attach(t,{Id:11},'');f.tick();
 t.mmrMC.mmrLabel.text='440';t.mmrMC.visible=false;f.tick();assert.deepEqual(look(t),SSL);f.ranks('');f.tick();assert.equal(t.mmrMC.mmrLabel.text,'440');assert.equal(t.mmrMC.visible,false);});
test('a tile reused for another playlist follows that playlist',()=>{let f=fixture(),t=tile();f.ranks('11:22:2000');f.run.attach(t,{Id:11},'');f.tick();
 Object.assign(t,tile());f.run.attach(t,{Id:1},'');f.tick();assert.deepEqual(look(t),REAL);});
test('a missing row or missing parts do not fail',()=>{let f=fixture();f.ranks('11:22:2000');f.run.attach(tile(),null,'');f.run.attach(null,null,'');
 f.run.attach({rankIcon:null,rankTextField:null,divisionTextField:null,unrankedProgressBar:null,mmrMC:null},{Id:11},'');f.tick();f.ranks('');f.tick();});
test('invalid ranks are ignored',()=>{let f=fixture(),t=tile();f.run.attach(t,{Id:11},'');f.ranks('11:23:2000,11:x:1,11:5:99999,:,11');f.tick();assert.deepEqual(look(t),REAL);});
test('other replies and an empty reply change nothing',()=>{let f=fixture(),t=tile();f.ranks('11:22:2000');f.run.attach(t,{Id:11},'');f.tick();f.silent();f.tick();f.tick();assert.deepEqual(look(t),SSL);});
test('asks once when opened, then only after 15 silent seconds',()=>{let f=fixture();f.run.attach(tile(),{Id:11},'');assert.deepEqual(f.sent,[ABI+':send:Epic|'+'a'.repeat(32)+';']);
 for(let i=0;i<290;i++)f.tick();assert.equal(f.sent.length,1);for(let i=0;i<20;i++)f.tick();assert.equal(f.sent.length,2);f.ranks('');for(let i=0;i<900;i++)f.tick();assert.equal(f.sent.length,2);});
test('a waiting reply is used instead of asking again',()=>{let f=fixture();f.ranks('11:22:2000');f.run.attach(tile(),{Id:11},'');assert.equal(f.sent.length,0);});
test('never touches the real clipboard without the connection',()=>{let f=fixture('');const t=tile();f.run.attach(t,{Id:11},'11:22:2000');for(let i=0;i<300;i++)f.tick();assert.equal(f.sent.length,0);assert.equal(f.clipboard(),0);assert.deepEqual(look(t),SSL);});
function badge(f,onStage=true) {
 const view={stage:onStage?{}:null,draws:0,setRewardLevel(l){this.level=l;this.draws++;},setWinProgress(w,r){this.wins=w;this.required=r;}};
 view.draw=()=>{view.setRewardLevel(f.season.Level);view.setWinProgress(f.season.Wins,f.season.WinsRequired);f.run.badge(view);};view.draw();return view;
}
const season=v=>[v.level,v.wins,v.required];
test('launch season rewards show before the first reply',()=>{let f=fixture(ABI,'8:10');assert.deepEqual(season(badge(f)),[8,10,10]);});
test('no saved reward shows the real one',()=>{let f=fixture();assert.deepEqual(season(badge(f)),[3,4,10]);f.tick();assert.deepEqual(season(badge(f)),[3,4,10]);});
test('a season reward chosen while the game is open appears, changes and goes back',()=>{let f=fixture(),v=badge(f);
 f.ranks('|8:10');f.tick();assert.deepEqual(season(v),[8,10,10]);f.ranks('|2:-1');f.tick();assert.deepEqual(season(v),[2,4,10]);
 f.ranks('|-1:0');f.tick();assert.deepEqual(season(v),[3,0,10]);f.ranks('');f.tick();assert.deepEqual(season(v),[3,4,10]);});
test('launch rewards go back to the real one too',()=>{let f=fixture(ABI,'8:10'),v=badge(f);f.ranks('');f.tick();assert.deepEqual(season(v),[3,4,10]);v.draw();assert.deepEqual(season(v),[3,4,10]);});
test('the badge redraws only when the reward changes',()=>{let f=fixture(),v=badge(f);f.ranks('|8:10');f.tick();const n=v.draws;f.tick();f.ranks('11:22:2000|8:10');f.tick();assert.equal(v.draws,n);});
test('a badge off screen is left alone and one broken badge does not stop the others',()=>{let f=fixture(),off=badge(f,false),bad=badge(f),v=badge(f);bad.setRewardLevel=()=>{throw Error('gone');};
 f.ranks('|8:10');f.tick();assert.deepEqual(season(off),[3,4,10]);assert.deepEqual(season(v),[8,10,10]);});
test('ranks and rewards arrive together and change apart',()=>{let f=fixture(),t=tile(),v=badge(f);f.run.attach(t,{Id:11},'');f.ranks('11:22:2000|8:10');f.tick();assert.deepEqual(look(t),SSL);assert.deepEqual(season(v),[8,10,10]);
 f.ranks('11:22:2000');f.tick();assert.deepEqual(look(t),SSL);assert.deepEqual(season(v),[3,4,10]);});
test('ranks saved at launch still show when rewards were drawn first',()=>{let f=fixture(ABI,'8:10'),v=badge(f),t=tile();f.run.attach(t,{Id:11},'11:22:2000');assert.deepEqual(look(t),SSL);assert.deepEqual(season(v),[8,10,10]);});
test('invalid rewards show the real one',()=>{for(let bad of ['9:1','8:11','-2:1','x','8','8:1:1']){let f=fixture(),v=badge(f);f.ranks('|'+bad);f.tick();assert.deepEqual(season(v),[3,4,10]);}});
console.log(count+' actual rank display checks passed');
