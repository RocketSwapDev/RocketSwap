"""Runs the generated unlimited flips script in a small interpreter. Needs no game files."""
from pathlib import Path
import struct
import sys
import types
import unittest

ROOT = Path(__file__).resolve().parents[2]
for folder in ('native-cosmetics', 'custom-texture-runtime/Backend', 'CarColorsRuntime'):
    sys.path.insert(0, str(ROOT / 'tools' / folder))

import unlimited_flips as flips

SYMBOLS = [
    'Engine.HUD.PlayerOwner', 'Engine.HUD.Canvas', 'Engine.Actor.OverlapTag', 'Engine.Controller.Pawn',
    'Engine.PlayerController.PlayerInput', 'Engine.Canvas.ClipX', 'Engine.Canvas.ClipY', 'Engine.Canvas.SetDrawColor',
    'Engine.Canvas.SetPos', 'Engine.Canvas.DrawText', 'Car_TA', 'PlayerInput_TA', 'Car_TA.GameEvent',
    'Car_TA.bUnlimitedJumps', 'Car_TA.bUnlimitedTimeForDodge', 'Car_TA.SetUnlimitedJumpsEnabled',
    'Car_TA.SetUnlimitedTimeForDodgeEnabled', 'Vehicle_TA.bDriving', 'Vehicle_TA.DodgeComponent',
    'CarComponent_TA.bActive', 'CarComponent_TA.Deactivate', 'PlayerInput_TA.IsKeyPressed',
    'PlayerInput_TA.IsKeyPressed.ReturnValue', 'GameEvent_TA.IsPlayingOfflineFreeplay',
    'GameEvent_TA.IsPlayingOfflineFreeplay.ReturnValue',
]
NAMES = ['None', 'F3', 'XboxTypeS_DPad_Down']
PACKAGE = types.SimpleNamespace(
    exports=SYMBOLS, imports=[], names=[types.SimpleNamespace(name=name) for name in NAMES],
    resolve_object_path=lambda i: SYMBOLS[i - 1])


class Obj:
    def __init__(self, **fields):
        self.__dict__.update(fields)


def function(script, memory):
    return bytes(40) + struct.pack('<II', memory, len(script)) + script + b'tail'


