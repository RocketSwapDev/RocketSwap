"""Unlimited flips in offline Freeplay, built as a reversible TAGame.upk edit.

No DLL and no injection. Two stock functions keep their complete original
bodies and get a guarded addition:

* HUDBase_TA.DrawHUD (every rendered frame) reads the toggle key and turns the
  car's own unlimited jump and dodge-time switches on or off. These are the
  same switches the game's Unlimited Jumps mutator uses.
* Car_TA.OnJumpPressed ends a flip that is still running, because the game
  ignores a new flip until the previous one has finished (about 0.65 s).

Both additions first ask the game's IsPlayingOfflineFreeplay(), so online
matches, private matches, custom training, replays and menus are unchanged.
"""
from __future__ import annotations

import struct

from aerial_trainer import (EQ_II, FALSE, GREATEREQ_II, LESS_II, NE_OO, NONE, SUB_II, TRUE, Symbols,
                            Trainer, add_imports, build_package, check_core_natives, install_session, let, nat, text)
from underglow_package import Code, Script, bytes_code, context, integer, ref

MARKER = 'RSFlips:'
GENERATOR = 'v2'
RETURN = b'\x04\x0b'
END = b'\x4c'

# Toggle state on the HUD actor: BASE + 1 when on, + 2 while the key is held.
# The HUD is recreated with each map load. It has no collision, so the engine
# never uses its OverlapTag.
BASE = 914000
ENGINE = ['HUD.PlayerOwner', 'HUD.Canvas', 'Canvas.ClipY', 'Actor.OverlapTag',
          'PlayerController.PlayerInput']

# F9 opens the Workshop menu and F12 takes Steam screenshots.
KEYS = ('F1', 'F2', 'F3', 'F4', 'F5', 'F6', 'F7', 'F8', 'F10', 'F11')
BUTTONS = {
    'none': None,
    'dpadUp': 'XboxTypeS_DPad_Up',
    'dpadDown': 'XboxTypeS_DPad_Down',
    'dpadLeft': 'XboxTypeS_DPad_Left',
    'dpadRight': 'XboxTypeS_DPad_Right',
    'leftStick': 'XboxTypeS_LeftThumbStick',
    'rightStick': 'XboxTypeS_RightThumbStick',
}


def flag(prop):
    """A true/false property. On another object, this goes inside the context, never around it."""
    return bytes_code(b'\x2d') + ref(0x01, prop)


class Flips(Trainer):
    """Shares the trainer's Freeplay guard and canvas helpers."""

    def __init__(self, package, key, button, show_text=True):
        self.s = Symbols(package)
        self.names = {entry.name: i for i, entry in reversed(list(enumerate(package.names)))}
        self.key = key
        self.show_text = show_text
        self.inputs = [name for name in (key, BUTTONS[button]) if name]

    @property
    def state(self):
        return self.i('Engine.Actor.OverlapTag')

    def pressed(self, name):
        player_input = ref(0x2e, self.s['PlayerInput_TA']) + self.member(self.pc, 'Engine.PlayerController.PlayerInput')
        key = Code(b'\x21' + struct.pack('<ii', self.names[name], 0), 9)
        return self.invoke(player_input, 'PlayerInput_TA.IsKeyPressed', key,
                           returns='PlayerInput_TA.IsKeyPressed.ReturnValue')

    def switch(self, s, enabled):
        for name in ('SetUnlimitedJumpsEnabled', 'SetUnlimitedTimeForDodgeEnabled'):
            s.add(self.invoke(self.car, 'Car_TA.' + name, enabled))

    def hud(self):
        s = Script()
        s.unless(nat(NE_OO, self.pc, NONE), 'end')
        s.unless(nat(NE_OO, self.car, NONE), 'end')
        s.unless(nat(NE_OO, self.event, NONE), 'end')
        s.unless(self.freeplay(), 'end')
        # A new HUD starts switched on.
        s.unless(nat(LESS_II, self.state, integer(BASE)), 'ready')
        s.add(let(self.state, integer(BASE + 1)))
        s.add(self.log(text(MARKER + ' active in Freeplay')))
        s.mark('ready')
        # Toggle once per press, not once per frame.
        for n, name in enumerate(self.inputs):
            s.unless(self.pressed(name), 'not%d' % n)
            s.jump('down')
            s.mark('not%d' % n)
        s.unless(nat(GREATEREQ_II, self.state, integer(BASE + 2)), 'apply')
        s.add(let(self.state, nat(SUB_II, self.state, integer(2))))
        s.jump('apply')
        s.mark('down')
        s.unless(nat(LESS_II, self.state, integer(BASE + 2)), 'apply')
        s.add(let(self.state, nat(SUB_II, integer(BASE * 2 + 3), self.state)))
        self.switch(s, FALSE)
        s.mark('apply')
        # On again every frame, because a demolished car comes back as a new one.
        s.unless(nat(EQ_II, self.state, integer(BASE + 1)), 'held')
        s.jump('on')
        s.mark('held')
        s.unless(nat(EQ_II, self.state, integer(BASE + 3)), 'end')
        s.mark('on')
        self.switch(s, TRUE)
        if self.show_text:
            s.unless(nat(NE_OO, self.canvas, NONE), 'end')
            s.add(self.color(255, 255, 255, 200))
            self.write(s, self.sx(0.02), self.sy(0.03), text('Unlimited Flips ON  (%s)' % self.key), 1.0)
        s.mark('end')
        return s

    def jump(self):
        """Runs on the car, before the stock jump logic."""
        s = Script()
        event, dodge = self.i('Car_TA.GameEvent'), self.i('Vehicle_TA.DodgeComponent')
        s.unless(nat(NE_OO, event, NONE), 'stock')
        s.unless(self.invoke(event, 'GameEvent_TA.IsPlayingOfflineFreeplay',
                             returns='GameEvent_TA.IsPlayingOfflineFreeplay.ReturnValue'), 'stock')
        s.unless(flag(self.s['Car_TA.bUnlimitedJumps']), 'stock')
        s.unless(flag(self.s['Car_TA.bUnlimitedTimeForDodge']), 'stock')
        s.unless(nat(NE_OO, dodge, NONE), 'stock')
        active = self.s['CarComponent_TA.bActive']
        s.unless(context(dodge, flag(active), active), 'stock')
        s.add(self.invoke(dodge, 'CarComponent_TA.Deactivate'))
        s.mark('stock')
        return s


