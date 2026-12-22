"""Put the joints that are not in a chain, but hang under one, into a chain. Run it on a model folder after skin_spring.py.

python -P tools/spring_lab/complete_chains.py FOLDER

A joint at the tip of a chain extends the chain. A joint at a fork gets a chain of its own (see lab_skel.complete_chains). The files are written with the same
check as the Save button of the lab.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lab_model as lm  # noqa: E402
import lab_sim as ls  # noqa: E402
import lab_skel  # noqa: E402


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    model = lm.Model(argv[1], textures=False)
    lib = ls.load_library()
    extended, forked = lab_skel.complete_chains(model)
    print(f"{len(extended)} joints added to the end of a chain, {len(forked)} forks with a chain of their own, {len(model.chains)} chains in all")
    if extended or forked:
        model.save(lambda data: ls.check_bytes(lib, data))
        print("written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
