"""Write a mod with long lists: 12 teams with shares and phones, a shop with 12 tabs, and 70 statuses. The scene tools/smoke/pages.txt uses it.

python -I tools/make_pages_mod.py <folder of the mods>
"""
import sys
from pathlib import Path

NAMES = "Atlas Boreal Cobalt Delta Ember Falcon Granite Harbor Ivory Jasper Kestrel Lumen".split()
GOODS = ("cell_phone briefcase newspaper 9mm 9mm_magazine mp5 mp5_magazine uzi uzi_magazine m16 m16_magazine").split()
TABS = 12
STATUSES = 70


def content():
    out = []
    for i, name in enumerate(NAMES):
        out.append(f"[{name.lower()}]\ntype=team\ntitle={name} Group\nshort_title={name}\ncolor={0.2 + 0.06 * i:.2f}, {0.9 - 0.06 * i:.2f}, 0.5\n"
                   f"base=yard{i}\nmax_players=4\nphone_number={6000 + i * 10}\n\n"
                   f"[yard{i}]\ntype=location\nposition={560 + i % 4 * 60}, {980 + i // 4 * 60}\nsize=8, 0, 8\n")
    out.append("[here]\ntype=spawn_point\nposition=640, 1088\nplayer_start=true\n\n[no_old_start]\ntype=patch\npatch=overrosa:world_start\nplayer_start=false\n")
    out.append("[store]\ntype=shop\ntitle=Depot\nlocation=depot\n"
               + "".join(f"tab.shelf_{i + 1}={'overrosa:bandage' if i else ', '.join('overrosa:' + g for g in GOODS)}\n" for i in range(TABS))
               + "\n[depot]\ntype=location\nposition=640, 1088\nsize=12, 0, 12\n")
    out.append("[phone]\ntype=item\nparent=overrosa:cell_phone\n")
    out.append("[sick_kit]\ntype=item\nparent=overrosa:bandage\nuse_action=status0\n")
    for i in range(STATUSES):
        # Each status gives the next one, because a chain of actions is short.
        more = f"tick_delay=50ms\ntick_action=status{i + 1}\n" if i + 1 < STATUSES else ""
        out.append(f"[state{i}]\ntype=status\ntitle=State {i + 1}\nduration={10 + i}min\n{more}\n[status{i}]\ntype=action\naction=add_status\nstatus=state{i}\n")
    return "\n".join(out)


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    folder = Path(sys.argv[1]) / "demo.pages"
    (folder / "content").mkdir(parents=True, exist_ok=True)
    (folder / "mod.ini").write_text("id=demo.pages\nname=Long Lists\nversion=1.0.0\nformat=2\nrequired=true\n", encoding="ascii", newline="\n")
    (folder / "content" / "pages.ini").write_text(content(), encoding="ascii", newline="\n")
    (folder.parent / "active.txt").write_text("demo.pages\n", encoding="ascii", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
