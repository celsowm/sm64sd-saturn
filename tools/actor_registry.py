"""Static actor kinds the stage tools can bake, keyed by DS actor name.

Entries describe only how to turn the DS model into a Saturn asset. Behavior
lives in the runtime, per kind. Scale 0.5 is the castle props' actor scale.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class ActorSpec:
    bmd: str
    scale: float = 0.5
    byte_budget: int = 6144
    max_size: int = 24
    max_depth: int = 280
    one_sided: bool = True
    behavior: int = 0          # 0 static; 7/8/9 ported kinds (see runtime/actors/actor.h)
    speed: float = 0.0         # Saturn units per 60 Hz step
    range_: float = 0.0
    radius: float = 0.0
    fuse_steps: int = 0       # >0: light a fuse on contact, explode after this many steps
    blast: float = 0.0
    hp: int = 0               # boss: stomps to defeat
    top: float = 0.0          # boss: head height above its feet
    stun_steps: int = 0       # boss: stunned steps after a non-final stomp (0: 90)
    unlock_by: str = ''       # star: kind that must be defeated first
    star_bit: int = 0         # star: save bit this kind sets (1..8), 0 = none
    source: str = ''          # DS actor the placements come from (default: the key)
    only_star: int | None = 0  # None: every list; >0: exactly this star
    lift: float = 0.0         # raise placements by this many units
    forward_offset: float = 0.0  # offset along object yaw's forward axis
    param_filter: tuple[int, int] | None = None  # (mask, expected value)
    coin_value: int = 0       # coin: coins granted per pickup
    spare: int = 0            # runtime spawn slots beyond the placements


ACTORS = {
    # Behaviors 7/8/9 are the daBmb_c/daKrb_c/daRedBombhei_c ports in
    # runtime/actors/behaviors/: their speeds, ranges and timers are the
    # decomp's own, not these fields.
    'BOMBHEI': ActorSpec('data/enemy/bombhei/bombhei.bmd', scale=1.0, behavior=7, radius=5.0, spare=2),
    'RED_BOMBHEI': ActorSpec('data/enemy/bombhei/red_bombhei.bmd', scale=1.0, behavior=9, radius=5.0),
    'KURIBO': ActorSpec('data/enemy/kuribo/kuribo_model.bmd', behavior=8, radius=5.0),
    'BOMBKING': ActorSpec('data/enemy/bombking/bomb_king.bmd', byte_budget=4096, behavior=2, speed=0.3,
                        range_=120.0, radius=10.0, hp=3, top=20.0, stun_steps=180),
    'NOKONOKO': ActorSpec('data/enemy/nokonoko/nokonoko.bmd'),
    'HATENA_BLOCK': ActorSpec('data/normal_obj/obj_hatena_box/hatena_box.bmd', one_sided=False),
    'TATEFUDA': ActorSpec('data/normal_obj/obj_tatefuda/obj_tatefuda.bmd',
                          byte_budget=3072, max_size=32, max_depth=360),
    'KINOPIO': ActorSpec('data/enemy/kinopio/kinopio.bmd',
                         byte_budget=10240, max_size=24, max_depth=280, only_star=None),
    'LEVEL_DOOR': ActorSpec('data/normal_obj/door/obj_door1.bmd',
                            byte_budget=4096, max_size=32, max_depth=360, only_star=None),
    'DOKAN': ActorSpec('data/normal_obj/obj_dokan/obj_dokan.bmd',
                       scale=1.0, byte_budget=4096, max_size=32, max_depth=360,
                       one_sided=False, only_star=None),
    'PAINTING_SM_STATIC': ActorSpec('data/picture/for_sm.bmd',
                                    scale=3.072, byte_budget=4096, max_size=64,
                                    max_depth=360, one_sided=False, source='PICTURE_GATE',
                                    only_star=None, lift=19.2, forward_offset=0.6,
                                    param_filter=(0x6F00, 0x4300)),
    'COIN': ActorSpec('ARCHIVE/arc0.narc:5', behavior=4, radius=8.0, coin_value=1, byte_budget=3072, spare=2),
    'RED_COIN': ActorSpec('ARCHIVE/arc0.narc:7', behavior=4, radius=8.0, coin_value=1, byte_budget=3072),
    # BoB's secret coins (the five floating coins on the lower course) use a
    # separate model handle and are worth five coins each.
    'SECRET_COIN': ActorSpec('ARCHIVE/ar1.narc:6', behavior=4, radius=8.0, coin_value=5, byte_budget=3072),
    'STAR1': ActorSpec('data/special_obj/hs_star/hs_star.bmd', behavior=3, radius=8.0, unlock_by='BOMBKING',
                       source='STARBASE', only_star=1, lift=24.0, one_sided=False, byte_budget=3072,
                       star_bit=1),
    # BoB's Chain Chomp (WANWAN) and rolling iron ball (IRONBALL) have no
    # standalone BMD in this ROM's NitroFS (the decomp names FAT ids from a
    # larger retail image). Bake them from existing art: a round bomb body
    # for the chomp head, a grey rock for the iron ball. The chain is drawn
    # procedurally (small spheres along a quadratic from post to head).
    'WANWAN': ActorSpec('data/enemy/bombhei/bombhei.bmd', scale=1.2, byte_budget=4096,
                        behavior=5, speed=1.2, range_=90.0, radius=12.0, one_sided=False),
    # Behavior 10 is the daObjPile_c port (behaviors/pile.c). Level PILE
    # placements are the generic coin piles; the bake appends the Chain
    # Chomp's spawn-time stump (derived from WANWAN placements) after
    # them, and wanwan.c reads its steps-left from there.
    'PILE': ActorSpec('data/normal_obj/obj_pile/pile.bmd', behavior=10,
                      byte_budget=1024, max_size=16),
    # The chomp's fence gate (daObjWanwanShutter_c): drawn until the
    # escape demo breaks it (wanwan.c sets it HIDDEN).
    'WANWAN_SHUTTER': ActorSpec('data/special_obj/b_wan_shutter/b_wan_shutter.bmd',
                                scale=0.25, byte_budget=1536, one_sided=False),
    # Behavior 11 is the daObjCannonShutter_c port (its lid rises when a
    # buddy triggers StartOpening); CANNON itself is drawn static until
    # the cannon-entry system exists.
    'CANNON': ActorSpec('data/normal_obj/obj_cannon/houdai.bmd', scale=0.5,
                        byte_budget=4096, behavior=12, one_sided=False),
    'WATERBOMB': ActorSpec('data/enemy/water_bomb/water_bomb.bmd', scale=1.0,
                           byte_budget=1024, behavior=13, one_sided=False, spare=4),
    'CANNON_SHUTTER': ActorSpec('data/normal_obj/obj_cannon_shutter/cannon_shutter.bmd',
                                scale=0.25, byte_budget=1536, behavior=11, one_sided=False),
    'IRONBALL': ActorSpec('data/enemy/choropu/rock.bmd', scale=1.5, byte_budget=1024,
                          behavior=6, speed=1.5, range_=200.0, radius=10.0, one_sided=False,
                          spare=6),
}
