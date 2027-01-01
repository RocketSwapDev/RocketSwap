package rocketswap.rank {
    import flash.events.TimerEvent;
    import flash.utils.Dictionary;
    import flash.utils.Timer;
    import flash.utils.getTimer;
    import flash.utils.getDefinitionByName;

    // Shows the chosen ranks on the Play menu's playlist tiles and the chosen
    // season reward level, and follows changes made in RocketSwap while the game
    // is open. Display only.
    public final class RankDisplay {
        private static const ABI:String="RocketSwap.DeveloperTitles.v2";
        private static var timer:Timer;
        private static var tiles:Dictionary=new Dictionary(true);
        private static var badges:Dictionary=new Dictionary(true);
        private static var ranks:Object={};
        // Level and wins; -1 shows the real one.
        private static var rewards:Array=[-1,-1];
        private static var rankWire:String="";
        private static var rewardWire:String="";
        private static var live:Boolean=false;
        private static var ready:Boolean=false;
        private static var nextProbe:int=0;
        private static var lastReply:int=0;

        // Called after the game has drawn a tile with its real rank.
        public static function attach(tile:Object,row:Object,launch:String):void {
            if(tile==null)return;
            if(!live && rankWire.length==0)useRanks(launch);
            start();
            var state:Object={id:row==null ? "" : String(row.Id),applied:false};
            tiles[tile]=state;
            paint(tile,state);
        }
        // Called with the real season reward level (0) or wins (1) that the game reads.
        public static function reward(real:Object,which:int,launch:String):Object {
            if(!live && rewardWire.length==0)useRewards(launch);
            start();
            return rewards[which]<0 ? real : rewards[which];
        }
        // Called after the game has drawn a season reward badge.
        public static function badge(view:Object):void {
            if(view!=null)badges[view]=true;
        }
        private static function start():void {
            if(timer!=null)return;
            timer=new Timer(50);
            timer.addEventListener(TimerEvent.TIMER,tick);
            timer.start();
            log("rank-start");
            tick(null);
        }
        private static function useRanks(text:String):void {
            rankWire=text;ranks=parse(text);
        }
        private static function useRewards(text:String):Boolean {
            rewardWire=text;
            var match:Object=/^(-1|[0-8]):(-1|[0-9]|10)$/.exec(text);
            var level:int=match==null ? -1 : int(match[1]);
            var wins:int=match==null ? -1 : int(match[2]);
            var changed:Boolean=level!=rewards[0] || wins!=rewards[1];
            rewards=[level,wins];
            return changed;
        }
        // The same redraw the game does when its own reward data changes.
        private static function redrawBadges():void {
            var data:Object=getDefinitionByName("tagame.api::SeasonReward");
            for(var view:Object in badges) {
                try {
                    if(view.stage==null)continue;
                    view.setRewardLevel(data["Level"]);
                    view.setWinProgress(data["Wins"],data["WinsRequired"]);
                } catch(ignored:Error) {}
            }
        }
        private static function parse(text:String):Object {
            var result:Object={};
            var items:Array=text.split(",");
            for(var i:int=0;i<items.length && i<32;i++) {
                var match:Object=/^([0-9]{1,3}):([0-9]{1,2}):([0-9]{1,4})$/.exec(String(items[i]));
                if(match!=null && Number(match[2])<=22)result[String(match[1])]={tier:Number(match[2]),mmr:String(match[3])};
            }
            return result;
        }
        private static function paint(tile:Object,state:Object):void {
            var label:Object=tile.mmrMC==null ? null : tile.mmrMC.mmrLabel;
            if(state.applied) {
                // The game rewrote its rating on its own: keep that as the real one.
                if(label!=null && label.text!=state.mmr) {state.realMmr=label.text;state.realMmrShown=tile.mmrMC.visible;}
            }
            var rank:Object=state.id.length>0 ? ranks[state.id] : null;
            if(rank==null) {
                if(state.applied) {restore(tile,state,label);state.applied=false;}
                return;
            }
            if(!state.applied) {remember(tile,state,label);state.applied=true;}
            var names:Object=getDefinitionByName("tagame.constants::Rankings");
            if(tile.rankIcon!=null) {
                tile.rankIcon.visible=true;
                if(state.tier!=rank.tier)tile.rankIcon.gotoAndStop(names["getRankFrameNameByTier"](rank.tier));
            }
            if(tile.rankTextField!=null && state.tier!=rank.tier)tile.rankTextField.text=String(names["getRankNameByTier"](rank.tier)).toUpperCase();
            // A chosen rank has no division. Hovering shows this field again, so empty it.
            if(tile.divisionTextField!=null && tile.divisionTextField.text!="")tile.divisionTextField.text="";
            if(tile.unrankedProgressBar!=null)tile.unrankedProgressBar.visible=false;
            if(label!=null) {
                if(label.text!=rank.mmr)label.text=rank.mmr;
                tile.mmrMC.visible=true;state.mmr=label.text;
            }
            state.tier=rank.tier;
        }
        private static function remember(tile:Object,state:Object,label:Object):void {
            if(tile.rankIcon!=null) {state.frame=tile.rankIcon.currentFrame;state.iconShown=tile.rankIcon.visible;}
            if(tile.rankTextField!=null)state.rankText=tile.rankTextField.text;
            if(tile.divisionTextField!=null)state.division=tile.divisionTextField.text;
            if(tile.unrankedProgressBar!=null)state.progressShown=tile.unrankedProgressBar.visible;
            if(label!=null) {state.realMmr=label.text;state.realMmrShown=tile.mmrMC.visible;}
            state.tier=-1;
        }
        private static function restore(tile:Object,state:Object,label:Object):void {
            if(tile.rankIcon!=null) {tile.rankIcon.gotoAndStop(state.frame);tile.rankIcon.visible=state.iconShown;}
            if(tile.rankTextField!=null)tile.rankTextField.text=state.rankText;
            if(tile.divisionTextField!=null)tile.divisionTextField.text=state.division;
            if(tile.unrankedProgressBar!=null)tile.unrankedProgressBar.visible=state.progressShown;
            if(label!=null) {label.text=state.realMmr;tile.mmrMC.visible=state.realMmrShown;}
        }
        private static function tick(event:TimerEvent):void {
            try {
                read();
                for(var tile:Object in tiles)paint(tile,tiles[tile]);
            } catch(ignored:Error) {}
        }
        // Every menu shares one request. The title reader keeps it going, so
        // this only looks at its replies, and asks itself when there are none.
        private static function read():void {
            var now:int=getTimer();
            if(!ready) {
                if(now<nextProbe)return;
                nextProbe=now+5000;
                var hooks:Object=getDefinitionByName("projectx.proxy::UIShellHooks");
                // Never send a reserved command to an unpatched game API.
                if(String(hooks["SHELL_CallUnrealFunction"]("GFxShell_TA","Shell",0,"GetResponseString"))!=ABI)return;
                ready=true;lastReply=now-15000;
            }
            var shell:Object=getDefinitionByName("tagame.api::Shell");
            shell["CopyToClipboard"](ABI+":poll");
            var reply:String=String(shell["PasteFromClipboard"]());
            if(reply.indexOf("RSINS1\t")==0) {
                lastReply=now;
                var parts:Array=reply.substring(7,reply.indexOf("\n")).split("|");
                var next:String=parts.length>8 ? String(parts[8]) : "";
                var nextRewards:String=parts.length>9 ? String(parts[9]) : "";
                live=true;
                if(next!=rankWire) {useRanks(next);log("ranks-updated");}
                if(nextRewards!=rewardWire && useRewards(nextRewards)) {redrawBadges();log("rewards-updated");}
            } else if(now-lastReply>=15000) {
                lastReply=now;
                shell["CopyToClipboard"](ABI+":send:"+account()+";");
            }
        }
        private static function account():String {
            var id:String=String(getDefinitionByName("tagame.api::LocalPlayer")["PlayerID"]);
            var match:Object=/^(?:Epic\|)?([a-f0-9]{32})(?:[\/|]0)?$/i.exec(id);
            if(match!=null)return "Epic|"+String(match[1]).toLowerCase();
            match=/^Steam\|(7656119[0-9]{10})(?:[\/|]0)?$/i.exec(id);
            return match==null ? "" : "Steam|"+String(match[1]);
        }
        private static function log(stage:String):void {
            try {getDefinitionByName("tagame.api::DevUtil")["Log"]("RocketSwapRank",stage);}
            catch(ignored:Error) {}
        }
    }
}