class Machine:
    """Executes the few script tokens the generator uses, addressed by memory offset."""

    def __init__(self, raw, owner):
        self.memory, size = struct.unpack_from('<II', raw, 40)
        self.data, self.owner, self.calls = raw[48:48 + size], owner, []
        self.at = self.mem = 0
        self.offsets = None

    def read(self, count, memory=None):
        out = self.data[self.at:self.at + count]
        assert len(out) == count, 'truncated script'
        self.at += count
        self.mem += count if memory is None else memory
        return out

    def symbol(self):
        return SYMBOLS[struct.unpack('<i', self.read(4, 8))[0] - 1]

    def arguments(self, this):
        out = []
        while self.data[self.at] != 0x16:
            out.append(self.expression(self.owner))
        self.read(1)
        return out

    def expression(self, this):
        op = self.read(1)[0]
        if op == 0x2d:
            # The game reads the variable token itself here. Anything else crashes it.
            assert self.data[self.at] == 0x01, 'true/false marker without a variable'
            return self.expression(this)
        if op == 0x5e:
            return self.expression(this)
        if op == 0x01:
            name = self.symbol()
            self.target = (this, name.split('.')[-1])
            return getattr(this, self.target[1], None) if this is not None else None
        if op == 0x2e:
            self.symbol()
            return self.expression(this)
        if op == 0x19:
            self.read(1)
            inner = self.expression(this)
            skip = struct.unpack('<H', self.read(2))[0]
            self.read(4, 8)
            self.read(1)
            before = self.mem
            out = self.expression(inner)
            assert self.mem - before == skip, 'wrong context size'
            return out
        if op == 0x1c:
            name = self.symbol()
            return self.call(this, name.split('.')[-1], self.arguments(this))
        if op == 0x1d:
            return struct.unpack('<i', self.read(4))[0]
        if op == 0x1e:
            return struct.unpack('<f', self.read(4))[0]
        if op == 0x1f:
            return self.read(self.data.index(b'\0', self.at) - self.at + 1)[:-1].decode()
        if op == 0x21:
            return NAMES[struct.unpack('<ii', self.read(8))[0]]
        if op == 0x24:
            return self.read(1)[0]
        if op in (0x0b, 0x2a, 0x48):
            return None
        if op in (0x27, 0x28):
            return op == 0x27
        args = self.arguments(this)
        return {0x81: lambda a: not a, 0xce: lambda a, b: a is not b, 0x96: lambda a, b: a < b,
                0x99: lambda a, b: a >= b, 0x9a: lambda a, b: a == b, 0x93: lambda a, b: a - b,
                0xae: lambda a, b: (a or 0) + b, 0xab: lambda a, b: (a or 0) * b,
                0xe7: lambda *a: self.calls.append(('log', a[0]))}[op](*args)

    def call(self, this, name, args):
        self.calls.append((name, *args))
        if name == 'IsKeyPressed':
            return args[0] in this.keys
        if name == 'IsPlayingOfflineFreeplay':
            return this.freeplay
        if name == 'SetUnlimitedJumpsEnabled':
            this.bUnlimitedJumps = args[0]
        if name == 'SetUnlimitedTimeForDodgeEnabled':
            this.bUnlimitedTimeForDodge = args[0]
        if name == 'Deactivate':
            this.bActive = False

    def go(self, memory):
        self.at, self.mem = self.offsets[memory], memory

    def run(self):
        """Walk every statement once to map addresses, then execute from the start."""
        offsets, targets, calls = {}, [], self.calls
        probe = Machine.__new__(Machine)
        probe.__dict__.update(self.__dict__, calls=[], call=lambda *a: None, owner=None)
        while probe.at < len(probe.data):
            offsets[probe.mem] = probe.at
            op = probe.data[probe.at]
            if op in (0x06, 0x07):
                probe.read(1)
                targets.append(struct.unpack('<H', probe.read(2))[0])
                if op == 0x07:
                    probe.skip()
            else:
                probe.skip()
        assert probe.mem == self.memory, 'wrong script memory size'
        assert all(target in offsets for target in targets), 'jump into the middle of a statement'
        self.offsets, self.calls = offsets, calls
        while True:
            op = self.data[self.at]
            if op == 0x4c or op == 0x04:
                return self.calls
            if op in (0x06, 0x07):
                self.read(1)
                target = struct.unpack('<H', self.read(2))[0]
                if op == 0x06 or not self.expression(self.owner):
                    self.go(target)
            elif op == 0x0f:
                self.read(1)
                self.expression(self.owner)
                target = self.target
                setattr(*target, self.expression(self.owner))
            else:
                self.expression(self.owner)

    def skip(self):
        """Move over one statement without running it."""
        op = self.data[self.at]
        if op == 0x4c:
            self.read(1)
        elif op == 0x04:
            self.read(1)
            self.skip()
        elif op == 0x0f:
            self.read(1)
            self.skip()
            self.skip()
        elif op == 0x5e:
            self.read(1)
            self.skip()
        elif op == 0x2e:
            self.read(1)
            self.read(4, 8)
            self.skip()
        elif op == 0x19:
            self.read(2)
            self.skip()
            size = struct.unpack('<H', self.read(2))[0]
            self.read(4, 8)
            self.read(1)
            before = self.mem
            self.skip()
            assert self.mem - before == size, 'wrong context size'
        elif op == 0x1c or op >= 0x70:
            self.read(1)
            if op == 0x1c:
                self.read(4, 8)
            while self.data[self.at] != 0x16:
                self.skip()
            self.read(1)
        else:
            self.expression(None)


