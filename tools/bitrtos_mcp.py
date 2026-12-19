# /// script
# requires-python = ">=3.10"
# dependencies = ["mcp>=1.30,<2", "pydantic>=2.11,<3"]
# ///
"""Local read-only BitRTOS tools over MCP stdio. No board required."""
from __future__ import annotations

import argparse
import asyncio
import json
from pathlib import Path
import re
import stat
import sys
from typing import Annotated, Literal

sys.dont_write_bytecode = True

try:
    from mcp import types
    from mcp.server.lowlevel import Server
    from mcp.server.stdio import stdio_server
    from pydantic import BaseModel, ConfigDict, Field, ValidationError
except ModuleNotFoundError as exc:
    raise SystemExit(
        "The optional BitRTOS MCP server needs Python 3.10+ and its SDK. "
        "Run uv run --no-project --script tools/bitrtos_mcp.py"
    ) from exc

import bitrtos
import bitrtos_contracts as contracts
import bitrtos_diagnose as diagnostics
import bitrtos_resources as resources


_MIB = 1024 * 1024
_PAGE = 12
_Name = Annotated[str, Field(min_length=1, max_length=256)]
_Files = Annotated[list[_Name], Field(max_length=16)]
_Lang = Literal["en", "zh"]
_Offset = Annotated[int, Field(ge=0, description="Resume at next_offset.")]
_DEVICE = re.compile(
    r"(?:con|prn|aux|nul|conin\$|conout\$|(?:com|lpt)[0-9¹²³])", re.I
)


def _invalid_part(part: str) -> bool:
    """Reject hidden names, traversal, trailing aliases and Windows devices."""
    return (
        not part or part.startswith(".") or part.endswith((" ", "."))
        or _DEVICE.fullmatch(part.partition(".")[0].rstrip()) is not None
    )


def _file(
    root: Path | None, name: str, suffixes: tuple[str, ...], limit: int
) -> Path:
    """Allow existing regular files in a trusted, explicitly selected tree."""
    if root is None:
        raise ValueError("File inputs require --project-root at server startup")
    parts = name.split("/")
    if (
        re.search(r'[\\:*?"<>|\x00-\x1f]', name)
        or any(_invalid_part(p) for p in parts)
        or Path(name).suffix.lower() not in suffixes
    ):
        raise ValueError(f"Use a relative path with / and suffix {suffixes}")
    path = root
    for part in parts:
        path = path / part
        info = path.lstat()
        # A junction may redirect access even if is_symlink() is false.
        if stat.S_ISLNK(info.st_mode) or (
            getattr(info, "st_file_attributes", 0)
            & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0)
        ):
            raise ValueError("Links and reparse points are not supported")
    if (
        not stat.S_ISREG(info.st_mode)
        or info.st_nlink != 1
        or root not in path.resolve(strict=True).parents
    ):
        raise ValueError("Expected a regular project file without links")
    if info.st_size > limit:
        raise ValueError(f"File exceeds {limit} bytes")
    return path


def _reference() -> dict[str, dict]:
    """Avoid serving a stale index after a branch or header change."""
    index = contracts.read_json(contracts.INDEX)
    entries = contracts.validate(index)
    contracts.verify_fingerprint(index)
    return entries


def _page(result: dict, key: str, offset: int) -> None:
    """Keep the global verdict and counts even when returning a partial page."""
    rows = result[key]
    result[key + "_total"] = len(rows)
    result[key] = rows[offset:offset + _PAGE]
    if len(rows) > offset + _PAGE:
        result["next_offset"] = offset + _PAGE


class _Request(BaseModel):
    """Validate client values strictly, including unknown parameter names."""

    model_config = ConfigDict(extra="forbid", strict=True)

    def run(self, root: Path | None) -> dict:
        """Run against the server's fixed project scope."""
        raise NotImplementedError


class Search(_Request):
    """Find BitRTOS symbols by name, header or words in the selected manual."""

    query: _Name
    lang: _Lang = "en"
    checked_only: bool = Field(
        default=False, description="Limit to machine-checked contracts."
    )
    offset: _Offset = 0

    def run(self, root: Path | None) -> dict:
        """Rank exact names and prefixes ahead of matches in the prose."""
        query = self.query.casefold().strip()
        words = query.split()
        if not words or len(words) > 8:
            raise ValueError("Supply one to eight search terms")
        entries = _reference()
        bodies = contracts.sections(entries, self.lang)
        matches = []
        for name, entry in entries.items():
            if self.checked_only and "contract" not in entry:
                continue
            symbol = name.casefold()
            text = " ".join((
                name, entry["header"], entry["classification"], bodies[name]
            )).casefold()
            if all(word in text for word in words):
                rank = (symbol != query, not symbol.startswith(query),
                        query not in symbol, name)
                matches.append((rank, entry))
        page = sorted(matches, key=lambda item: item[0])
        items = [
            {
                "name": row["name"],
                "classification": row["classification"],
                "header": row["header"],
                "checked": "contract" in row,
            }
            for _, row in page
        ]
        result = {"matches": items, "lang": self.lang, "offset": self.offset}
        _page(result, "matches", self.offset)
        return result