def function_script(raw):
    memory, size = struct.unpack_from('<II', raw, 40)
    return memory, raw[48:48 + size], raw[48 + size:]


def function_data(raw, memory, script, tail):
    if memory > 0xffff:
        raise ValueError('The flip script is too large.')
    changed = bytearray(raw[:48] + script + tail)
    struct.pack_into('<II', changed, 40, memory, len(script))
    return bytes(changed)


def patch_hud(raw, flips):
    memory, stock, tail = function_script(raw)
    if not stock.endswith(RETURN + END) or MARKER.encode() in raw:
        raise ValueError('Unsupported or already-patched HUD draw callback.')
    code = flips.hud().finish(memory - 3)
    return function_data(raw, memory + code.memory, stock[:-3] + code.data + RETURN + END, tail)


def patch_jump(raw, flips):
    """Send the first statement to an addition at the end, which then continues at the second.

    The stock function starts with `if (!bDriving) return;`. Only its three jump
    bytes change, so every address in the stock body stays valid.
    """
    memory, stock, tail = function_script(raw)
    driving = b'\x81\x2d\x01' + struct.pack('<i', flips.s['Vehicle_TA.bDriving']) + b'\x16'
    first = b'\x07\x11\x00' + driving
    if not stock.startswith(first + RETURN) or not stock.endswith(RETURN + END):
        raise ValueError('Unsupported or already-patched jump handler.')
    code = flips.jump().finish(memory - 1)
    script = b'\x06' + struct.pack('<H', memory - 1) + stock[3:-1] + code.data + first + RETURN + END
    # The object reference in `first` takes four more bytes in memory than on disk.
    return function_data(raw, memory + code.memory + len(first) + 4 + len(RETURN), script, tail)


def build_changes(package, engine, core, key, button, show_text=True):
    check_core_natives(core)
    merged = add_imports(package, engine, ENGINE, [name for name in (key, BUTTONS[button]) if name])
    flips = Flips(merged, key, button, show_text)
    changes = {}
    for name, patch in (('HUDBase_TA.DrawHUD', patch_hud), ('Car_TA.OnJumpPressed', patch_jump)):
        index = flips.s[name]
        changes[index] = patch(merged.object_data(merged.exports[index - 1]), flips)
    return merged, changes, Code(b''.join(changes.values()), 0)


def settings(raw):
    enabled, key, button = raw.get('enabled', False), raw.get('key', 'F3'), raw.get('button', 'none')
    show_text = raw.get('showText', True)
    if type(enabled) is not bool or type(show_text) is not bool or key not in KEYS or button not in BUTTONS:
        raise ValueError('Invalid unlimited flips settings.')
    return dict(enabled=enabled, key=key, button=button, show_text=show_text)


def prepare(args):
    """Install unlimited flips for one game session; the watcher restores on exit."""
    def plan(raw):
        config = settings(raw)
        if not config['enabled']:
            return None
        key, button, show_text = config['key'], config['button'], config['show_text']
        variant = '%s-%s-%s-%s' % (key, button, 'text' if show_text else 'notext', GENERATOR)
        message = 'Unlimited flips ready. Press %s in Freeplay to turn them off or on.' % key
        return variant, message, lambda source, output, work: build_package(
            source, output, args.keys, work, lambda *packages: build_changes(*packages, key, button, show_text))
    return install_session(args, 'unlimitedFlips', 'Unlimited flips', plan)
