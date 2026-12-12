"""Export one GCC port.c with its private implementation, without a build."""

import argparse
import pathlib
import re


_GCC = pathlib.Path(__file__).resolve().parent / "GCC"
_PRIVATE = re.compile(r'^#include "(?:\.\./common/)?([a-z_]+\.inc)"$', re.M)


def _expand(source: pathlib.Path) -> str:
    """Inline only the local implementation fragments, retaining all #if guards."""
    text = source.read_text(encoding="utf-8")
    return _PRIVATE.sub(
        lambda match: _expand(_GCC / "common" / match.group(1)), text
    )


def main() -> None:
    """Write a fresh, relocatable port.c for the selected processor."""
    choices = sorted(item.parent.name for item in _GCC.glob("ARM_*/port.c"))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=choices)
    parser.add_argument("--out-dir", type=pathlib.Path, required=True)
    args = parser.parse_args()
    output = args.out_dir / "port.c"
    try:
        contents = _expand(_GCC / args.target / "port.c")
        args.out_dir.mkdir(parents=True, exist_ok=True)
        # Refuse to overwrite an existing, possibly customized port.
        with output.open("x", encoding="utf-8", newline="\n") as stream:
            stream.write(contents)
    except OSError as error:
        parser.error(str(error))
    print(output)


if __name__ == "__main__":
    main()