class _Configured(_Request):
    defines: _Files = Field(
        default_factory=list,
        description="RTOS_CONFIG_KEY=INTEGER overrides. Omit with snapshots.",
    )
    snapshots: _Files = Field(
        default_factory=list,
        description="Project-relative GCC -dM -E .defs files for one build.",
    )

    def config(self, root: Path | None) -> dict:
        """Use the same macro parser and ABI cross-checks as the CLI."""
        paths = [_file(root, p, (".defs",), _MIB) for p in self.snapshots]
        return contracts.configuration(paths, self.defines)


class Lookup(_Configured):
    """Read an exact BitRTOS contract, build requirements and example sites."""

    name: _Name
    lang: _Lang = "en"

    def run(self, root: Path | None) -> dict:
        """A null requirement means the configuration was not supplied."""
        config = self.config(root)
        result = bitrtos.lookup(_reference(), self.name, config, self.lang)
        result["config"] = config
        return result


class Check(_Configured):
    """Check C calls, IRQ chains and buffer sizes. Use source or named files."""

    source: str | None = Field(
        default=None, max_length=262144,
        description="One raw C snippet with function definitions.",
    )
    files: _Files = Field(
        default_factory=list,
        description="Project-relative .c or GCC -E .i files for one target.",
    )
    irq: _Files = Field(
        default_factory=list,
        description="NAME or NAME:priority (logical). Supply NVIC settings.",
    )
    transfer_queues: _Files = Field(
        default_factory=list,
        description="Queues transferring pool block ownership on success.",
    )
    require_capacity: bool = False
    offset: _Offset = 0

    def _sources(self, root: Path | None) -> dict[str, str]:
        if (self.source is not None) == bool(self.files):
            raise ValueError("Supply exactly one of source or files")
        if self.source is not None:
            return {"snippet.c": self.source}

        sources = {}
        seen = set()
        size = 0
        for name in self.files:
            path = _file(root, name, (".c", ".i"), 4 * _MIB)
            if path in seen:
                raise ValueError("Repeated translation unit")
            seen.add(path)
            text = path.read_text(encoding="utf-8-sig")
            if path.suffix.lower() == ".i":
                text = bitrtos.primary_source(text)
            size += len(text.encode("utf-8"))
            if size > _MIB:
                raise ValueError("Extracted C input exceeds 1 MiB")
            sources[name] = text
        return sources

    def run(self, root: Path | None) -> dict:
        """Return the full check status, even if findings need several pages."""
        config = self.config(root)
        data = bitrtos.inspect_sources(
            self._sources(root), _reference(), config, self.irq,
            self.transfer_queues, self.require_capacity,
        )
        data.update(config=config, offset=self.offset)
        for key in ("findings", "capacities"):
            _page(data, key, self.offset)
        return data


class Diagnose(_Request):
    """Decode a single BitRTOS BD1 capture. Supply text or a project log."""

    capture: str | None = Field(default=None, max_length=_MIB)
    file: _Name | None = Field(
        default=None, description="Relative .log, .txt or .bd1 path."
    )
    budget_us: int | None = Field(default=None, gt=0, le=4294967295)
    offset: _Offset = 0

    def run(self, root: Path | None) -> dict:
        """Reject partial or corrupt transfers before reporting timings."""
        if (self.capture is None) == (self.file is None):
            raise ValueError("Supply exactly one of capture or file")
        if self.file is not None:
            path = _file(root, self.file, (".log", ".txt", ".bd1"), _MIB)
            result = diagnostics.diagnose(path, self.budget_us)
        else:
            result = diagnostics.diagnose_bytes(
                self.capture.encode("utf-8"), self.budget_us
            )
        result["offset"] = self.offset
        _page(result, "requests", self.offset)
        return result


