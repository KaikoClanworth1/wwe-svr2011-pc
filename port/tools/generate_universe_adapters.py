"""Fill Universe's native-function adapters from locally generated ReXGlue sources."""
import argparse
import hashlib
from pathlib import Path
import re

FUNCTION = re.compile(r"^DEFINE_REX_FUNC\(sub_([0-9A-Fa-f]+)\) [\{]\n(.*?)^}", re.M | re.S)
COPY = re.compile(r"// @rex-copy ([0-9A-F]+) (\d+) (\d+)")
CHECK = re.compile(r"// @rex-check ([0-9A-F]+) ([a-f0-9]{64})")

def native_bodies(generated, wanted):
    bodies = {}
    for path in sorted(generated.glob("svr2011_recomp.*.cpp")):
        for address, body in FUNCTION.findall(path.read_text(encoding="utf-8")):
            if address.upper() in wanted:
                bodies[address.upper()] = [line for line in body.splitlines()
                                           if line.strip() and not line.lstrip().startswith("//")]
    if missing := wanted - bodies.keys():
        raise ValueError(f"Missing generated functions: {', '.join(sorted(missing))}")
    return bodies

def fingerprint(lines):
    return hashlib.sha256("\n".join(lines).encode("utf-8")).hexdigest()

def render(lines, bodies):
    result = []
    for line in lines:
        if check := CHECK.fullmatch(line):
            address, expected = check.groups()
            if fingerprint(bodies[address]) != expected:
                raise ValueError(f"Generated sub_{address} changed. Review its Universe adapter.")
        elif ref := COPY.fullmatch(line):
            address, start, length = ref.groups()
            start, length = int(start), int(length)
            chunk = bodies[address][start:start + length]
            if len(chunk) != length:
                raise ValueError(f"Invalid range in generated sub_{address}")
            result.extend(chunk)
        else:
            result.append(line)
    return "\n".join(result) + "\n"

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generated", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("templates", type=Path, nargs="+")
    options = parser.parse_args()
    templates = {path.name.removesuffix(".in"): path.read_text(encoding="utf-8").splitlines()
                 for path in options.templates}
    wanted = {match[1] for lines in templates.values() for line in lines
              if (match := CHECK.fullmatch(line))}
    bodies = native_bodies(options.generated, wanted)
    options.output.mkdir(parents=True, exist_ok=True)
    for name, lines in templates.items():
        output = options.output / name
        data = render(lines, bodies)
        if not output.is_file() or output.read_text(encoding="utf-8") != data:
            output.write_text(data, encoding="utf-8", newline="\n")

if __name__ == "__main__":
    main()
