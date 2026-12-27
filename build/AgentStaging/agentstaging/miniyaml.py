"""Minimal reader for block-style YAML, so agentstaging needs only the Python standard library.

OneBranch jobs run behind network isolation, so the pipelines install no packages. This reader covers the subset
that `.github/area-owners.yml` uses: comments, nested block mappings and sequences, `- key: value` sequence items,
inline lists `[a, b]`, and plain or quoted scalars. Anything else raises ValueError instead of guessing; a unit test
checks it matches PyYAML on the real file.
"""

import re

_UNSUPPORTED = re.compile(r"^\s*(?:[&*!|>]|\{)")


def _strip_comment(line):
    out, quote = [], None
    for i, ch in enumerate(line):
        if quote:
            if ch == quote:
                quote = None
        elif ch in "'\"":
            quote = ch
        elif ch == "#" and (i == 0 or line[i - 1].isspace()):
            break
        out.append(ch)
    return "".join(out).rstrip()


def _scalar(text):
    text = text.strip()
    if _UNSUPPORTED.match(text):
        raise ValueError(f"unsupported YAML value: {text!r}")
    if len(text) >= 2 and text[0] == text[-1] and text[0] in "'\"":
        body = text[1:-1]
        return body.replace("''", "'") if text[0] == "'" else body
    if text.startswith("["):
        if not text.endswith("]"):
            raise ValueError(f"unsupported YAML value: {text!r}")
        inner = text[1:-1].strip()
        return [_scalar(part) for part in inner.split(",")] if inner else []
    lowered = text.lower()
    if lowered in ("null", "~", ""):
        return None
    if lowered in ("true", "false"):
        return lowered == "true"
    if re.fullmatch(r"-?\d+", text):
        return int(text)
    return text


def _split_key(text):
    match = re.match(r"^([^:'\"\[\]{}#]+?):(?:\s+(.*))?$", text)
    if not match:
        return None
    return match.group(1).strip(), (match.group(2) or "").strip()


def safe_load(text):
    lines = []
    for raw in text.splitlines():
        if "\t" in raw[: len(raw) - len(raw.lstrip())]:
            raise ValueError("tabs in indentation are not supported")
        stripped = _strip_comment(raw)
        if stripped.strip():
            lines.append((len(stripped) - len(stripped.lstrip()), stripped.strip()))
    if not lines:
        return None
    value, index = _block(lines, 0, lines[0][0])
    if index != len(lines):
        raise ValueError(f"unexpected content: {lines[index][1]!r}")
    return value


def _block(lines, index, indent):
    if lines[index][1].startswith("- ") or lines[index][1] == "-":
        return _sequence(lines, index, indent)
    return _mapping(lines, index, indent)


def _mapping(lines, index, indent, first=None):
    result = {}
    while index < len(lines) or first:
        if first:
            text, first = first, None
        else:
            line_indent, text = lines[index]
            if line_indent < indent:
                break
            if line_indent > indent or text.startswith("-"):
                raise ValueError(f"bad indentation at {text!r}")
            index += 1
        pair = _split_key(text)
        if not pair:
            raise ValueError(f"expected 'key: value', got {text!r}")
        key, rest = pair
        if rest:
            result[key] = _scalar(rest)
        elif index < len(lines) and (lines[index][0] > indent or
                                     (lines[index][0] == indent and lines[index][1].startswith("-"))):
            result[key], index = _block(lines, index, lines[index][0])
        else:
            result[key] = None
    return result, index


def _sequence(lines, index, indent):
    result = []
    while index < len(lines):
        line_indent, text = lines[index]
        if line_indent < indent or not (text.startswith("- ") or text == "-"):
            break
        if line_indent > indent:
            raise ValueError(f"bad indentation at {text!r}")
        index += 1
        item = text[1:].strip()
        if not item:
            value, index = _block(lines, index, lines[index][0]) if index < len(lines) else (None, index)
            result.append(value)
        elif _split_key(item) and not item.startswith(("'", '"', "[")):
            value, index = _mapping(lines, index, indent + 2, first=item)
            result.append(value)
        else:
            result.append(_scalar(item))
    return result, index