class UnlimitedFlipsTests(unittest.TestCase):
    def setUp(self):
        self.flips = flips.Flips(PACKAGE, 'F3', 'dpadDown')
        self.hud_script = flips.patch_hud(function(b'\x04\x0b\x4c', 3), self.flips)
        driving = b'\x07\x11\x00\x81\x2d\x01' + struct.pack('<i', SYMBOLS.index('Vehicle_TA.bDriving') + 1) + b'\x16'
        # if (!bDriving) return; GameEvent marks the untouched rest of the function.
        self.stock_jump = driving + b'\x04\x0b' + b'\x24\x07' + b'\x04\x0b\x4c'
        self.jump_script = flips.patch_jump(function(self.stock_jump, len(self.stock_jump) + 4), self.flips)
        self.event = Obj(freeplay=True)
        self.keys = Obj(keys=set())
        self.new_car()
        self.hud = Obj(PlayerOwner=Obj(Pawn=self.car, PlayerInput=self.keys), Canvas=Obj(ClipX=1920.0, ClipY=1080.0),
                       OverlapTag=0)

    def new_car(self):
        self.car = Obj(GameEvent=self.event, bUnlimitedJumps=False, bUnlimitedTimeForDodge=False, bDriving=True,
                       DodgeComponent=Obj(bActive=True))

    def frame(self, *keys):
        self.keys.keys = set(keys)
        calls = Machine(self.hud_script, self.hud).run()
        self.assertEqual(self.car.bUnlimitedJumps, self.car.bUnlimitedTimeForDodge)
        self.assertEqual(self.car.bUnlimitedJumps, any(call[0] == 'DrawText' for call in calls))
        return self.car.bUnlimitedJumps

    def press_jump(self):
        machine = Machine(self.jump_script, self.car)
        machine.run()
        return machine

    def test_starts_on_and_toggles_once_per_press(self):
        self.assertTrue(self.frame())
        self.assertFalse(self.frame('F3'))
        self.assertFalse(self.frame('F3'))
        self.assertFalse(self.frame())
        self.assertTrue(self.frame('XboxTypeS_DPad_Down'))
        self.assertTrue(self.frame('XboxTypeS_DPad_Down'))
        self.assertTrue(self.frame())
        self.assertFalse(self.frame('F3'))

    def test_text_can_be_hidden(self):
        hidden = flips.Flips(PACKAGE, 'F3', 'dpadDown', show_text=False)
        script = flips.patch_hud(function(b'\x04\x0b\x4c', 3), hidden)
        for keys, on in (((), True), (('F3',), False), ((), False), (('F3',), True)):
            self.keys.keys = set(keys)
            calls = Machine(script, self.hud).run()
            self.assertEqual(self.car.bUnlimitedJumps, on)
            self.assertFalse(any(call[0] == 'DrawText' for call in calls))

    def test_new_car_keeps_the_choice(self):
        self.frame()
        self.new_car()
        self.hud.PlayerOwner.Pawn = self.car
        self.assertTrue(self.frame())
        self.frame('F3')
        self.new_car()
        self.hud.PlayerOwner.Pawn = self.car
        self.assertFalse(self.frame())

    def test_nothing_happens_outside_offline_freeplay(self):
        self.event.freeplay = False
        for keys in ((), ('F3',), ()):
            self.assertFalse(self.frame(*keys))
        self.assertEqual(self.hud.OverlapTag, 0)
        # Even when a match has the game's own unlimited jumps mutator on.
        self.car.bUnlimitedJumps = self.car.bUnlimitedTimeForDodge = True
        self.press_jump()
        self.assertTrue(self.car.DodgeComponent.bActive)

    def test_missing_car_controller_or_event_is_safe(self):
        self.hud.PlayerOwner.Pawn = None
        Machine(self.hud_script, self.hud).run()
        self.hud.PlayerOwner = None
        Machine(self.hud_script, self.hud).run()
        self.car.GameEvent = None
        self.press_jump()
        self.assertTrue(self.car.DodgeComponent.bActive)

    def test_jump_ends_the_running_flip_only_while_on(self):
        self.press_jump()
        self.assertTrue(self.car.DodgeComponent.bActive)
        self.frame()
        self.press_jump()
        self.assertFalse(self.car.DodgeComponent.bActive)

    def test_jump_keeps_the_stock_function(self):
        memory, script, tail = flips.function_script(self.jump_script)
        self.assertEqual(script[3:len(self.stock_jump) - 1], self.stock_jump[3:-1])
        self.assertEqual(tail, b'tail')
        # Driving continues at the second stock statement; not driving returns at once.
        self.assertEqual(self.press_jump().mem, 17 + 2)
        self.car.bDriving = False
        self.assertEqual(self.press_jump().mem, memory - 3)

    def test_unknown_or_patched_functions_are_refused(self):
        with self.assertRaises(ValueError):
            flips.patch_hud(self.hud_script, self.flips)
        with self.assertRaises(ValueError):
            flips.patch_jump(self.jump_script, self.flips)
        with self.assertRaises(ValueError):
            flips.patch_jump(function(b'\x04\x0b\x4c', 3), self.flips)

    def test_settings(self):
        self.assertEqual(flips.settings({}), dict(enabled=False, key='F3', button='none', show_text=True))
        for bad in ({'enabled': 1}, {'key': 'F9'}, {'button': 'guide'}, {'showText': 'no'}):
            with self.assertRaises(ValueError):
                flips.settings(bad)


if __name__ == '__main__':
    unittest.main()
