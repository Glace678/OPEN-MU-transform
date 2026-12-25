"""Explicit source-reviewed cross-directory BMD texture bindings.

AccessModel's directory is not OpenTexture's SubFolder: the latter is prepended
to the exact slot filename by Data/DataHandler/LoadData.cpp:61-115. The
FindTextureByName fallback at :148-156 never authorizes an on-disk alias here.
All keys are ASCII-normalized relative to Data. Slot indices are zero-based.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class Binding:
    model: str
    texture_directory: str
    slot: int
    slot_filename: bytes
    source_proof: str

    @property
    def route(self):
        # Audited entries are literal JPG slot names, decoded as native OZJ.
        return self.texture_directory + "/" + self.slot_filename.decode("ascii").lower()[:-4] + ".ozj"


ANGEL_CALL = "Engine/Object/ZzzOpenData.cpp:1954-1955; World/MapInfra/MapManager.cpp:970-973"
CHAOS_MONSTER_CALL = "Engine/Object/ZzzOpenData.cpp:2567-2596 OpenMonsterModel, Type 70..72 in Chaos Castle"
MONK_CALLS = "Engine/Object/ZzzOpenData.cpp:1221,1772; GameLogic/Social/MonkSystem.cpp:"


BINDINGS = (
    Binding("player/angel.bmd", "npc", 1, b"skin_special_01.jpg", ANGEL_CALL),
    Binding("monster/monster71.bmd", "npc", 1, b"skin_special_01.jpg", CHAOS_MONSTER_CALL),
    Binding("monster/monster72.bmd", "npc", 1, b"skin_special_01.jpg", CHAOS_MONSTER_CALL),
    Binding("monster/monster73.bmd", "npc", 1, b"skin_special_01.jpg", CHAOS_MONSTER_CALL),
    Binding("item/sword33.bmd", "player", 0, b"SPweapon.jpg", MONK_CALLS + "106,130"),
    Binding("item/swordl33.bmd", "player", 1, b"SPweapon.jpg", MONK_CALLS + "107,131"),
    Binding("item/swordr33.bmd", "player", 1, b"SPweapon.jpg", MONK_CALLS + "108,132"),
    Binding("item/sword35.bmd", "player", 0, b"Item761_Sword.jpg", MONK_CALLS + "114,138"),
    Binding("item/swordl35.bmd", "player", 0, b"Item761_Sword.jpg", MONK_CALLS + "115,139"),
    Binding("item/swordr35.bmd", "player", 0, b"Item761_Sword.jpg", MONK_CALLS + "116,140"),
    Binding("item/sword36.bmd", "player", 0, b"PhoenixSoul.jpg", MONK_CALLS + "118,142"),
    Binding("item/sword36l.bmd", "player", 0, b"PhoenixSoul.jpg", MONK_CALLS + "119,143"),
    Binding("item/sword36r.bmd", "player", 0, b"PhoenixSoul.jpg", MONK_CALLS + "120,144"),
)


def requested_bindings(targets):
    return {entry.model: entry for entry in BINDINGS if entry.route in targets}