class Resources(_Request):
    """Check a linked ELF32 against a board budget. All paths are relative."""

    elf: _Name
    budget: _Name = Field(description="Target memory policy JSON file.")
    baseline: _Name | None = None
    stack_usage: _Files = Field(
        default_factory=list, description="Individual GCC .su files."
    )
    offset: _Offset = 0

    def run(self, root: Path | None) -> dict:
        """Summarize the linked image without returning its raw contents."""
        elf = _file(root, self.elf, (".elf",), 128 * _MIB)
        policy = _file(root, self.budget, (".json",), 65536)
        baseline = None
        if self.baseline is not None:
            baseline = _file(root, self.baseline, (".elf",), 128 * _MIB)
        stack = [_file(root, p, (".su",), 2 * _MIB) for p in self.stack_usage]
        data = resources.inspect(elf, policy, baseline, stack, strict=True)
        # Each bank already contains its baseline span and growth, if supplied.
        data.pop("policy")
        data["baseline"] = self.baseline
        data["budget"] = self.budget
        data["image"]["path"] = self.elf
        data["image"].pop("loads")
        data["offset"] = self.offset
        _page(data, "findings", self.offset)
        # Report project-relative paths even when GCC used absolute paths.
        for row in data["findings"] + data["stack"].get("largest_frames", []):
            if row.get("path") == str(elf):
                row["path"] = self.elf
            if "report" in row:
                report = Path(row["report"])
                row["report"] = report.relative_to(root).as_posix()
                old = row["path"]
                row["path"] = old.replace("\\", "/").rsplit("/", 1)[-1]
                if "message" in row:
                    row["message"] = row["message"].replace(old, row["path"])
        return data


def _dispatch(model: type[_Request], args: dict, root: Path | None) -> tuple:
    """Give the SDK structured results plus compact UTF-8 fallback text."""
    try:
        request = model.model_validate(args)
        data = request.run(root)
        text = json.dumps(data, ensure_ascii=False, separators=(",", ":"))
        if len(text.encode("utf-8")) > 65536:
            raise ValueError("Over 64 KiB. Narrow the input or use the CLI")
        return [types.TextContent(type="text", text=text)], data
    except ValidationError as exc:
        row = exc.errors(include_input=False, include_url=False)[0]
        raise ValueError(f"Invalid {row['loc']}: {row['msg']}") from None
    except (OSError, UnicodeError) as exc:
        raise ValueError("Cannot read file or encoding") from exc
    except ValueError as exc:
        message = str(exc)
        if root:
            message = message.replace(str(root), "<project>")
        raise ValueError(message[:512]) from None
    except (LookupError, TypeError, AttributeError, RecursionError) as exc:
        raise ValueError("Invalid input or incompatible reference") from exc


def create_server(root: Path | None) -> Server:
    """Expose only the operations enabled by the developer at launch."""
    tools: dict[str, type[_Request]] = {
        "bitrtos_search": Search,
        "bitrtos_lookup": Lookup,
        "bitrtos_check": Check,
        "bitrtos_diagnose": Diagnose,
    }
    if root is not None:
        tools["bitrtos_resources"] = Resources
    scope = (
        "Use relative file names with / under the configured project."
        if root else "No project file access. Use inline source or capture."
    )
    server = Server(
        "bitrtos", version="1.0.0",
        instructions=(
            "Read-only BitRTOS analysis. " + scope
            + " Follow next_offset for more. FAIL and REVIEW are findings, "
            "not tool errors. No tool compiles, flashes or runs firmware."
        ),
    )

    # Serialize analysis to bound concurrent memory use on large ELF inputs.
    lock = asyncio.Lock()

    @server.list_tools()
    async def list_tools() -> list[types.Tool]:
        """Generate schemas directly from the strict request validators."""
        hints = types.ToolAnnotations(
            readOnlyHint=True, destructiveHint=False,
            idempotentHint=True, openWorldHint=False,
        )
        result = []
        for name, model in tools.items():
            schema = model.model_json_schema()
            description = schema.pop("description")
            if root is None:
                for key in ("files", "file", "snapshots"):
                    schema["properties"].pop(key, None)
                if model in (Check, Diagnose):
                    field = "source" if model is Check else "capture"
                    description = description.split(". ")[0] + ". Inline only."
                    schema["required"] = [field]
            result.append(types.Tool(
                name=name, description=description,
                inputSchema=schema, annotations=hints,
            ))
        return result

    # Pydantic validates the same schema without echoing oversized inputs
    # into error messages. Fields hidden in inline mode must also be denied.
    @server.call_tool(validate_input=False)
    async def call_tool(name: str, arguments: dict) -> tuple:
        """Let the MCP SDK turn input and execution errors into isError."""
        if name not in tools:
            raise ValueError("Unknown BitRTOS tool")
        if root is None and {"files", "file", "snapshots"}.intersection(
            arguments
        ):
            raise ValueError("File inputs require --project-root")
        async with lock:
            return await asyncio.to_thread(
                _dispatch, tools[name], arguments, root
            )

    return server


async def _serve(root: Path | None) -> None:
    server = create_server(root)
    async with stdio_server() as (reader, writer):
        await server.run(reader, writer, server.create_initialization_options())


def main() -> None:
    """Start a local stdio server. File access is opt-in and fixed per run."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--project-root", type=Path,
        help="Allow named reads under this trusted application directory.",
    )
    args = parser.parse_args()
    root = args.project_root
    if root is not None:
        root = root.resolve()
        if not root.is_dir() or root == root.parent:
            parser.error("choose an existing project directory, not a volume")
    asyncio.run(_serve(root))


if __name__ == "__main__":
    main()
